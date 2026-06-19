#!/bin/bash
# Build the bristol engine static lib + glue + desktop test harness for the HOST.
# Usage: build_host_test.sh [debug]   (debug => -O0 -g -fno-omit-frame-pointer)
set -e
cd "$(dirname "$0")/.."          # repo root
ROOT=$(pwd)
ENG=juceport/engine
OBJ=$ENG/obj-host
mkdir -p "$OBJ"

CC=${CC:-cc}
DEFS="-DHAVE_CONFIG_H -DBRISTOL_VOICECOUNT=32 -DBRISTOL_RAMP_RATE=10 \
-DBRISTOL_LIN_ATTACK -D_BRISTOL_DRAIN -DBRISTOL_HAS_ALSA=0"
INC="-I include -I include/bristol -I include/slab -I bristol -I . -I $ENG"

if [ "$1" = "debug" ]; then
  OPT="-O0 -g -fno-omit-frame-pointer"
else
  OPT="-O2 -ffast-math -msse -mfpmath=sse"
fi
FLAGS="-fcommon -std=gnu11 $OPT -w"

# Engine source set: all DSP/synths (bristol/ minus daemon bristol.c) + libbristol
# utils + a few socket-free functional files from libbristolmidi/libbristolic.
SRCS=$(ls bristol/*.c | grep -v '/bristol\.c$')
SRCS="$SRCS $(ls libbristol/*.c)"
SRCS="$SRCS libbristolmidi/midiFileMgt.c libbristolmidi/midiRoutines.c \
libbristolmidi/scalaParse.c libbristolic/sid.c"

echo "compiling engine ($(echo $SRCS | wc -w) files)..."
for src in $SRCS; do
  b=$(basename "$src" .c)
  $CC -c $FLAGS $DEFS $INC "$src" -o "$OBJ/$b.o"
done
ar rcs "$ENG/libbristolengine-host.a" "$OBJ"/*.o
echo "  -> $ENG/libbristolengine-host.a"

echo "compiling glue + stubs + test..."
$CC -c $FLAGS $DEFS $INC "$ENG/bristol_glue.c"  -o "$OBJ/bristol_glue.o"
$CC -c $FLAGS $DEFS $INC "$ENG/bristol_stubs.c" -o "$OBJ/bristol_stubs.o"
$CC -c $FLAGS $DEFS $INC juceport/test/test_engine.c -o "$OBJ/test_engine.o"

$CC -rdynamic "$OBJ/test_engine.o" "$OBJ/bristol_glue.o" "$OBJ/bristol_stubs.o" \
   "$ENG/libbristolengine-host.a" -lm -lpthread -o /tmp/test_engine
echo "  -> /tmp/test_engine"
