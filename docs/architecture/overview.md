# Architecture overview

Bristol is split into two processes that mirror each other, plus a launcher
script and shared libraries.

## The pieces

| Component | What it is | Key directories |
| --- | --- | --- |
| **`bristol`** | The **audio engine**. Owns the audio device and the MIDI input, runs the real‑time synthesis loop, and holds one *voice algorithm* per active emulation. | `bristol/`, `libbristolaudio/`, `libbristolmidi/` |
| **`brighton`** | The **GUI**. Renders the synth's front panel from bitmaps, turns mouse/keyboard input into control changes, and ships them to the engine. | `brighton/`, `libbrighton/`, `libbrightonX11/` |
| **`startBristol`** | A shell launcher that parses `-mini`, `-jack`, etc., starts the engine, then starts the GUI and connects them. | `bin/startBristol` |
| **Shared libs** | MIDI transport, audio backends (ALSA/JACK/OSS/PulseAudio), and the widget toolkit Brighton draws with. | `libbristol*`, `libbrighton*` |
| **Memory & art** | Preset banks (`*.mem`) and the XPM bitmaps used to draw panels. | `memory/`, `bitmaps/` |

## How a key‑press becomes sound

```mermaid
sequenceDiagram
    participant U as You
    participant B as brighton (GUI)
    participant E as bristol (engine)
    participant A as Audio device

    Note over B,E: startup
    B->>E: open TCP control socket
    B->>E: HELLO + algorithm index (e.g. BRISTOL_MINI)
    E->>E: bristolAlgos[index].initialise() builds a voice
    E-->>B: ACK (assigns a "SID" = synth id)
    B->>E: initial parameter values (from miniInit + memory)

    Note over U,A: playing
    U->>B: turn a knob
    B->>E: (operator, parameter, value)
    E->>E: apply to voice's operator
    U->>E: MIDI note on (keyboard)
    E->>E: allocate voice, run operate() per audio block
    E->>A: PCM samples
```

There are two distinct event streams reaching the engine:

1. **Control changes** from the GUI (knobs, switches, preset loads) over the
   TCP control socket. These adjust *parameters* of the voice.
2. **MIDI notes** (from the GUI's on‑screen keyboard or a real MIDI device).
   These trigger *voices* and feed pitch/velocity into the synthesis.

## The two‑sided definition of a synth

Adding an emulation means writing **both halves** and registering each in its
own table:

```mermaid
flowchart TB
    subgraph GUI side  [brighton]
      app["brightonApp xxxApp<br/>(brighton/brightonXxx.c)"]
      reg1["synthesisers[BRISTOL_XXX] = &xxxApp<br/>(brighton/brighton.c)"]
      arg["arg parse: -xxx → synthtype<br/>(brighton/brighton.c)"]
    end
    subgraph Engine side  [bristol]
      algo["bristolXxxInit()<br/>(bristol/bristolXxx.c)"]
      reg2["bristolAlgos[BRISTOL_XXX] = {bristolXxxInit, \"xxx\"}<br/>(bristol/palette.h)"]
    end
    arg --> reg1 --> app
    app -. HELLO carries the index .-> reg2 --> algo
```

The **synthtype index** (e.g. `BRISTOL_MINI = 0x0000`, defined in
`include/bristol/bristol.h`) is the single integer that ties the GUI side to the
engine side. The GUI selects it from the command line and sends it in the HELLO
message; the engine uses it to look up which algorithm to instantiate.

Read on:

* [The engine](engine.md) — what an algorithm and an operator are.
* [The GUI](gui.md) — what a `brightonApp` and its dispatch table are.
* [The control protocol](protocol.md) — the exact message format that joins them.
