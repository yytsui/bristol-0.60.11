# The GUI (`brighton`)

Brighton draws a synth's front panel from bitmaps and turns user interaction into
control messages for the engine. Each emulation is a single `brightonApp` struct
plus a handful of callbacks, all living in `brighton/brightonXxx.c`.

## The `brightonApp` struct

Defined in `include/brighton/brighton.h`:

```c
typedef struct BrightonApp {
    char *name;
    char *image;          // optional background blueprint
    char *surface;         // background texture (e.g. wood/metal)
    unsigned int flags;
    brightonRoutine init;       // build the dispatch table, connect to engine
    brightonRoutine configure;
    brightonCallback callback;  // top-level event callback
    brightonRoutine destroy;
    brightonEmulation emulate;  // default voices/detune/gain/glide/...
    int width, height, x, y;
    int nresources;             // number of panels
    brightonResource resources[RESOURCE_COUNT]; // the panels
} brightonApp;
```

The Minimoog's instance is `brighton/brightonMini.c` (search for
`brightonApp miniApp`):

```c
brightonApp miniApp = {
    "mini",
    0,                              // no blueprint image
    "bitmaps/textures/wood6.xpm",   // background
    0,
    miniInit,                       // (1) init callback
    miniConfigure,
    midiCallback,
    destroySynth,
    {1, 100, 2, 2, 5, 520, 0, 0},   // (2) emulation defaults
    700, 400, 0, 0,                 // (3) default window size
    9,                              // (4) nine panels (resources)
    {
        { "Mini", "bitmaps/blueprints/mini.xpm", "bitmaps/textures/metal6.xpm",
          BRIGHTON_STRETCH, 0, miniConfigure, miniCallback,
          15, 25, 970, 570,         // panel position (per-mille of window)
          DEVICE_COUNT, locations }, // (5) the controls on this panel
        { "Keyboard", 0, "bitmaps/newkeys/ekbg.xpm",
          0x020|BRIGHTON_STRETCH|BRIGHTON_KEY_PANEL, 0, 0, keyCallback,
          150, 700, 845, 280, KEY_COUNT_3OCTAVE, keys3octave },
        { "Mods", "bitmaps/blueprints/mods.xpm", ... modCallback, ... },
        /* ...decorative side panels... */
    }
};
```

1. `miniInit` runs once at startup; it builds the dispatch table and opens the
   engine connection (below).
2. The `brightonEmulation` defaults (voices, detune, gain, glide, …) seed the
   synth before the command line or memory overrides them.
3. The panel is laid out in a virtual **1000×1000** coordinate space and scaled
   to the actual window, so positions are resolution‑independent.
4. A `brightonApp` is a stack of **panels** (`resources`). Some are interactive
   (the control surface, the keyboard, the mod wheels); others are purely
   decorative wood/metal borders.
5. Each interactive panel points at an array of `brightonLocations` — its
   controls.

## Controls: the `brightonLocations` array

A panel's controls are described declaratively. The struct (documented inline in
`brighton/brightonMini.c`):

```c
typedef struct BrightonLocations {
    int   device;          // 0=rotary knob, 1=scale/slider, 2=button, ...
    float relx, rely;      // position in the panel's 1000x1000 space
    float relw, relh;      // size
    int   from, to;        // value range
    brightonCallback callback; // per-control callback (usually 0 = use panel's)
    char *image;           // bitmap; 0 = device default
    int   flags;           // BRIGHTON_NOTCH (centre-detent), etc.
} brightonLocations;
```

The Minimoog defines 61 of them. A few:

```c
static brightonLocations locations[DEVICE_COUNT] = {
/* index 0 */ {"Tune",  0, 47, R2, S1, S1, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, BRIGHTON_NOTCH},
/* index 1 */ {"Glide", 0, 18, R4, S1, S1, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
/* index 3 */ {"Osc1 Transpose", 0, C1, R1, S1, S1, 0, 5, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
/* index 8 */ {"Osc1 Waveform",  0, C3, R1, S1, S1, 0, 5, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
/* index 16 */{"Filter Freq",    0, C7, R1, S1, S1, 0, 1, 0, "bitmaps/knobs/knob4.xpm", 0, 0},
    ...
};
```

The macros (`R1`, `C1`, `S1`, …) at the top of the file are just named
coordinates so the layout reads like the real hardware. **The array index is the
control's identity** — it is the number used to look things up in the dispatch
table.

## The dispatch table: connecting controls to engine parameters

`miniInit` (`brighton/brightonMini.c:569`) allocates a `dispatch[]` table the
same length as `locations[]`, and fills in, for each control index, **which
engine parameter it drives**:

```c
miniInit(brightonWindow *win)
{
    guiSynth *synth = findSynth(global.synths, win);

    synth->dispatch = brightonmalloc(DEVICE_COUNT * sizeof(dispatcher));
    dispatcher *dispatch = synth->dispatch;

    /* (1) open the control connection; engine builds the voice */
    if ((synth->sid = initConnection(&global, synth)) < 0)
        return -1;

    /* (2) default: every control sends a plain parameter message */
    for (i = 0; i < DEVICE_COUNT; i++)
        synth->dispatch[i].routine = miniMidiSendMsg;

    /* (3) map control index -> (operator slot, parameter) */
    dispatch[0].controller = 10; dispatch[0].operator = 0;  // Tune  -> global 10
    dispatch[1].controller = 9;  dispatch[1].operator = 0;  // Glide -> global 9
    dispatch[3].controller = 0;  dispatch[3].operator = 1;  // Osc1 Transpose -> osc slot 0, param 1
    dispatch[8].controller = 0;  dispatch[8].operator = 0;  // Osc1 Waveform  -> osc slot 0, param 0
    ...

    /* (4) some controls need custom handling -> override the routine */
    dispatch[20].controller = 3; dispatch[20].operator = 1;
    dispatch[20].routine = (synthRoutine) miniDualFilterDecay;

    /* (5) push a few fixed initial values to the engine */
    bristolMidiSendMsg(global.controlfd, synth->sid, 0, 2, 8192);   // tune osc-1
    bristolMidiSendMsg(global.controlfd, synth->sid, 4, 4, 4);      // pick filter type
    return 0;
}
```

1. `initConnection` sends the **HELLO** containing the synthtype index. The
   engine instantiates the algorithm and returns a **SID** (synth id) stored in
   `synth->sid`; every later message carries it.
2. The default routine `miniMidiSendMsg` simply forwards `(operator, parameter,
   value)` to the engine.
3. For each control, `.controller` is the **operator slot** and `.operator` is
   the **parameter index** within that operator. (Yes — the field names look
   swapped relative to the wire message; see the
   [protocol page](protocol.md) for why.)
4. Controls that aren't a simple 1:1 map (e.g. one knob that sets two engine
   params) override `.routine` with a custom function.
5. A handful of `bristolMidiSendMsg(...)` calls set non‑default starting state
   (filter type, oscillator tuning).

!!! note "`dispatch[i].controller` ≥ `soundCount` means *global*"
    The Minimoog has `soundCount == 8`. Controls whose `.controller` is 8 or more
    (Tune=10, Glide=9, mod routing=11/12) are handled by the engine's *global*
    parameter routine, not by an operator. This matches the engine‑side routing
    described in [the engine page](engine.md).

## The event callback

When the user moves a control, Brighton invokes the panel's callback —
`miniCallback` (`brighton/brightonMini.c:520`) — with the control index and its
new value. The callback just looks up the dispatch entry and fires its routine:

```c
static int
miniCallback(brightonWindow *win, int panel, int index, float value)
{
    guiSynth *synth = findSynth(global.synths, win);
    int sendvalue;

    if (synth->dispatch[index].controller >= DEVICE_COUNT)
        return 0;

    sendvalue = value * (CONTROLLER_RANGE - 1);   // 0.0–1.0 -> integer range

    synth->dispatch[index].routine(synth,
        global.controlfd, synth->sid,
        synth->dispatch[index].controller,   // operator slot
        synth->dispatch[index].operator,     // parameter index
        sendvalue);                          // value
    return 0;
}
```

So the flow on the GUI side is:

```mermaid
flowchart LR
    knob["user moves control #index"] --> cb["panel callback<br/>miniCallback(index, value)"]
    cb --> look["dispatch[index]"]
    look --> rt["routine<br/>(miniMidiSendMsg or custom)"]
    rt --> send["bristolMidiSendMsg(fd, sid, op, param, value)"]
    send -->|TCP| engine[(bristol engine)]
```

## Registering the emulation

Two more edits in `brighton/brighton.c` make the synth selectable:

```c
extern brightonApp miniApp;                       // near the top
...
synthesisers[BRISTOL_MINI] = &miniApp;            // the GUI registry (~line 320)
...
if (strcmp(argv[argCount], "-mini") == 0          // arg parsing (~line 1100)
    || strcmp(argv[argCount], "-minimoog") == 0)
    global.synths->synthtype = BRISTOL_MINI;
```

`synthesisers[]` maps the synthtype index to the `brightonApp`; the arg parser
maps the `-mini` flag to the synthtype. Both use the same `BRISTOL_*` constant
from `include/bristol/bristol.h`, which is also what the engine keys off.

Everything you need to do to add a new panel is collected in the
[Add a synthesizer guide](../guides/add-a-synthesizer.md).
