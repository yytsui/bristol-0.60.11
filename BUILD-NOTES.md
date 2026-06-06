# Building bristol 0.60.11 on a modern toolchain (gcc 14)

This 2013-era release predates several changes in modern compilers and
alsa-lib. The notes below capture what is required to build it today.

## 1. configure with relaxed legacy-C diagnostics

gcc 14 promotes a number of legacy-C constructs from warnings to hard errors
(`-Wimplicit-int`, `-Wimplicit-function-declaration`, `-Wint-conversion`,
`-Wincompatible-pointer-types`, `-Wint-to-pointer-cast`). The bristol sources
use K&R-style function definitions, so demote those back to warnings:

```sh
./configure CFLAGS="-g -O2 \
  -Wno-error=implicit-int \
  -Wno-error=implicit-function-declaration \
  -Wno-error=int-conversion \
  -Wno-error=incompatible-pointer-types \
  -Wno-error=int-to-pointer-cast"
```

## 2. alsa/iatomic.h removed from alsa-lib

`libbristolaudio/audioEngineJack.c` unconditionally included
`<alsa/iatomic.h>`, which no longer ships with alsa-lib. The atomic code it
provided is dead (guarded by the never-defined `DONT_USE_THIS`), so the include
was dropped. See the commit that touches that file.

## 3. Build

```sh
make -j$(nproc)
```
