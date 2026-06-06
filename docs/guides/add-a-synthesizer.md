# Add a synthesizer

This is the end‑to‑end recipe for adding your own emulation. We build a small,
real example — **"MySynth"**, a 1‑oscillator → filter → amplifier mono synth — by
reusing existing operators. You will touch both halves (GUI and engine) and three
registries.

By the end you'll run it with:

```sh
startBristol -mysynth
```

!!! tip "Copy, don't start from scratch"
    Every emulation already in the tree is a working template. The Minimoog
    (`brighton/brightonMini.c` + `bristol/bristolmm.c`) is the simplest complete
    pair — copy it and trim. The instructions below assume that approach.

## The shape of the work

```mermaid
flowchart TB
    subgraph "1. Pick an id"
      id["BRISTOL_MYSYNTH in include/bristol/bristol.h"]
    end
    subgraph "2. Engine half"
      e1["bristol/bristolmysynth.c<br/>bristolMySynthInit + operate + param"]
      e2["register in bristol/palette.h"]
      e3["add to bristol/Makefile.am"]
    end
    subgraph "3. GUI half"
      g1["brighton/brightonMySynth.c<br/>mysynthApp + locations + dispatch"]
      g2["register in brighton/brighton.c"]
      g3["add to brighton/Makefile.am"]
    end
    subgraph "4. Data"
      d1["memory/mysynth/mysynth0.mem"]
    end
    id --> e1 --> e2 --> e3
    id --> g1 --> g2 --> g3
    g1 --> d1
```

---

## Step 1 — Allocate a synthtype id

In `include/bristol/bristol.h`, add a constant after the last one, using the next
free value (this release uses up to `0x002d`; `BRISTOL_SYNTHCOUNT` is 64):

```c
#define BRISTOL_MYSYNTH     0x002e
```

This single integer ties the GUI and engine halves together. (See the
[synth registry reference](../reference/synth-registry.md).)

---

## Step 2 — Write the engine algorithm

Create `bristol/bristolmysynth.c`. The two essential functions are the **init**
(assemble the voice) and the **operate** (render it). Start from `bristolmm.c`
and cut it down to one oscillator.

### 2a. The init function

```c
#include "bristol.h"

extern int bristolGlobalController(Baudio *, u_char, u_char, float);
static int operateOneMySynthVoice(audioMain *, bristolVoice *, Baudio *, float *);
static int destroyOneMySynthVoice(audioMain *, Baudio *);

int
bristolMySynthInit(audioMain *audiomain, Baudio *baudio)
{
    baudio->soundCount = 4;                 /* osc, env, filter, amp */
    baudio->sound  = bristolmalloc0(sizeof(bristolOP *) * baudio->soundCount);
    baudio->effect = bristolmalloc0(sizeof(bristolOP *) * baudio->soundCount);

    initSoundAlgo(0, 0, baudio, audiomain, baudio->sound); /* DCO   -> slot 0 */
    initSoundAlgo(1, 1, baudio, audiomain, baudio->sound); /* ADSR  -> slot 1 */
    initSoundAlgo(3, 2, baudio, audiomain, baudio->sound); /* filter-> slot 2 */
    initSoundAlgo(2, 3, baudio, audiomain, baudio->sound); /* DCA   -> slot 3 */

    baudio->param   = bristolGlobalController;  /* reuse the standard globals */
    baudio->destroy = destroyOneMySynthVoice;
    baudio->operate = operateOneMySynthVoice;

    baudio->mixlocals = bristolmalloc0(sizeof(float) * 16);
    return 0;
}
```

The palette indices (`0`=DCO, `1`=ADSR, `3`=filter, `2`=DCA) come from the
[operator palette](../reference/operator-palette.md). The **slot** numbers are
how the GUI will address each operator.

### 2b. The operate function

`operate` runs per voice, per audio block. Patch operators by pointing their I/O
ports at scratch buffers and calling each one in order:

```c
static float *freqbuf = NULL, *envbuf = NULL, *filtbuf = NULL;

static int
operateOneMySynthVoice(audioMain *audiomain, bristolVoice *voice,
                       Baudio *baudio, float *startbuf)
{
    int count = audiomain->samplecount;
    bristolMySynthLocal *local = ...;       /* per-voice state, optional */

    if (freqbuf == NULL) freqbuf = bristolmalloc0(audiomain->segmentsize);
    if (envbuf  == NULL) envbuf  = bristolmalloc0(audiomain->segmentsize);
    if (filtbuf == NULL) filtbuf = bristolmalloc0(audiomain->segmentsize);

    /* (1) envelope -> envbuf */
    audiomain->palette[(*baudio->sound[1]).index]->specs->io[0].buf = envbuf;
    (*baudio->sound[1]).operate(
        audiomain->palette[(*baudio->sound[1]).index],
        voice, (*baudio->sound[1]).param, baudio->locals[voice->index][1]);

    /* (2) oscillator: freq in, audio out into startbuf */
    fillFreqTable(baudio, voice, freqbuf, count, 1);   /* pitch -> freqbuf */
    audiomain->palette[(*baudio->sound[0]).index]->specs->io[0].buf = freqbuf;
    audiomain->palette[(*baudio->sound[0]).index]->specs->io[1].buf = startbuf;
    (*baudio->sound[0]).operate(
        audiomain->palette[(*baudio->sound[0]).index],
        voice, (*baudio->sound[0]).param, baudio->locals[voice->index][0]);

    /* (3) filter: audio in (startbuf), env mod in, out into filtbuf */
    audiomain->palette[(*baudio->sound[2]).index]->specs->io[0].buf = startbuf;
    audiomain->palette[(*baudio->sound[2]).index]->specs->io[1].buf = envbuf;
    audiomain->palette[(*baudio->sound[2]).index]->specs->io[2].buf = filtbuf;
    (*baudio->sound[2]).operate(
        audiomain->palette[(*baudio->sound[2]).index],
        voice, (*baudio->sound[2]).param, baudio->locals[voice->index][2]);

    /* (4) amp: filtered audio * env -> startbuf (the voice output) */
    audiomain->palette[(*baudio->sound[3]).index]->specs->io[0].buf = filtbuf;
    audiomain->palette[(*baudio->sound[3]).index]->specs->io[1].buf = envbuf;
    audiomain->palette[(*baudio->sound[3]).index]->specs->io[2].buf = startbuf;
    (*baudio->sound[3]).operate(
        audiomain->palette[(*baudio->sound[3]).index],
        voice, (*baudio->sound[3]).param, baudio->locals[voice->index][3]);

    return 0;
}
```

!!! note "Exact port indices vary per operator"
    The number and meaning of `io[]` ports differ between operators; copy the
    patching from a synth that already uses the same operator (e.g. the Minimoog
    for DCO/filter/DCA) and adjust. The pattern — *set `io[].buf`, then call
    `operate()`* — is always the same.

The `destroy` function just frees what `init` allocated (copy
`destroyOneMMVoice` from `bristolmm.c`).

### 2c. Register the algorithm

In `bristol/palette.h`, declare it and add it to `bristolAlgos[]` **at the index
matching `BRISTOL_MYSYNTH` (0x2e)**. Because the array is positional, you may need
to fill intervening unused slots with `{NULL, NULL}` (most are already present):

```c
extern int bristolMySynthInit();
...
/* in bristolAlgos[], at position 0x2e */
{bristolMySynthInit, "mysynth"},
```

---

## Step 3 — Write the GUI panel

Create `brighton/brightonMySynth.c`, again starting from `brightonMini.c`.

### 3a. Declare the controls

Trim `locations[]` to the controls your synth has. Index order is the control's
identity:

```c
#define DEVICE_COUNT 8
#define ACTIVE_DEVS  6   /* the rest are memory/midi buttons */

static brightonLocations locations[DEVICE_COUNT] = {
/* 0 */ {"Tune",        0, 50,  100, 80, 80, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, BRIGHTON_NOTCH},
/* 1 */ {"Waveform",    0, 150, 100, 80, 80, 0, 5, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
/* 2 */ {"Filter Freq", 0, 300, 100, 80, 80, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
/* 3 */ {"Filter Res",  0, 400, 100, 80, 80, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
/* 4 */ {"Attack",      0, 550, 100, 80, 80, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
/* 5 */ {"Release",     0, 650, 100, 80, 80, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
    ...
};
```

Coordinates are per‑mille of the panel (a virtual 1000×1000 space). Reuse the
existing knob bitmaps — no new artwork is required to get sound.

### 3b. The `brightonApp`

```c
brightonApp mysynthApp = {
    "mysynth",
    0,
    "bitmaps/textures/wood6.xpm",
    0,
    mysynthInit,            /* init callback */
    mysynthConfigure,
    midiCallback,
    destroySynth,
    {1, 100, 2, 2, 5, 520, 0, 0},   /* emulation defaults */
    700, 400, 0, 0,
    3,                              /* control panel + keyboard + mods */
    {
        { "MySynth", 0, "bitmaps/textures/metal6.xpm", BRIGHTON_STRETCH,
          0, mysynthConfigure, mysynthCallback,
          15, 25, 970, 550, DEVICE_COUNT, locations },
        { "Keyboard", 0, "bitmaps/newkeys/ekbg.xpm",
          0x020|BRIGHTON_STRETCH|BRIGHTON_KEY_PANEL, 0, 0, keyCallback,
          150, 700, 845, 280, KEY_COUNT_3OCTAVE, keys3octave },
        { "Mods", "bitmaps/blueprints/mods.xpm", "bitmaps/textures/metal6.xpm",
          BRIGHTON_STRETCH, 0, 0, modCallback, 15, 700, 145, 280, 2, mods },
    }
};
```

### 3c. Wire the dispatch table

In `mysynthInit`, connect each control index to an `(operator slot, parameter)`
pair. **`.controller` is the operator slot; `.operator` is the parameter index.**
Slots `>= soundCount` go to the global handler.

```c
mysynthInit(brightonWindow *win)
{
    guiSynth *synth = findSynth(global.synths, win);

    synth->mem.param = brightonmalloc(DEVICE_COUNT * sizeof(float));
    synth->mem.count = DEVICE_COUNT;
    synth->mem.active = ACTIVE_DEVS;
    synth->dispatch = brightonmalloc(DEVICE_COUNT * sizeof(dispatcher));

    if ((synth->sid = initConnection(&global, synth)) < 0)  /* HELLO */
        return -1;

    for (i = 0; i < DEVICE_COUNT; i++)
        synth->dispatch[i].routine = mysynthMidiSendMsg;    /* default sender */

    /* control 0 "Tune"  -> global tune (slot 10) */
    synth->dispatch[0].controller = 10; synth->dispatch[0].operator = 0;
    /* control 1 "Waveform" -> osc slot 0, param 0 (waveform) */
    synth->dispatch[1].controller = 0;  synth->dispatch[1].operator = 0;
    /* control 2 "Filter Freq" -> filter slot 2, param 0 */
    synth->dispatch[2].controller = 2;  synth->dispatch[2].operator = 0;
    /* control 3 "Filter Res"  -> filter slot 2, param 1 */
    synth->dispatch[3].controller = 2;  synth->dispatch[3].operator = 1;
    /* control 4 "Attack"  -> env slot 1, param 0 */
    synth->dispatch[4].controller = 1;  synth->dispatch[4].operator = 0;
    /* control 5 "Release" -> env slot 1, param 3 */
    synth->dispatch[5].controller = 1;  synth->dispatch[5].operator = 3;

    return 0;
}
```

`mysynthMidiSendMsg` is the same one‑liner the Minimoog uses:

```c
static int
mysynthMidiSendMsg(void *synth, int fd, int chan, int c, int o, int v)
{
    bristolMidiSendMsg(fd, chan, c, o, v);
    return 0;
}
```

`mysynthCallback` is a copy of `miniCallback` — look up `dispatch[index]`, scale
the value, call its routine.

### 3d. Register the panel

In `brighton/brighton.c`:

```c
extern brightonApp mysynthApp;                       /* with the other externs */

synthesisers[BRISTOL_MYSYNTH] = &mysynthApp;         /* GUI registry */

if (strcmp(argv[argCount], "-mysynth") == 0)         /* CLI flag */
    global.synths->synthtype = BRISTOL_MYSYNTH;
```

---

## Step 4 — Add a preset bank

The GUI loads memory slot 0 at startup. Bootstrap it from an existing bank with a
matching control count, then refine later by saving from the running synth:

```sh
mkdir -p memory/mysynth
cp memory/mini/mini0.mem memory/mysynth/mysynth0.mem
```

(See [memory & bitmaps](../architecture/memory-and-bitmaps.md).)

---

## Step 5 — Build

Add the new files to the `*_SOURCES` lists and rebuild:

```diff
# bristol/Makefile.am
- bristol_SOURCES = ... bristolmm.c ...
+ bristol_SOURCES = ... bristolmm.c bristolmysynth.c ...

# brighton/Makefile.am
- brighton_SOURCES = ... brightonMini.c ...
+ brighton_SOURCES = ... brightonMini.c brightonMySynth.c ...
```

```sh
autoreconf -i
./configure CFLAGS="-g -O2 -fcommon \
  -Wno-error=implicit-int -Wno-error=implicit-function-declaration \
  -Wno-error=int-conversion -Wno-error=incompatible-pointer-types \
  -Wno-error=int-to-pointer-cast"
make -j$(nproc)
```

(The `CFLAGS` are the modern‑toolchain ones from [Building](../build/building.md).)

---

## Step 6 — Run it

```sh
env PATH="$PWD/brighton:$PWD/bristol:$PATH" BRISTOL_DIR="$PWD" BRISTOL="$PWD" \
    ./bin/startBristol -mysynth
```

Turn the filter and envelope knobs, play the on‑screen keyboard, and you should
hear your synth. If it's silent, check [Running → audio output](../build/running.md#choosing-the-audio-output).

---

## Checklist

- [ ] `BRISTOL_MYSYNTH` constant in `include/bristol/bristol.h`
- [ ] `bristol/bristolmysynth.c` — `init` + `operate` + `destroy`
- [ ] Registered in `bristol/palette.h` (`bristolAlgos[]` at the right index)
- [ ] `brighton/brightonMySynth.c` — `mysynthApp` + `locations` + `mysynthInit` dispatch
- [ ] Registered in `brighton/brighton.c` (`synthesisers[]` + arg parse)
- [ ] `memory/mysynth/mysynth0.mem`
- [ ] Both files added to the two `Makefile.am` `*_SOURCES` lists
- [ ] `autoreconf -i && ./configure … && make`

## Troubleshooting

| Symptom | Likely cause |
| --- | --- |
| `cannot init` / blank panel | `synthesisers[BRISTOL_MYSYNTH]` not set, or arg flag not parsed |
| Engine exits on connect | `bristolAlgos[]` row missing/misaligned for your index |
| Knob does nothing | wrong `dispatch[i].controller`/`.operator`, or slot ≥ `soundCount` unintentionally |
| No sound | `operate()` not writing `startbuf`, or audio routed to wrong device |
| Startup error about memory | missing `memory/mysynth/mysynth0.mem` |
| Link error for `bristolMySynthInit` | file not added to `Makefile.am`, or `autoreconf` not run |
