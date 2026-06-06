# Building bristol 0.60.11 on a modern Linux toolchain

This documents how this 2013-era release of **bristol** (the synthesiser
emulator) was built and run on a current system, and exactly what had to change.

## Short answer: did the source have to change?

**Almost no.** Exactly **one line of source code** was changed (a removed system
header), plus **one file deleted at link time was avoided via a compiler flag**.
Everything else was handled at *configure time* with `CFLAGS` — no source edits.

| Problem | Fix | Source change? |
| --- | --- | --- |
| gcc 14 turns legacy-C warnings into hard errors | `CFLAGS=-Wno-error=...` | No (configure flag) |
| gcc 10+ `-fno-common` default → "multiple definition" at link | `CFLAGS=-fcommon` | No (configure flag) |
| `<alsa/iatomic.h>` removed from modern alsa-lib | drop the include (dead code) | **Yes — 1 line** |

The single source change is in
[`libbristolaudio/audioEngineJack.c`](libbristolaudio/audioEngineJack.c) and is
committed separately so it can be reviewed as a diff (`git log`).

## Environment

- OS: Debian-based Linux, kernel `7.0.6-2-pve` (Proxmox)
- Compiler: `gcc (Debian 14.2.0-19) 14.2.0`
- Audio stack: PipeWire (with ALSA `pulse`/`default` routes), ALSA, JACK, OSS
  and PulseAudio dev headers all present
- Build system: GNU Autotools (the tarball ships a generated `configure`)

## Build steps

### 1. Configure

The stock `./configure` succeeds and enables everything (OSS, ALSA, JACK, JACK
MIDI/Session, PulseAudio, GUI). But the default `-O2 -g` build then fails to
compile and link under a modern gcc, for two reasons:

1. **Legacy C promoted to errors.** gcc 14 makes these *errors* by default, but
   the bristol sources use K&R-style function definitions and old idioms:
   `-Wimplicit-int`, `-Wimplicit-function-declaration`, `-Wint-conversion`,
   `-Wincompatible-pointer-types`, `-Wint-to-pointer-cast`.
2. **`-fno-common` by default** (gcc 10+). Globals such as
   `brightonEvent event;` are *tentatively* defined in more than one `.c` file,
   which now collides at link time ("multiple definition of `event`").

Both are resolved without touching source by configuring with relaxed `CFLAGS`:

```sh
./configure CFLAGS="-g -O2 -fcommon \
  -Wno-error=implicit-int \
  -Wno-error=implicit-function-declaration \
  -Wno-error=int-conversion \
  -Wno-error=incompatible-pointer-types \
  -Wno-error=int-to-pointer-cast"
```

> Note: changing `CFLAGS` via a re-run of `./configure` does **not** force a
> recompile of already-built objects (make compares object files against
> sources/headers, not against the Makefile). After changing flags, run
> `make clean` first.

### 2. The one required source change

`libbristolaudio/audioEngineJack.c` unconditionally did:

```c
#include <alsa/iatomic.h>
```

That header was removed from modern alsa-lib, so compilation of the JACK engine
fails with `fatal error: alsa/iatomic.h: No such file or directory`. The atomic
code it provided is **dead** — it is guarded by `#ifdef DONT_USE_THIS`, which is
never defined; the live code path uses a plain `int` instead. The include was
therefore removed (see the "Fix build on gcc 14 / modern alsa-lib" commit).

### 3. Compile

```sh
make clean
make -j$(nproc)
```

Builds cleanly to exit 0. Remaining output is only non-fatal warnings
(`-Wsequence-point`, unused-variable, etc.).

### 4. Result

Libtool produces wrapper scripts plus the real ELF binaries under `.libs/`:

- `bristol/.libs/bristol` — the audio engine
- `brighton/.libs/brighton` — the GUI

Verify:

```sh
./bristol/bristol -V      # -> Version 0.60.11   (libtool wrapper, sets lib path)
```

## Running without installing

The `startBristol` launcher calls `brighton`/`bristol` by bare name and expects
them on `PATH` (i.e. installed), plus `BRISTOL_DIR` pointing at the synth data.
You can run straight from the build tree by pointing it at the libtool wrappers
and the in-tree `memory/` + `bitmaps/` data:

```sh
env PATH="$PWD/brighton:$PWD/bristol:$PATH" BRISTOL_DIR="$PWD" BRISTOL="$PWD" \
    ./bin/startBristol -mini
```

Swap `-mini` for any emulator: `-b3`, `-juno`, `-prophet`, `-2600`, `-dx`, …

### Choosing the audio output

The engine defaults to `plughw:0,0` (the first ALSA card). Override with
`-audiodev`:

```sh
... ./bin/startBristol -mini -audiodev pulse      # route via PipeWire/default sink (recommended)
... ./bin/startBristol -mini -audiodev plughw:2,0 # a specific ALSA card (see `aplay -l`)
```

Prefer `pulse`/`default` on a PipeWire system: opening a raw `plughw:` device
that PipeWire already holds can fail as "device busy".

## Installing (optional)

```sh
sudo make install && sudo ldconfig
startBristol -mini
```

Installs binaries to `/usr/local/bin`, libraries to `/usr/local/lib`, and data
to `/usr/local/share/bristol`, after which `startBristol` works with no env vars.
