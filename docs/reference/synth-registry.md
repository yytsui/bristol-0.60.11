# Synth registry reference

A synth is identified everywhere by its **synthtype** constant. Three tables, in
two files, are keyed by it. Adding a synth means adding a row to each.

## 1. The synthtype constants

Defined in `include/bristol/bristol.h` (`BRISTOL_SYNTHCOUNT == 64` is the table
size):

```c
#define BRISTOL_MINI        0x0000
#define BRISTOL_HAMMOND     0x0001
#define BRISTOL_PROPHET     0x0002
#define BRISTOL_DX          0x0003
#define BRISTOL_JUNO        0x0004
#define BRISTOL_EXPLORER    0x0005
#define BRISTOL_HAMMONDB3   0x0006
...
#define BRISTOL_BME700      0x002a
#define BRISTOL_BASSMAKER   0x002b
#define BRISTOL_SID_M1      0x002c
#define BRISTOL_SID_M2      0x002d
```

Pick the **next free value** for a new synth (there is headroom up to
`BRISTOL_SYNTHCOUNT`).

## 2. GUI registry — `brighton/brighton.c`

Two edits, both keyed by the synthtype:

```c
extern brightonApp miniApp;                  // declare the app

synthesisers[BRISTOL_MINI] = &miniApp;       // map synthtype -> brightonApp

if (strcmp(argv[argCount], "-mini") == 0)    // map CLI flag -> synthtype
    global.synths->synthtype = BRISTOL_MINI;
```

`synthesisers[]` is what the GUI uses to find the panel definition; the arg
parser is how the user selects it.

## 3. Engine registry — `bristol/palette.h`

The `bristolAlgos[]` array maps synthtype → `{ init function, name }`. The order
of rows **is** the synthtype index, so the row position must line up with the
`BRISTOL_*` constant.

```c
extern int bristolMMInit();      // declare the algorithm

struct bristolAlgos {
    int (*initialise)(audioMain *, Baudio *);
    char *name;
} bristolAlgos[BRISTOL_SYNTHCOUNT] = {
    {bristolMMInit,        "mini"},      // index 0  = BRISTOL_MINI
    {bristolHammondInit,   "hammond"},   // index 1
    {bristolProphetInit,   "prophet"},   // index 2
    {bristolDXInit,        "dx"},        // index 3
    {bristolJunoInit,      "juno"},      // index 4
    ...
};
```

The `name` is used by the launcher to find control‑map files
(`<name>.mcm`) and related per‑synth resources (`bristol/audiothread.c:763`).

## How the three connect at runtime

```mermaid
flowchart LR
    cli["-mini on command line"] --> st["synthtype = BRISTOL_MINI (0)"]
    st --> gui["synthesisers[0] = &miniApp<br/>(GUI draws panel)"]
    st --> hello["HELLO carries index 0 to engine"]
    hello --> eng["bristolAlgos[0].initialise = bristolMMInit<br/>(engine builds voice)"]
```

The synthtype is the single source of truth: same integer selects the panel in
`synthesisers[]` and the algorithm in `bristolAlgos[]`.

## Current registrations (abridged)

| synthtype | Constant | CLI flag | `brightonApp` | Engine init |
| --- | --- | --- | --- | --- |
| 0x00 | `BRISTOL_MINI` | `-mini` | `miniApp` | `bristolMMInit` |
| 0x01 | `BRISTOL_HAMMOND` | `-hammond` | `hammondB3App` | `bristolHammondInit` |
| 0x02 | `BRISTOL_PROPHET` | `-prophet` | `prophetApp` | `bristolProphetInit` |
| 0x03 | `BRISTOL_DX` | `-dx` | `dxApp` | `bristolDXInit` |
| 0x04 | `BRISTOL_JUNO` | `-juno` | `junoApp` | `bristolJunoInit` |
| 0x05 | `BRISTOL_EXPLORER` | `-explorer` | `explorerApp` | `bristolExpInit` |
| 0x14 | `BRISTOL_AXXE` | `-axxe` | `axxeApp` | `bristolAxxeInit` |
| 0x17 | `BRISTOL_2600` | `-2600` | `arp2600App` | `bristolArp2600Init` |
| 0x22 | `BRISTOL_CS80` | `-cs80` | `cs80App` | `bristolCs80Init` |
| … | | | | |

See `brighton/brighton.c` (`synthesisers[...]`) and `bristol/palette.h`
(`bristolAlgos[]`) for the complete, authoritative lists.
