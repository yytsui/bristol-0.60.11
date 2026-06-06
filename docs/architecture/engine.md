# The engine (`bristol`)

The engine is a real‑time synthesis server. It owns the audio device, accepts
control and MIDI input, and renders audio by running **voice algorithms** built
from reusable DSP **operators**.

## Key data structures

| Type | Meaning | Defined in |
| --- | --- | --- |
| `audioMain` | Global engine state: sample rate, block size, the **operator palette**, the list of active synths. | `include/bristol/bristol.h` |
| `Baudio` (a.k.a. `bristolAudio`) | One **active emulation** ("bristol audio"): its operator chain, voice count, MIDI channel, and the `operate`/`param`/`destroy` callbacks. | `include/bristol/bristol.h` |
| `bristolOP` | One **operator instance** (an oscillator, filter, envelope…). Holds `operate`, `param`, `reset`, and its `specs`. | `include/bristol/bristol.h` |
| `bristolVoice` | One **playing note**: which `Baudio` it belongs to, its frequency, key/velocity, envelope state. | `include/bristol/bristol.h` |

The relationship:

```mermaid
flowchart TD
    audioMain -->|palette of operator factories| palette["bristolPalette[]"]
    audioMain -->|list of active synths| baudio["Baudio (one per -mini, -juno, ...)"]
    baudio -->|sound[0..soundCount-1]| ops["bristolOP operators<br/>(DCO, filter, ADSR, ...)"]
    baudio -->|operate / param / destroy| cbs[callbacks]
    voice["bristolVoice (a held note)"] --> baudio
```

## Operators: the DSP building blocks

An **operator** is a self‑contained DSP block with a uniform interface. The
canonical example is the digital oscillator in `bristol/dco.c`. Every operator
exposes the same shape (`bristol/dco.c:318`):

```c
bristolOP *
dcoinit(bristolOP **operator, int index, int samplerate, int samplecount)
{
    *operator = bristolOPinit(operator, index, samplecount);

    (*operator)->operate = operate;   // (1) the per-block DSP routine
    (*operator)->destroy = destroy;
    (*operator)->reset   = reset;
    (*operator)->param   = param;     // (2) apply a parameter change

    specs = bristolmalloc0(sizeof(bristolDCO));
    (*operator)->specs = (bristolOPSpec *) specs;

    specs->spec.opname   = OPNAME;
    specs->spec.pcount   = PCOUNT;    // (3) how many parameters
    specs->spec.iocount  = IOCOUNT;   // (4) how many audio in/out ports
    specs->spec.localsize = sizeof(bristolDCOlocal);

    /* describe each parameter: name, type, range, UI hint */
    specs->spec.param[0].pname = "waveform";
    specs->spec.param[0].type  = BRISTOL_ENUM;
    specs->spec.param[0].low   = 0;
    specs->spec.param[0].high  = 5;
    ...
}
```

1. `operate()` runs once per audio block, reading its input buffers and writing
   its output buffer (see below).
2. `param()` receives a parameter index + value and stores it (often with
   shaping, e.g. mapping 0–1 onto an octave multiplier).
3. `pcount` / `iocount` declare the operator's parameter and port counts.

The `operate()` routine for the DCO works on buffers handed to it via its
`specs->spec.io[]` ports (`bristol/dco.c:228`):

```c
count = specs->spec.io[DCO_OUT_IND].samplecount;
ib = specs->spec.io[DCO_IN_IND].buf;   // frequency/phase input
ob = specs->spec.io[DCO_OUT_IND].buf;  // audio output
gain  = param->param[3].float_val;
... // fill ob[0..count-1] from the selected wavetable
```

### The operator palette

All operator factories are registered, by index, in
`bristol/palette.h` (the `bristolPalette[]` array). The index is how an
algorithm asks for an operator. The first few:

| Index | Factory | Operator |
| --- | --- | --- |
| 0 | `dcoinit` | digital oscillator (DCO) |
| 1 | `envinit` | ADSR envelope |
| 2 | `dcainit` | amplifier (DCA) |
| 3 | `filterinit` | filter |
| 4 | `noiseinit` | noise source |
| 5 | `hammondinit` | Hammond tonewheel oscillator |
| … | … | … |

The full table is in the [operator palette reference](../reference/operator-palette.md).

## Algorithms: assembling a voice

A **synth algorithm** is a function `bristolXxxInit(audioMain *, Baudio *)` that
wires operators into a voice. The Minimoog's is `bristol/bristolmm.c:527`:

```c
int
bristolMMInit(audioMain *audiomain, Baudio *baudio)
{
    baudio->soundCount = 8;            // (1) eight operators in this voice
    baudio->sound  = bristolmalloc0(sizeof(bristolOP *) * baudio->soundCount);
    baudio->effect = bristolmalloc0(sizeof(bristolOP *) * baudio->soundCount);

    initSoundAlgo(0, 0, baudio, audiomain, baudio->sound); // (2) DCO  -> slot 0
    initSoundAlgo(0, 1, baudio, audiomain, baudio->sound); //     DCO  -> slot 1
    initSoundAlgo(0, 2, baudio, audiomain, baudio->sound); //     DCO  -> slot 2
    initSoundAlgo(1, 3, baudio, audiomain, baudio->sound); //     ADSR -> slot 3
    initSoundAlgo(3, 4, baudio, audiomain, baudio->sound); //     filter -> slot 4
    initSoundAlgo(1, 5, baudio, audiomain, baudio->sound); //     ADSR -> slot 5
    initSoundAlgo(2, 6, baudio, audiomain, baudio->sound); //     DCA  -> slot 6
    initSoundAlgo(4, 7, baudio, audiomain, baudio->sound); //     noise -> slot 7

    baudio->param   = bristolGlobalController;  // (3) global param handler
    baudio->destroy = destroyOneMMVoice;
    baudio->operate = operateOneMMVoiceFinal;   // (4) the synthesis routine
    ...
}
```

1. `soundCount` is the number of operator slots in the voice.
2. `initSoundAlgo(paletteIndex, slot, …)` instantiates palette operator
   `paletteIndex` into `baudio->sound[slot]`. So slot 0–2 are three oscillators,
   slot 3/5 are the two envelopes, slot 4 the filter, slot 6 the amp, slot 7
   noise — exactly the Minimoog topology.
3. `baudio->param` is the **global controller** — it handles parameter messages
   addressed to the synth as a whole (master tune, glide, mod routing). See
   [the protocol](protocol.md).
4. `baudio->operate` is the per‑voice render function.

!!! tip "`initSoundAlgo` is your main tool"
    Building a new synth is largely a matter of choosing which palette operators
    to drop into which slots, then writing the `operate()` that connects them.

## The synthesis loop: `operate()`

For every active voice, every audio block, the engine calls
`baudio->operate(audiomain, voice, baudio, startbuf)`. The Minimoog's is
`operateOneMMVoiceFinal` (`bristol/bristolmm.c:196`). It manually patches
operators together by pointing their I/O buffers at shared scratch buffers and
calling each operator's `operate()`:

```c
/* point oscillator 3's ports at the freq and osc3 buffers, then run it */
audiomain->palette[(*baudio->sound[2]).index]->specs->io[0].buf = freqbuf;
audiomain->palette[(*baudio->sound[2]).index]->specs->io[1].buf = osc3buf;
(*baudio->sound[2]).operate(
    audiomain->palette[(*baudio->sound[2]).index],
    voice,
    (*baudio->sound[2]).param,
    baudio->locals[voice->index][2]);

/* mix it in only if the MIX_OSC3 flag is set */
if (baudio->mixflags & MIX_OSC3)
    bufmerge(osc3buf, gain, outbuf, 1.0, count);
```

Two ideas to take away:

* **Patching is explicit C code.** There is no generic graph engine; each
  algorithm's `operate()` hand‑wires which operator feeds which, in what order,
  using scratch buffers (`freqbuf`, `osc3buf`, `filtbuf`, `adsrbuf`, …).
* **`mixflags` gates the routing.** Switches on the panel set bits in
  `baudio->mixflags` (e.g. `MIX_OSC3`, `OSC3_TRACKING`, `FILTER_MOD`); the
  `operate()` reads those bits to decide what to include. This is how on/off
  toggles change the signal path without rebuilding the voice.

## How the engine receives a parameter

Incoming control messages are routed in `bristol/midihandlers.c:545`:

```c
if (msg->params.bristol.operator < baudio->soundCount) {
    /* address an operator slot: param index is the "controller" field */
    palette[ baudio->sound[op]->index ]->param(
        palette[ baudio->sound[op]->index ],
        baudio->sound[op]->param,
        msg->params.bristol.controller,   // which parameter of the operator
        adjusted);                        // the value
} else {
    /* otherwise it's a synth-global parameter */
    baudio->param(baudio,
        msg->params.bristol.operator,
        msg->params.bristol.controller,
        adjusted);
}
```

So the wire field named **`operator` selects the operator slot**, and the field
named **`controller` selects the parameter within that operator**. Slot numbers
`>= soundCount` are treated as **global** and handed to `baudio->param`. The
exact field naming (it is genuinely counter‑intuitive) is covered in detail in
[the control protocol](protocol.md).

## Where the algorithm gets called

When the GUI sends HELLO with a synthtype index, the engine's audio thread looks
the algorithm up in `bristolAlgos[]` and calls it (`bristol/audiothread.c:745`):

```c
if (bristolAlgos[audiomain->midiflags & BRISTOL_PARAMMASK].initialise)
    bristolAlgos[audiomain->midiflags & BRISTOL_PARAMMASK].initialise(
        audiomain, baudio);
```

`bristolAlgos[]` (in `bristol/palette.h`) is the engine‑side registry keyed by
synthtype — see the [synth registry reference](../reference/synth-registry.md).
