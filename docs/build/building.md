# Building

Bristol uses GNU Autotools. On a modern toolchain (gcc 14, current alsa‑lib) a
few legacy‑C adjustments are required; they are captured here.

!!! info "Already documented"
    This mirrors the repository's top‑level `BUILD.md`. If the two ever diverge,
    `BUILD.md` is authoritative for the exact flags used in this checkout.

## Prerequisites

- `gcc` and `make`
- Dev headers for the audio backends you want: ALSA, JACK, OSS, PulseAudio
- X11 dev headers (for the Brighton GUI)

## 1. Configure with relaxed legacy‑C diagnostics

gcc 14 promotes several legacy‑C constructs from warnings to **hard errors**
(`-Wimplicit-int`, `-Wimplicit-function-declaration`, `-Wint-conversion`,
`-Wincompatible-pointer-types`, `-Wint-to-pointer-cast`). The sources use
K&R‑style function definitions, and gcc 10+ also defaults to `-fno-common`,
which makes tentative globals (e.g. `brightonEvent event;` defined in two files)
collide at link time. Both are fixed at configure time, without editing source:

```sh
./configure CFLAGS="-g -O2 -fcommon \
  -Wno-error=implicit-int \
  -Wno-error=implicit-function-declaration \
  -Wno-error=int-conversion \
  -Wno-error=incompatible-pointer-types \
  -Wno-error=int-to-pointer-cast"
```

!!! warning "Re-configuring does not force a recompile"
    `make` compares object files against sources/headers, **not** against the
    Makefile. After changing `CFLAGS` you must `make clean` before the new flags
    take effect.

## 2. The one required source change

`libbristolaudio/audioEngineJack.c` unconditionally included
`<alsa/iatomic.h>`, which was removed from modern alsa‑lib. The atomic code it
backed is dead (guarded by the never‑defined `DONT_USE_THIS`), so the include is
simply dropped. This is the **only** source edit needed to build.

## 3. Compile

```sh
make clean
make -j$(nproc)
```

Builds cleanly to exit 0; remaining output is non‑fatal warnings.

## 4. Result

Libtool produces wrapper scripts plus the real ELF binaries under `.libs/`:

- `bristol/.libs/bristol` — the audio engine
- `brighton/.libs/brighton` — the GUI

```sh
./bristol/bristol -V    # -> Version 0.60.11   (wrapper sets the library path)
```

## Installing (optional)

```sh
sudo make install && sudo ldconfig
```

Installs binaries to `/usr/local/bin`, libraries to `/usr/local/lib`, and data
(`memory/`, `bitmaps/`) to `/usr/local/share/bristol`, after which
`startBristol` works with no extra environment.

## Rebuilding after adding a synth

Adding source files (`brighton/brightonXxx.c`, `bristol/bristolXxx.c`) means
editing the `*_SOURCES` lists in `brighton/Makefile.am` and `bristol/Makefile.am`
and regenerating the Makefiles:

```sh
autoreconf -i        # or: automake && autoconf
./configure CFLAGS="...as above..."
make -j$(nproc)
```

See the [Add a synthesizer guide](../guides/add-a-synthesizer.md) for the exact
files to add.
