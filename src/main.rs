use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::mpsc::{channel, Sender};
use std::thread;
use cpal::traits::{DeviceTrait, HostTrait, StreamTrait};
use dasp::Signal;

// --- Constants ---
const N_VOICES: usize = 16;
const DEFAULT_PORT: u16 = 5028;

// --- Event Enum ---
#[derive(Debug, Clone, Copy)]
pub enum SynthEvent {
    NoteOn { note: u8, velocity: u8 },
    NoteOff { note: u8, velocity: u8 },
    PitchBend { value: i16 },
    ParamChange { operator: u8, controller: u8, value: u16 },
}

// --- Linear Congruential Generator for Noise ---
struct Lcg {
    state: u32,
}

impl Lcg {
    fn new(seed: u32) -> Self {
        Self { state: seed }
    }

    fn next_f32(&mut self) -> f32 {
        self.state = self.state.wrapping_mul(1664525).wrapping_add(1013904223);
        (self.state as f32 / u32::MAX as f32) * 2.0 - 1.0
    }
}

// --- Cook-book Biquad Resonant Low-Pass Filter ---
struct BiquadFilter {
    x1: f32,
    x2: f32,
    y1: f32,
    y2: f32,
}

impl BiquadFilter {
    fn new() -> Self {
        Self {
            x1: 0.0,
            x2: 0.0,
            y1: 0.0,
            y2: 0.0,
        }
    }

    fn process(&mut self, input: f32, cutoff: f32, resonance: f32, sample_rate: f32) -> f32 {
        let q = 0.5 + resonance * 9.5;
        let fc = cutoff.clamp(10.0, sample_rate * 0.45);
        
        let w0 = 2.0 * std::f32::consts::PI * fc / sample_rate;
        let alpha = w0.sin() / (2.0 * q);
        let cos_w0 = w0.cos();
        
        let b0 = (1.0 - cos_w0) / 2.0;
        let b1 = 1.0 - cos_w0;
        let b2 = (1.0 - cos_w0) / 2.0;
        let a0 = 1.0 + alpha;
        let a1 = -2.0 * cos_w0;
        let a2 = 1.0 - alpha;
        
        let out = (b0 * input + b1 * self.x1 + b2 * self.x2 - a1 * self.y1 - a2 * self.y2) / a0;
        
        self.x2 = self.x1;
        self.x1 = input;
        self.y2 = self.y1;
        self.y1 = out;
        
        out
    }
}

// --- ADSR Envelope ---
#[derive(Clone, Copy, Debug, PartialEq)]
enum AdsrStage {
    Idle,
    Attack,
    Decay,
    Sustain,
    Release,
}

struct Adsr {
    stage: AdsrStage,
    current_level: f32,
    sample_rate: f32,
}

impl Adsr {
    fn new(sample_rate: f32) -> Self {
        Self {
            stage: AdsrStage::Idle,
            current_level: 0.0,
            sample_rate,
        }
    }

    fn trigger_on(&mut self) {
        self.stage = AdsrStage::Attack;
    }

    fn trigger_off(&mut self) {
        if self.stage != AdsrStage::Idle {
            self.stage = AdsrStage::Release;
        }
    }

    fn update(&mut self, attack_time: f32, decay_time: f32, sustain_level: f32, release_time: f32) -> f32 {
        let dt = 1.0 / self.sample_rate;
        match self.stage {
            AdsrStage::Idle => {
                self.current_level = 0.0;
            }
            AdsrStage::Attack => {
                if attack_time <= 0.001 {
                    self.current_level = 1.0;
                    self.stage = AdsrStage::Decay;
                } else {
                    self.current_level += dt / attack_time;
                    if self.current_level >= 1.0 {
                        self.current_level = 1.0;
                        self.stage = AdsrStage::Decay;
                    }
                }
            }
            AdsrStage::Decay => {
                if decay_time <= 0.001 {
                    self.current_level = sustain_level;
                    self.stage = AdsrStage::Sustain;
                } else {
                    if self.current_level > sustain_level {
                        self.current_level -= dt / decay_time;
                        if self.current_level <= sustain_level {
                            self.current_level = sustain_level;
                            self.stage = AdsrStage::Sustain;
                        }
                    } else {
                        self.current_level = sustain_level;
                        self.stage = AdsrStage::Sustain;
                    }
                }
            }
            AdsrStage::Sustain => {
                self.current_level = sustain_level;
            }
            AdsrStage::Release => {
                if release_time <= 0.001 {
                    self.current_level = 0.0;
                    self.stage = AdsrStage::Idle;
                } else {
                    self.current_level -= dt / release_time;
                    if self.current_level <= 0.0 {
                        self.current_level = 0.0;
                        self.stage = AdsrStage::Idle;
                    }
                }
            }
        }
        self.current_level
    }

    fn is_idle(&self) -> bool {
        self.stage == AdsrStage::Idle
    }
}

// --- Voice State ---
struct Voice {
    note: Option<u8>,
    phase: [f32; 3],
    amp_adsr: Adsr,
    filter_adsr: Adsr,
    filter: BiquadFilter,
    lcg: Lcg,
    age: u64,
}

impl Voice {
    fn new(sample_rate: f32, seed: u32) -> Self {
        Self {
            note: None,
            phase: [0.0; 3],
            amp_adsr: Adsr::new(sample_rate),
            filter_adsr: Adsr::new(sample_rate),
            filter: BiquadFilter::new(),
            lcg: Lcg::new(seed),
            age: 0,
        }
    }

    fn trigger_on(&mut self, note: u8, age: u64) {
        self.note = Some(note);
        self.amp_adsr.trigger_on();
        self.filter_adsr.trigger_on();
        self.age = age;
    }

    fn trigger_off(&mut self) {
        self.amp_adsr.trigger_off();
        self.filter_adsr.trigger_off();
    }

    fn render_sample(&mut self, params: &SynthParams, sample_rate: f32) -> f32 {
        if self.note.is_none() {
            return 0.0;
        }

        let amp_level = self.amp_adsr.update(
            params.amp_adsr.0,
            params.amp_adsr.1,
            params.amp_adsr.2,
            params.amp_adsr.3,
        );
        let filter_level = self.filter_adsr.update(
            params.filter_adsr.0,
            params.filter_adsr.1,
            params.filter_adsr.2,
            params.filter_adsr.3,
        );

        if self.amp_adsr.is_idle() {
            self.note = None;
            return 0.0;
        }

        // Calculate voice base frequency
        let note_val = self.note.unwrap();
        let base_freq = note_to_freq(note_val) * params.pitch_bend * params.master_tune;

        // Render and mix 3 VCOs
        let mut mixed = 0.0;
        for i in 0..3 {
            let osc_freq = base_freq * params.vco_transpose[i] * params.vco_detune[i];
            self.phase[i] += osc_freq / sample_rate;
            if self.phase[i] >= 1.0 {
                self.phase[i] -= 1.0;
            }
            
            let osc_sample = generate_wave(params.vco_wave[i], self.phase[i], &mut self.lcg);
            mixed += osc_sample * params.vco_volume[i];
        }

        // Add noise
        mixed += self.lcg.next_f32() * params.noise_volume;

        // Apply Resonant Low-Pass Filter
        let cutoff_env_mod = filter_level * params.env_mod_depth;
        let base_cutoff_hz = 20.0 + 15000.0 * params.cutoff.powi(3);
        let cutoff_hz = base_cutoff_hz + cutoff_env_mod * 10000.0;
        
        let filtered = self.filter.process(mixed, cutoff_hz, params.resonance, sample_rate);

        // Apply VCA (Amp Envelope)
        filtered * amp_level
    }
}

// --- Synthesizer Parameters ---
struct SynthParams {
    vco_wave: [u8; 3],
    vco_transpose: [f32; 3],
    vco_detune: [f32; 3],
    vco_volume: [f32; 3],
    noise_volume: f32,
    cutoff: f32,
    resonance: f32,
    env_mod_depth: f32,
    filter_adsr: (f32, f32, f32, f32), // A, D, S, R in seconds
    amp_adsr: (f32, f32, f32, f32),    // A, D, S, R in seconds
    master_tune: f32,
    pitch_bend: f32,
}

impl SynthParams {
    fn new() -> Self {
        Self {
            vco_wave: [3, 3, 3], // default to sawtooth-like / square
            vco_transpose: [1.0, 1.0, 1.0],
            vco_detune: [1.0, 1.0, 1.0],
            vco_volume: [0.8, 0.0, 0.0], // default to only VCO 1 active
            noise_volume: 0.0,
            cutoff: 0.8,
            resonance: 0.1,
            env_mod_depth: 0.0,
            filter_adsr: (0.01, 0.1, 1.0, 0.1),
            amp_adsr: (0.01, 0.1, 1.0, 0.1),
            master_tune: 1.0,
            pitch_bend: 1.0,
        }
    }
}

// --- Synthesizer Engine ---
pub struct Synth {
    voices: Vec<Voice>,
    params: SynthParams,
    sample_rate: f32,
    trigger_counter: u64,
}

impl Synth {
    pub fn new(sample_rate: f32) -> Self {
        let mut voices = Vec::new();
        for i in 0..N_VOICES {
            voices.push(Voice::new(sample_rate, 12345 + i as u32 * 54321));
        }
        Self {
            voices,
            params: SynthParams::new(),
            sample_rate,
            trigger_counter: 0,
        }
    }

    pub fn handle_event(&mut self, event: SynthEvent) {
        match event {
            SynthEvent::NoteOn { note, velocity: _ } => {
                self.trigger_counter += 1;
                // Check if note is already playing
                if let Some(voice) = self.voices.iter_mut().find(|v| v.note == Some(note)) {
                    voice.trigger_on(note, self.trigger_counter);
                    return;
                }
                // Allocate idle voice
                if let Some(voice) = self.voices.iter_mut().find(|v| v.note.is_none()) {
                    voice.trigger_on(note, self.trigger_counter);
                    return;
                }
                // Voice stealing: steal oldest voice
                if let Some(voice) = self.voices.iter_mut().min_by_key(|v| v.age) {
                    voice.trigger_on(note, self.trigger_counter);
                }
            }
            SynthEvent::NoteOff { note, velocity: _ } => {
                for voice in self.voices.iter_mut() {
                    if voice.note == Some(note) {
                        voice.trigger_off();
                    }
                }
            }
            SynthEvent::PitchBend { value } => {
                let normalized = value as f32 / 8192.0;
                // Map to up/down 2 semitones
                self.params.pitch_bend = (normalized * (2.0 / 12.0)).exp2();
            }
            SynthEvent::ParamChange { operator, controller, value } => {
                // Apply parameter change to the global parameters
                if operator < 3 {
                    // VCO 1, VCO 2, VCO 3
                    let osc_idx = operator as usize;
                    match controller {
                        0 => { // Waveform (discrete 0..5)
                            self.params.vco_wave[osc_idx] = (value as u8).min(5);
                        }
                        1 => { // Transpose (discrete 0..5 -> octave multipliers)
                            let t_val = (value as u8).min(5);
                            self.params.vco_transpose[osc_idx] = match t_val {
                                0 => 0.25, // 32'
                                1 => 0.50, // 16'
                                2 => 1.0,  // 8'
                                3 => 2.0,  // 4'
                                4 => 4.0,  // 2'
                                5 => 8.0,  // 1'
                                _ => 1.0,
                            };
                        }
                        2 => { // Fine Tune
                            let f = value as f32 / 16383.0;
                            // Map to up/down 7 semitones
                            self.params.vco_detune[osc_idx] = ((f - 0.5) * (7.0 / 12.0)).exp2();
                        }
                        3 => { // Volume
                            self.params.vco_volume[osc_idx] = value as f32 / 16383.0;
                        }
                        _ => {}
                    }
                } else if operator == 3 {
                    // Filter ADSR Envelope
                    let f = value as f32 / 16383.0;
                    match controller {
                        0 => self.params.filter_adsr.0 = 0.001 + 9.999 * f.powi(2), // Attack
                        1 => self.params.filter_adsr.1 = 0.01 + 14.99 * f.powi(2),  // Decay
                        2 => self.params.filter_adsr.2 = f,                         // Sustain
                        3 => self.params.filter_adsr.3 = 0.01 + 14.99 * f.powi(2),  // Release
                        _ => {}
                    }
                } else if operator == 4 {
                    // Filter cutoff, resonance, env mod depth
                    let f = value as f32 / 16383.0;
                    match controller {
                        0 => self.params.cutoff = f,
                        1 => self.params.resonance = f,
                        2 => self.params.env_mod_depth = f,
                        _ => {}
                    }
                } else if operator == 5 {
                    // Amp ADSR Envelope
                    let f = value as f32 / 16383.0;
                    match controller {
                        0 => self.params.amp_adsr.0 = 0.001 + 9.999 * f.powi(2), // Attack
                        1 => self.params.amp_adsr.1 = 0.01 + 14.99 * f.powi(2),  // Decay
                        2 => self.params.amp_adsr.2 = f,                         // Sustain
                        3 => self.params.amp_adsr.3 = 0.01 + 14.99 * f.powi(2),  // Release
                        _ => {}
                    }
                } else if operator == 7 {
                    // Noise level
                    if controller == 0 {
                        self.params.noise_volume = value as f32 / 16383.0;
                    }
                } else if operator == 9 {
                    // Glide (Portamento) - saved, currently no-op
                } else if operator == 10 {
                    // Master Tune
                    let f = value as f32 / 16383.0;
                    self.params.master_tune = ((f - 0.5) * 2.0).exp2();
                }
            }
        }
    }

    fn render_sample(&mut self) -> f32 {
        let mut mixed = 0.0;
        for voice in self.voices.iter_mut() {
            mixed += voice.render_sample(&self.params, self.sample_rate);
        }
        // Prevent hard clipping
        mixed.clamp(-1.0, 1.0)
    }
}

// --- Dasp Signal Implementation ---
impl Signal for Synth {
    type Frame = f32;
    fn next(&mut self) -> Self::Frame {
        self.render_sample()
    }
}

// --- Helper Functions ---
fn note_to_freq(note: u8) -> f32 {
    440.0 * 2.0_f32.powf((note as f32 - 69.0) / 12.0)
}

fn generate_wave(wave_type: u8, phase: f32, lcg: &mut Lcg) -> f32 {
    match wave_type {
        0 => (phase * 2.0 * std::f32::consts::PI).sin(), // Sine
        1 => { // Triangle
            if phase < 0.5 {
                4.0 * phase - 1.0
            } else {
                3.0 - 4.0 * phase
            }
        }
        2 => { // Sawtooth
            2.0 * phase - 1.0
        }
        3 => { // Square
            if phase < 0.5 { 1.0 } else { -1.0 }
        }
        4 => { // Noise
            lcg.next_f32()
        }
        _ => { // default to sawtooth
            2.0 * phase - 1.0
        }
    }
}

// --- TCP Control Socket Server ---
fn start_tcp_server(tx: Sender<SynthEvent>) {
    let port = DEFAULT_PORT;
    let listener = match TcpListener::bind(format!("0.0.0.0:{}", port)) {
        Ok(l) => {
            println!("Rust-Bristol TCP server listening on port {}", port);
            l
        }
        Err(e) => {
            eprintln!("Failed to bind TCP server on port {}: {:?}", port, e);
            return;
        }
    };

    for stream in listener.incoming() {
        match stream {
            Ok(stream) => {
                let tx = tx.clone();
                thread::spawn(move || {
                    if let Err(e) = handle_client(stream, tx) {
                        eprintln!("Error in client thread: {:?}", e);
                    }
                });
            }
            Err(e) => {
                eprintln!("Error accepting incoming connection: {:?}", e);
            }
        }
    }
}

fn handle_client(mut stream: TcpStream, tx: Sender<SynthEvent>) -> std::io::Result<()> {
    println!("GUI client connected: {:?}", stream.peer_addr());
    let mut buffer = [0u8; 8192];
    let mut read_bytes = 0;

    loop {
        let n = stream.read(&mut buffer[read_bytes..])?;
        if n == 0 {
            println!("GUI client disconnected");
            break;
        }
        read_bytes += n;

        let mut consumed = 0;
        while consumed < read_bytes {
            let status = buffer[consumed];
            if status == 0xF0 {
                // Sysex packet: F0 [12 bytes msg] F7 (14 bytes total)
                if read_bytes - consumed >= 14 {
                    let msg_bytes = &buffer[consumed + 1 .. consumed + 13];
                    let eos = buffer[consumed + 13];
                    if eos == 0xF7 {
                        let _channel = msg_bytes[6];
                        let from = msg_bytes[7];
                        let operator = msg_bytes[8];
                        let controller = msg_bytes[9];
                        let value_lsb = msg_bytes[10];
                        let value_msb = msg_bytes[11];
                        let value = (value_lsb as u16) | ((value_msb as u16) << 7);

                        // Check System Commands
                        if operator == 127 {
                            let sys_cmd = value & 0x1F00;
                            let sys_param = value & 0x00FF;
                            if (value & 0x2000) != 0 { // BRISTOL_HELLO
                                println!("Handshake: Received BRISTOL_HELLO (voices: {}). Assigning SID 1.", sys_param);
                                send_ack_msg(&mut stream, from, 0, 127, 0, 1)?; // assigned SID = 1
                            } else if sys_cmd == 0x0700 { // BRISTOL_MIDICHANNEL
                                println!("Handshake: Received BRISTOL_MIDICHANNEL: channel {}", sys_param);
                                send_ack_msg(&mut stream, from, 0, 127, 0, 0)?;
                            } else if sys_cmd == 0x0100 { // BRISTOL_REQSTART
                                println!("Handshake: Received BRISTOL_REQSTART");
                                send_ack_msg(&mut stream, from, 0, 127, 0, 0)?;
                            } else if sys_cmd == 0x0600 { // BRISTOL_INIT_ALGO
                                println!("Handshake: Received BRISTOL_INIT_ALGO: synthtype {}", sys_param);
                                send_ack_msg(&mut stream, from, 0, 127, 0, 0)?;
                            } else {
                                send_ack_msg(&mut stream, from, 0, 127, 0, 0)?;
                            }
                        } else {
                            // Param change
                            let _ = tx.send(SynthEvent::ParamChange {
                                operator,
                                controller,
                                value,
                            });
                        }
                    }
                    consumed += 14;
                } else {
                    break; // Wait for more data
                }
            } else if status >= 0x80 && status <= 0x8F {
                // Note Off (3 bytes)
                if read_bytes - consumed >= 3 {
                    let note = buffer[consumed + 1];
                    let velocity = buffer[consumed + 2];
                    let _ = tx.send(SynthEvent::NoteOff { note, velocity });
                    consumed += 3;
                } else {
                    break;
                }
            } else if status >= 0x90 && status <= 0x9F {
                // Note On (3 bytes)
                if read_bytes - consumed >= 3 {
                    let note = buffer[consumed + 1];
                    let velocity = buffer[consumed + 2];
                    if velocity > 0 {
                        let _ = tx.send(SynthEvent::NoteOn { note, velocity });
                    } else {
                        let _ = tx.send(SynthEvent::NoteOff { note, velocity });
                    }
                    consumed += 3;
                } else {
                    break;
                }
            } else if status >= 0xE0 && status <= 0xEF {
                // Pitch Bend (3 bytes)
                if read_bytes - consumed >= 3 {
                    let lsb = buffer[consumed + 1];
                    let msb = buffer[consumed + 2];
                    let value = (lsb as i16) | ((msb as i16) << 7);
                    let pitch_bend_value = value - 8192;
                    let _ = tx.send(SynthEvent::PitchBend { value: pitch_bend_value });
                    consumed += 3;
                } else {
                    break;
                }
            } else {
                consumed += 1;
            }
        }

        if consumed > 0 {
            buffer.copy_within(consumed..read_bytes, 0);
            read_bytes -= consumed;
        }
    }

    Ok(())
}

fn send_ack_msg<W: Write>(writer: &mut W, from: u8, channel: u8, operator: u8, controller: u8, value: u16) -> std::io::Result<()> {
    let mut buf = [0u8; 14];
    buf[0] = 0xF0; // MIDI_SYSEX
    buf[1] = 0x53; // SysID ('S')
    buf[2] = 0x4C; // L
    buf[3] = 0x61; // a
    buf[4] = 0x62; // b
    buf[5] = 12;   // msgLen
    buf[6] = 4;    // msgType
    buf[7] = channel;
    buf[8] = from;
    buf[9] = operator;
    buf[10] = controller;
    buf[11] = (value & 0x7F) as u8;
    buf[12] = ((value >> 7) & 0x7F) as u8;
    buf[13] = 0xF7; // MIDI_EOS
    writer.write_all(&buf)?;
    writer.flush()?;
    Ok(())
}

// --- Main Function ---
fn main() {
    println!("Starting Rust Audio Synth Engine...");

    // Setup channel for thread communication
    let (tx, rx) = channel::<SynthEvent>();

    // Start TCP control socket thread
    thread::spawn(move || {
        start_tcp_server(tx);
    });

    // Setup CPAL output stream
    let host = cpal::default_host();
    let device = host
        .default_output_device()
        .expect("No default audio output device available");
    
    println!("Using audio output device: {}", device.name().unwrap_or_else(|_| "Unknown".to_string()));

    let config = device
        .default_output_config()
        .expect("Failed to get default output configuration");

    let sample_rate = config.sample_rate().0 as f32;
    let channels = config.channels() as usize;

    println!("Audio config: sample_rate = {} Hz, channels = {}", sample_rate, channels);

    // Instantiate synthesizer
    let mut synth = Synth::new(sample_rate);

    // Stream rendering callback
    let error_callback = |err| eprintln!("Audio stream error: {:?}", err);
    
    let stream = match config.sample_format() {
        cpal::SampleFormat::F32 => {
            device.build_output_stream(
                &config.into(),
                move |data: &mut [f32], _: &cpal::OutputCallbackInfo| {
                    // Handle events
                    while let Ok(event) = rx.try_recv() {
                        synth.handle_event(event);
                    }
                    // Fill buffer
                    for frame in data.chunks_mut(channels) {
                        let sample = synth.next();
                        for out in frame.iter_mut() {
                            *out = sample;
                        }
                    }
                },
                error_callback,
                None
            )
        }
        sample_format => {
            panic!("Unsupported sample format: {:?}", sample_format);
        }
    }.expect("Failed to build CPAL output stream");

    // Start audio streaming
    stream.play().expect("Failed to start audio playback");
    println!("Audio stream playing. Waiting for GUI connection on port 5028...");

    // Keep main thread alive
    loop {
        thread::sleep(std::time::Duration::from_millis(1000));
    }
}
