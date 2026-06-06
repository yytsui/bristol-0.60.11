# Memory & bitmaps

Two data directories sit beside the code and are needed at runtime: presets live
in `memory/`, and the panel artwork lives in `bitmaps/`. Both are referenced by
name from the emulation code, so a new synth must add entries to both.

## Preset banks (`memory/`)

Each emulation has its own subdirectory of preset files, one per memory slot,
named `<synth><N>.mem`:

```
memory/
  mini/        mini0.mem  mini1.mem  ...  (the Minimoog banks)
  hammond/
  juno/
  arp2600/
  ...
```

A `.mem` file is a flat list of the synth's parameter values — effectively a
snapshot of every entry in the GUI `locations[]` array. When you load a preset,
Brighton reads the file and replays each value through the dispatch table to the
engine; when you save, it writes the current control values back.

The GUI loads a bank by name. In the Minimoog, preset navigation and the initial
load both call `loadMemory(synth, "mini", 0, slot, …)` — the string `"mini"`
selects the `memory/mini/` directory (`brighton/brightonMini.c:432` and around
`miniInit`). The launcher also copies the default banks into your private
`$BRISTOL_CACHE` (`~/.bristol/memory/<synth>/`) on first run, so user edits don't
touch the system copies.

!!! warning "A new synth needs at least slot 0"
    The GUI loads memory `0` at startup. If `memory/<yoursynth>/<yoursynth>0.mem`
    is missing, startup will complain and the panel comes up blank/zeroed. The
    easiest bootstrap is to copy an existing bank of the **same control count**
    and rename it, then save real presets from the running GUI.

There are also related per‑synth control‑map files used by the launcher
(`<name>.mcm`, referenced in `bristol/audiothread.c:763`) that map external MIDI
controllers onto parameters; these are optional.

## Panel artwork (`bitmaps/`)

Brighton renders everything from **XPM** bitmaps under `bitmaps/`, organised by
purpose:

| Subdir | Contents |
| --- | --- |
| `bitmaps/textures/` | background surfaces — `wood*.xpm`, `metal*.xpm` |
| `bitmaps/blueprints/` | per‑synth panel overlays (labels, screen print) e.g. `mini.xpm` |
| `bitmaps/knobs/` | rotary knob frames e.g. `knob4.xpm` |
| `bitmaps/buttons/`, `bitmaps/newkeys/` | switches, keyboards |

The paths are exactly the strings you see in the `brightonApp` and
`brightonLocations` definitions:

```c
"bitmaps/textures/wood6.xpm"     // miniApp background
"bitmaps/blueprints/mini.xpm"    // the "Mini" panel overlay
"bitmaps/knobs/knob4.xpm"        // each knob
```

Paths are resolved relative to the Bristol data directory (`$BRISTOL_DIR`,
default `/usr/local/share/bristol`, or the source tree when running uninstalled).

### Knob/control images

A control's `image` field (in `brightonLocations`) names the bitmap drawn for
that widget. Rotary controls use a knob frame; passing `0` lets Brighton pick a
default for the device type. To reuse the look of an existing synth, point your
new controls at the same `bitmaps/knobs/*.xpm` files — you do **not** need to
draw new art to get a working synth.

### Making a new blueprint (optional)

The blueprint is just the static panel graphic (the printed labels and
sections). For a first version you can:

* reuse an existing texture and skip the blueprint (`image = 0`, as the Minimoog
  does), or
* copy an existing `bitmaps/blueprints/*.xpm`, edit it in any XPM‑capable editor
  (e.g. GIMP exporting C‑XPM), and reference the new file.

## What a new synth touches in these dirs

When you add an emulation you will, at minimum:

1. add `memory/<yoursynth>/<yoursynth>0.mem` (copy + rename an existing bank);
2. reference existing bitmaps from your `brightonApp` (no new art required to
   start);
3. optionally add a `bitmaps/blueprints/<yoursynth>.xpm` for a custom look.

The full checklist is in the [Add a synthesizer guide](../guides/add-a-synthesizer.md).
