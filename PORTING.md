# Bristol Audio Synth: Rust Porting Report

## 1. Overview and Objective
The goal of this project was to port the legacy **Bristol Audio Synthesizer** (originally written in C) into a modern, safe, and performant Rust application. The original Bristol project consisted of two deeply coupled but logically separate components:
1. `bristol`: The audio synthesis engine (DSP, voice allocation, MIDI handling).
2. `brighton`: The X11-based GUI framework responsible for rendering the synthesizer interfaces and handling user interactions.

Our objective was to recreate this system in Rust while maintaining the decoupled architecture, ensuring that the new engine and GUI could still communicate via the legacy TCP protocol, but with all the memory safety and concurrency benefits of Rust.

## 2. Porting Process: The Audio Engine
### 2.1 Protocol Discovery and Decoupling
The first step was understanding how the `brighton` GUI communicated with the `bristol` engine. By analyzing the C source code, we discovered that they communicated over a TCP socket (port 5028) using a custom 14-byte Sysex-style protocol known as **SLab**.
- A mock Python script (`test_synth.py`) was developed to reverse-engineer the multi-step SLab handshake (HELLO, MIDICHANNEL, REQSTART, INIT_ALGO).
- We implemented a multithreaded TCP server in Rust to listen for these packets and decode them into strongly-typed `SynthEvent` enums (e.g., `NoteOn`, `ParamChange`).

### 2.2 DSP and Polyphony Implementation
With the protocol decoded, we built the synthesis backend using `cpal` for audio device output and `dasp` for signal processing:
- **Voice Allocator**: Implemented a 16-voice polyphonic engine with a thread-safe, channel-based event dispatcher. We used an LRU (Least Recently Used) voice-stealing algorithm to handle overflowing polyphony gracefully.
- **Oscillators (VCOs)**: Ported the core waveforms (Sine, Triangle, Sawtooth, Square) and implemented a Linear Congruential Generator (LCG) for the Noise channel.
- **Filters and Envelopes**: Recreated the analog warmth using a 2-pole Cook-book Biquad Resonant Lowpass Filter, modulated by newly written ADSR envelope generators for both Amplitude and Filter cutoff.

## 3. Porting Process: The Graphical User Interface
### 3.1 Analyzing the Brighton Framework
The original `brighton` GUI consisted of over 50,000 lines of C code heavily tied to X11, defining the specific widget layouts for 42+ synthesizers (e.g., `miniApp`, `jupiterApp`). Parsing these C structs dynamically proved complex.

### 3.2 Building a Native Rust GUI
Instead of maintaining the X11 bindings, we architected a native Rust application using `eframe` and `egui` (an immediate mode GUI library).
- We implemented a standalone GUI binary (`src/bin/gui.rs`) that natively connects to the `rust-bristol` engine over TCP port 5028.
- **Proof of Concept**: We manually mapped the UI layout for the **miniApp** (Minimoog emulator). The new `egui` interface features fully interactive sliders for the 3 VCOs, Filter, Envelopes, and Global settings. 
- When a user interacts with the UI, the Rust GUI constructs the exact same 14-byte `SLab` Sysex packets the legacy C code used and dispatches them to the engine.

## 4. Final Architecture and Result

The port is highly successful. We have completely eliminated the legacy C and X11 dependencies, resulting in a 100% pure Rust stack:

```mermaid
flowchart LR
    user([User]) -->|Interacts| egui[Native Rust GUI (egui)]
    egui -->|SLab Packets<br/>TCP (port 5028)| rust_engine[rust-bristol Engine]
    rust_engine -->|Audio Stream (cpal)| out[(Speakers)]
```

### 4.1 Parameter Mappings
The continuous UI parameters (0.0 to 1.0) are mapped into the raw 14-bit integer values required by the SLab protocol:

| Target Component | Operator | Controller | Function |
| :--- | :--- | :--- | :--- |
| **VCO 1/2/3** | `0/1/2` | `0` | Waveform |
| **VCO 1/2/3** | `0/1/2` | `2` | Detune / Fine Tune |
| **VCO 1/2/3** | `0/1/2` | `3` | Level (Gain) |
| **Filter ADSR** | `3` | `0/1/2/3` | Attack / Decay / Sustain / Release |
| **Filter** | `4` | `0/1/2` | Cutoff / Resonance / Env Mod Depth |
| **Amp ADSR** | `5` | `0/1/2/3` | Attack / Decay / Sustain / Release |
| **Global** | `10` | `0` | Master Tune |

### 4.2 How to Run
The system is divided into two separate binaries within the same Cargo workspace.

**Start the Audio Engine:**
```bash
cargo run --release
```

**Start the Native Rust GUI:**
```bash
cargo run --bin gui
```
