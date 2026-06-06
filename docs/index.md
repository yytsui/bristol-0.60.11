# Bristol Developer Guide

**Bristol** is a software synthesiser package that emulates a large collection of
classic hardware synthesisers and electric pianos (Minimoog, Hammond B3, Prophet,
Juno, ARP 2600, OB‑Xa, CS‑80, and ~40 more). It is two cooperating programs:

| Program | Role | Source dir |
| --- | --- | --- |
| **`bristol`** | the **audio engine** — does the actual sound synthesis | [`bristol/`](https://github.com/) |
| **`brighton`** | the **graphical interface** — draws the control panel and sends control changes to the engine | [`brighton/`](https://github.com/) |

They run as **separate processes** and talk over a TCP control socket using
Bristol's own MIDI‑like message protocol. The `startBristol` shell script
launches both and wires them together.

```mermaid
flowchart LR
    user([You]) -->|mouse / MIDI keyboard| brighton
    subgraph GUI process
      brighton[brighton<br/>GUI]
    end
    subgraph Engine process
      bristol[bristol<br/>audio engine]
    end
    brighton -->|control messages<br/>TCP socket| bristol
    bristol -->|audio| out[(ALSA / JACK / PulseAudio)]
    midi[(MIDI keyboard)] -->|notes| bristol
```

## Who this guide is for

Software engineers who want to **understand how Bristol is put together** and,
in particular, **add a new synthesiser emulation** of their own. It assumes you
can read C and have built the project (see [Building](build/building.md)).

## The mental model in one paragraph

A synthesiser in Bristol exists in **two halves that mirror each other**:

* On the **GUI side**, an emulation is a `brightonApp` struct (in
  `brighton/brightonXxx.c`) that describes the panel — its background image, its
  knobs/switches (`brightonLocations`), and a *dispatch table* that says, for
  each on‑screen control, *which engine parameter it drives*.
* On the **engine side**, the same emulation is an **algorithm** (in
  `bristol/bristolXxx.c`) that assembles a *voice* out of reusable DSP
  **operators** (oscillators, filters, envelopes, …) taken from a shared
  **palette**, and an `operate()` function that runs those operators every audio
  block to produce sound.

The two halves are joined by a small integer protocol: the GUI sends
`(operator, parameter, value)` triples; the engine applies them to the matching
operator in the matching voice. Everything else — adding a synth, editing a
panel, changing the signal path — is a variation on this theme.

## Where to go next

<div class="grid cards" markdown>

- :material-sitemap: **[Architecture overview](architecture/overview.md)** —
  the big picture and the data flow.
- :material-engine: **[The engine](architecture/engine.md)** — voices,
  operators, the palette, the audio loop.
- :material-monitor-dashboard: **[The GUI](architecture/gui.md)** — panels,
  controls, the dispatch table.
- :material-hammer-wrench: **[Add a synthesizer](guides/add-a-synthesizer.md)** —
  the step‑by‑step tutorial.

</div>

!!! note "Code references"
    File and line references in this guide (e.g. `bristol/bristolmm.c:527`)
    point at the Minimoog emulation, which is used throughout as the worked
    example because it is the simplest complete synth in the tree.
