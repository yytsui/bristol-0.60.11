# Running

`startBristol` launches the engine and GUI together and connects them. It calls
`brighton`/`bristol` by bare name, so they must be on `PATH` (i.e. installed), and
it needs `BRISTOL_DIR` pointing at the data (`memory/`, `bitmaps/`).

## Installed

```sh
startBristol -mini
```

Pick any emulation by flag: `-mini`, `-hammond`, `-juno`, `-prophet`, `-2600`,
`-dx`, `-obxa`, `-cs80`, … (see `startBristol -h`).

## From the build tree (no install)

Point the launcher at the libtool wrappers and the in‑tree data:

```sh
env PATH="$PWD/brighton:$PWD/bristol:$PATH" BRISTOL_DIR="$PWD" BRISTOL="$PWD" \
    ./bin/startBristol -mini
```

This works because `brighton/brighton` and `bristol/bristol` are runnable libtool
wrappers (they set the uninstalled library path and exec the real binary in
`.libs/`), and the source tree already contains `memory/` and `bitmaps/`.

!!! danger "Don't run the raw `.libs/` binary directly"
    `./bristol/.libs/bristol` will fail with
    `libbristolmidi.so.0: cannot open shared object file` because the uninstalled
    library isn't on the loader path. Use the wrapper (`./bristol/bristol`) or
    `startBristol`.

## Choosing the audio output

The engine defaults to `plughw:0,0` (the first ALSA card), which may not be where
you listen. Override with `-audiodev`:

```sh
... ./bin/startBristol -mini -audiodev pulse        # route via PipeWire/PulseAudio default sink
... ./bin/startBristol -mini -audiodev plughw:2,0   # a specific ALSA card (see: aplay -l)
```

On a PipeWire/PulseAudio system prefer `pulse`/`default`: opening a raw `plughw:`
device that the sound server already holds can fail as "device busy", and `pulse`
lets you move the output in your desktop mixer.

You can also use other backends: `-jack` (connect into a JACK graph), `-alsa`
(default), `-oss`.

## Useful flags

| Flag | Effect |
| --- | --- |
| `-mini`, `-juno`, … | choose the emulation |
| `-audiodev <dev>` | pick the ALSA/pulse device |
| `-jack` / `-alsa` / `-oss` | pick the audio backend |
| `-voices <n>` | polyphony |
| `-channel <n>` | MIDI channel |
| `-v` / `-h` | verbose / help |

Run `startBristol -h` for the full list and `startBristol -readme -mini` for
emulator‑specific notes.
