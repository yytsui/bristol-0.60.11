# The control protocol

The GUI and engine are separate processes joined by a TCP control socket. Over
it travels Bristol's own MIDI‑like message format. Understanding this format is
the key to understanding how a knob on screen changes a number deep in the
engine.

## The transport

The GUI opens the connection in `initConnection()` and keeps the file descriptor
in `global.controlfd`; the engine assigns the connection a **SID** (synth id),
returned to the GUI and stored in `synth->sid`. Every parameter message carries
the SID so the engine knows which active emulation it targets.

The send primitive is `bristolMidiSendMsg`, declared in
`include/bristol/bristolmidi.h:167` and defined in
`libbristolmidi/interface.c:833`:

```c
int bristolMidiSendMsg(int handle, int channel, int operator,
                       int controller, int value);
```

| Argument | Meaning |
| --- | --- |
| `handle` | the control fd (`global.controlfd`) |
| `channel` | the SID — which active synth |
| `operator` | **which operator slot** in the voice (or a global id ≥ `soundCount`) |
| `controller` | **which parameter** of that operator |
| `value` | the value, as an integer in `0 .. CONTROLLER_RANGE-1` |

## ⚠️ The naming gotcha

The field names are counter‑intuitive, and this trips up everyone reading the
code for the first time. Hold these two facts together:

* **On the wire / engine side**, the field called **`operator` is the operator
  slot**, and the field called **`controller` is the parameter index** within
  that operator. This is explicit in `bristol/midihandlers.c:545`:

  ```c
  if (msg->params.bristol.operator < baudio->soundCount) {
      palette[ sound[op]->index ]->param(
          ...,
          msg->params.bristol.controller,  // <-- the parameter index
          adjusted);                       // <-- the value
  }
  ```

* **On the GUI dispatch struct**, the members are *named the other way*:
  `dispatch[i].controller` holds the **operator slot** and `dispatch[i].operator`
  holds the **parameter index**. They are then passed positionally into
  `bristolMidiSendMsg(fd, sid, controller, operator, value)` — so
  `dispatch.controller` lands in the wire `operator` field and
  `dispatch.operator` lands in the wire `controller` field. It lines up; only the
  names are crossed.

!!! tip "Just remember the roles, not the names"
    There are two numbers besides the value: **one picks the operator slot, one
    picks the parameter of that operator.** When reading code, identify which is
    which by what it's compared against (`< soundCount` ⇒ it's the slot).

## Routing on the engine side

```mermaid
flowchart TD
    msg["message (slot, param, value) for SID"] --> chk{"slot < soundCount?"}
    chk -- yes --> op["sound[slot]->param(param, value)<br/>updates one operator"]
    chk -- no  --> glob["baudio->param(slot, param, value)<br/>synth-global handler"]
    glob --> mix["adjusts mixflags / tuning / glide / mod routing"]
```

* **Operator parameters** (`slot < soundCount`) go straight to that operator's
  `param()` routine, which stores the shaped value in its parameter array.
* **Global parameters** (`slot >= soundCount`) go to the synth's
  `baudio->param`. For the Minimoog this is `bristolGlobalController`
  (`bristol/bristolmm.c:36`), which interprets specific slot numbers:

  | Slot | Effect (`bristolGlobalController`) |
  | --- | --- |
  | 8 | external input gain (`baudio->extgain`) |
  | 9 | glide time (`baudio->glide`) |
  | 10 | master tune / pitch bend (`baudio->gtune`, `midi_pitch`) |
  | 11 | modulation mix |
  | 12 | a `switch (operator)` that sets `mixflags` bits — osc on/off, sync, tracking, multitrig, etc. |

  This is how panel **switches** (as opposed to continuous knobs) change the
  signal path: they set a `mixflags` bit that the `operate()` routine reads.

## Values and ranges

The GUI works in normalised floats; `miniCallback` scales `0.0–1.0` to
`value * (CONTROLLER_RANGE - 1)` before sending. The engine's operator `param()`
routines then reshape as needed — e.g. the DCO maps the incoming integer onto an
octave multiplier or a wavetable selection (`bristol/dco.c:122`). So a single
knob value can mean very different things depending on the parameter it targets;
the meaning lives in the operator's `param()` code, not in the protocol.

## Two input streams, one engine

Remember that parameter messages are only **half** of what the engine consumes.
The other half is **MIDI note data** — from the GUI's on‑screen keyboard or a
real MIDI device — which triggers voices (`bristolVoice`) rather than changing
parameters. Both arrive through the MIDI layer (`libbristolmidi`,
`bristol/midithread.c`); parameter messages are dispatched as above, while note
on/off allocate and release voices that the algorithm's `operate()` renders.
