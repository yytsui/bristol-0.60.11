use eframe::egui;
use std::net::TcpStream;
use std::io::Write;
use std::sync::mpsc::{channel, Sender, Receiver};
use std::thread;

// --- Networking & SLab Protocol ---
struct MidiClient {
    tx: Sender<Vec<u8>>,
}

impl MidiClient {
    fn new(addr: &str) -> Option<Self> {
        let mut stream = TcpStream::connect(addr).ok()?;
        let (tx, rx): (Sender<Vec<u8>>, Receiver<Vec<u8>>) = channel();
        
        // Background thread to send data to the synth engine
        thread::spawn(move || {
            // SLab Initial Handshake
            // HELLO
            let _ = stream.write_all(&build_slab(0, 127, 0, 0x2000 | 32));
            let mut ack = [0u8; 14];
            let _ = std::io::Read::read_exact(&mut stream, &mut ack);
            let sid = ack[11] | (ack[12] << 7);
            
            // MIDICHANNEL
            let _ = stream.write_all(&build_slab(sid, 127, 0, 0x0700 | 0));
            let _ = std::io::Read::read_exact(&mut stream, &mut ack);
            
            // REQSTART
            let _ = stream.write_all(&build_slab(sid, 127, 0, 0x0100));
            let _ = std::io::Read::read_exact(&mut stream, &mut ack);

            // INIT ALGO
            let _ = stream.write_all(&build_slab(sid, 127, 0, 0x0600 | 0));
            let _ = std::io::Read::read_exact(&mut stream, &mut ack);

            // Main loop to send param changes
            while let Ok(msg) = rx.recv() {
                // Ensure we patch in the correct SID (channel ID in SLab packet)
                let mut packet = msg.clone();
                packet[7] = sid;
                if let Err(_) = stream.write_all(&packet) {
                    break;
                }
            }
        });

        Some(Self { tx })
    }

    fn send_param_change(&self, operator: u8, controller: u8, value: u16) {
        let msg = build_slab(0, operator, controller, value);
        let _ = self.tx.send(msg);
    }
}

fn build_slab(channel: u8, op: u8, ctrl: u8, val: u16) -> Vec<u8> {
    let val_lsb = (val & 0x7F) as u8;
    let val_msb = ((val >> 7) & 0x7F) as u8;
    vec![
        0xF0,
        83, 76, 97, 98,
        12, 4,
        channel, 0,
        op, ctrl,
        val_lsb, val_msb,
        0xF7
    ]
}

// --- App State ---
struct SynthGuiApp {
    client: Option<MidiClient>,
    
    // Param Values (normalized 0.0 - 1.0)
    vco1_wave: f32, vco1_tune: f32, vco1_level: f32,
    vco2_wave: f32, vco2_tune: f32, vco2_level: f32,
    vco3_wave: f32, vco3_tune: f32, vco3_level: f32,
    
    filter_cutoff: f32, filter_res: f32, filter_env_mod: f32,
    filter_a: f32, filter_d: f32, filter_s: f32, filter_r: f32,
    amp_a: f32, amp_d: f32, amp_s: f32, amp_r: f32,
    master_tune: f32,
}

impl Default for SynthGuiApp {
    fn default() -> Self {
        Self {
            client: MidiClient::new("127.0.0.1:5028"),
            vco1_wave: 0.0, vco1_tune: 0.5, vco1_level: 0.8,
            vco2_wave: 0.0, vco2_tune: 0.5, vco2_level: 0.8,
            vco3_wave: 0.0, vco3_tune: 0.5, vco3_level: 0.8,
            filter_cutoff: 0.8, filter_res: 0.2, filter_env_mod: 0.5,
            filter_a: 0.1, filter_d: 0.3, filter_s: 0.5, filter_r: 0.2,
            amp_a: 0.1, amp_d: 0.3, amp_s: 1.0, amp_r: 0.2,
            master_tune: 0.5,
        }
    }
}

fn draw_knob(ui: &mut egui::Ui, label: &str, val: &mut f32, op: u8, ctrl: u8, client: Option<&MidiClient>) {
    ui.vertical(|ui| {
        let mut changed = false;
        let response = ui.add(egui::Slider::new(val, 0.0..=1.0).text(label).vertical());
        if response.changed() {
            changed = true;
        }
        if changed {
            if let Some(client) = client {
                let slab_val = (*val * 16383.0) as u16;
                client.send_param_change(op, ctrl, slab_val);
            }
        }
    });
}

impl eframe::App for SynthGuiApp {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        // Set up dark theme
        ui.ctx().set_visuals(egui::Visuals::dark());

        egui::CentralPanel::default().show_inside(ui, |ui| {
            ui.heading("Rust-Bristol miniApp (egui Port)");
            if self.client.is_none() {
                ui.colored_label(egui::Color32::RED, "Not connected to Synth Engine (port 5028)!");
            } else {
                ui.colored_label(egui::Color32::GREEN, "Connected to Engine");
            }
            ui.separator();
            
            ui.horizontal(|ui| {
                // VCO 1
                ui.group(|ui| {
                    ui.label("VCO 1");
                    ui.horizontal(|ui| {
                        draw_knob(ui, "Wave", &mut self.vco1_wave, 0, 0, self.client.as_ref());
                        draw_knob(ui, "Tune", &mut self.vco1_tune, 0, 2, self.client.as_ref());
                        draw_knob(ui, "Level", &mut self.vco1_level, 0, 3, self.client.as_ref());
                    });
                });
                
                // VCO 2
                ui.group(|ui| {
                    ui.label("VCO 2");
                    ui.horizontal(|ui| {
                        draw_knob(ui, "Wave", &mut self.vco2_wave, 1, 0, self.client.as_ref());
                        draw_knob(ui, "Tune", &mut self.vco2_tune, 1, 2, self.client.as_ref());
                        draw_knob(ui, "Level", &mut self.vco2_level, 1, 3, self.client.as_ref());
                    });
                });
                
                // VCO 3
                ui.group(|ui| {
                    ui.label("VCO 3");
                    ui.horizontal(|ui| {
                        draw_knob(ui, "Wave", &mut self.vco3_wave, 2, 0, self.client.as_ref());
                        draw_knob(ui, "Tune", &mut self.vco3_tune, 2, 2, self.client.as_ref());
                        draw_knob(ui, "Level", &mut self.vco3_level, 2, 3, self.client.as_ref());
                    });
                });
            });

            ui.separator();
            
            ui.horizontal(|ui| {
                // Filter
                ui.group(|ui| {
                    ui.label("Filter");
                    ui.horizontal(|ui| {
                        draw_knob(ui, "Cutoff", &mut self.filter_cutoff, 4, 0, self.client.as_ref());
                        draw_knob(ui, "Res", &mut self.filter_res, 4, 1, self.client.as_ref());
                        draw_knob(ui, "Env Mod", &mut self.filter_env_mod, 4, 2, self.client.as_ref());
                    });
                });
                
                // Filter Env
                ui.group(|ui| {
                    ui.label("Filter Env");
                    ui.horizontal(|ui| {
                        draw_knob(ui, "A", &mut self.filter_a, 3, 0, self.client.as_ref());
                        draw_knob(ui, "D", &mut self.filter_d, 3, 1, self.client.as_ref());
                        draw_knob(ui, "S", &mut self.filter_s, 3, 2, self.client.as_ref());
                        draw_knob(ui, "R", &mut self.filter_r, 3, 3, self.client.as_ref());
                    });
                });
                
                // Amp Env
                ui.group(|ui| {
                    ui.label("Amp Env");
                    ui.horizontal(|ui| {
                        draw_knob(ui, "A", &mut self.amp_a, 5, 0, self.client.as_ref());
                        draw_knob(ui, "D", &mut self.amp_d, 5, 1, self.client.as_ref());
                        draw_knob(ui, "S", &mut self.amp_s, 5, 2, self.client.as_ref());
                        draw_knob(ui, "R", &mut self.amp_r, 5, 3, self.client.as_ref());
                    });
                });
            });
            
            ui.separator();
            
            ui.group(|ui| {
                ui.label("Global");
                draw_knob(ui, "Master Tune", &mut self.master_tune, 10, 0, self.client.as_ref());
            });
        });
    }
}

fn main() -> eframe::Result<()> {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([800.0, 600.0])
            .with_title("Rust-Bristol Mini GUI"),
        ..Default::default()
    };
    eframe::run_native(
        "Rust-Bristol Mini GUI",
        options,
        Box::new(|_cc| Ok(Box::new(SynthGuiApp::default()))),
    )
}
