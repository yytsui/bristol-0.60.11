# Operator palette reference

The **palette** is the engine's library of DSP operators. An algorithm picks
operators from it by **index** when it calls
`initSoundAlgo(paletteIndex, slot, …)`. The table is `bristolPalette[]` in
`bristol/palette.h`.

## Index → operator

| Index | Factory | Operator / role | Source |
| --- | --- | --- | --- |
| 0 | `dcoinit` | Digital oscillator (DCO) | `bristol/dco.c` |
| 1 | `envinit` | ADSR envelope | `bristol/envelope.c` |
| 2 | `dcainit` | Amplifier (DCA) | `bristol/dca.c` |
| 3 | `filterinit` | Filter | `bristol/filter.c` |
| 4 | `noiseinit` | Noise source | `bristol/noise.c` |
| 5 | `hammondinit` | Hammond tonewheel oscillator | `bristol/hammond.c` |
| 6 | `resinit` | Resonator | `bristol/resonator.c` |
| 7 | `leslieinit` | Leslie (effect) | (effects) |
| 8 | `prophetdcoinit` | Prophet oscillator | `bristol/prophetdco.c` |
| 9 | `dxopinit` | DX operator (FM) | `bristol/dxop.c` |
| 10 | `hpfinit` | High‑pass filter | `bristol/hpf.c` |
| 11 | `junodcoinit` | Juno oscillator | `bristol/junodco.c` |
| 12 | `chorusinit` | Chorus (effect) | |
| 13 | `vchorusinit` | Vibrato chorus | `bristol/vibrachorus.c` |
| 14 | `filter2init` | Filter (alternate model) | `bristol/filter2.c` |
| 15 | `expdcoinit` | Explorer oscillator | `bristol/expdco.c` |
| 16 | `lfoinit` | LFO | `bristol/lfo.c` |
| 17 | `voxdcoinit` | Vox oscillator | `bristol/vox.c` |
| 18 | `sdcoinit` | String/Solina oscillator | `bristol/sdco.c` |
| 19 | `arpdcoinit` | ARP oscillator | `bristol/arpdco.c` |
| 20 | `ringmodinit` | Ring modulator | `bristol/ringmod.c` |
| 21 | `eswitchinit` | Electronic switch | `bristol/electroswitch.c` |
| 22 | `reverbinit` | Reverb (effect) | `bristol/reverb.c` |
| 23 | `followerinit` | Envelope follower | `bristol/follower.c` |
| 24 | `aksdcoinit` | EMS (AKS) oscillator | `bristol/aksdco.c` |
| 25 | `aksenvinit` | EMS envelope | `bristol/aksenv.c` |
| 26 | `aksreverbinit` | EMS reverb | `bristol/aksreverb.c` |
| 27 | `aksfilterinit` | EMS filter | `bristol/aksfilter.c` |
| 28 | `hammondchorusinit` | Hammond chorus | `bristol/hammondchorus.c` |
| 29 | `quantuminit` | Granular grain generator | (granular) |
| 30 | `bit1oscinit` | Bit‑One oscillator | `bristol/bit1osc.c` |
| 31 | `cs80oscinit` | CS‑80 oscillator | `bristol/cs80osc.c` |
| 32 | `cs80envinit` | CS‑80 envelope | `bristol/cs80env.c` |
| 33 | `trilogyoscinit` | Trilogy oscillator | `bristol/trilogyosc.c` |
| 34 | `env5stageinit` | 5‑stage envelope | `bristol/env5stage.c` |
| 35 | `nroinit` | Non‑resonant oscillator | `bristol/nro.c` |

(Indices above 35 are unused placeholders in this release.)

!!! note "Use the index, not the name"
    `initSoundAlgo`'s first argument is the **palette index**, e.g. `0` for a
    DCO. The Minimoog's `bristolMMInit` uses indices `0,0,0,1,3,1,2,4` to build
    three oscillators, two envelopes, a filter, an amp, and noise.

## The operator interface

Every factory returns a `bristolOP` with this shape (see `bristol/dco.c:318` for
the canonical implementation):

```c
(*operator)->operate = operate;   // per-audio-block DSP
(*operator)->param   = param;     // apply a parameter change
(*operator)->reset   = reset;     // per-note reset
(*operator)->destroy = destroy;

specs->spec.opname   = "...";
specs->spec.pcount   = PCOUNT;    // number of parameters
specs->spec.iocount  = IOCOUNT;   // number of audio ports
specs->spec.localsize = sizeof(<per-voice local state>);

/* one descriptor per parameter: name, type, range, UI hint */
specs->spec.param[n] = { pname, description, type, low, high, flags };
```

* `operate(op, voice, param, local)` reads `specs->spec.io[].buf` input ports and
  writes the output port(s).
* `param(op, param, index, value)` stores parameter `index`. Shaping (e.g.
  mapping 0–1 to an octave multiplier or wavetable selection) lives here.
* Per‑voice mutable state goes in `local` (sized by `localsize`), so one operator
  instance can serve many simultaneous voices.

## Parameter value types

Parameter descriptors use these `type` values (from `include/bristol/bristol.h`):

| Type | Meaning |
| --- | --- |
| `BRISTOL_FLOAT` | continuous float in `[low, high]` |
| `BRISTOL_INT` | integer in `[low, high]` |
| `BRISTOL_ENUM` | discrete selection (e.g. waveform) |
| `BRISTOL_TOGGLE` | on/off |

To write a brand‑new operator, copy `bristol/dco.c`, change the `operate()` DSP
and the parameter descriptors, and register its `init` factory in the next free
slot of `bristolPalette[]`. For most new synths you can reuse existing operators
and won't need to do this.
