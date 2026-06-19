# Porting Bristol to Android + LV2 with JUCE

Status of the effort to bring the Bristol synthesiser emulations to **Android**
(full app) and **LV2 plugins** (desktop), using **JUCE 8.0.13**.

## Why JUCE, and why one shared core

Bristol is ~181k lines of C: a portable DSP engine + a custom X11 GUI toolkit
(`brighton`/`libbvg`) + an engine↔GUI split that talks over TCP sockets, with
Linux-only audio backends (ALSA/JACK/OSS/Pulse). None of the platform layers
exist on Android, and the GUI toolkit can't be reused. JUCE replaces all three
(cross-platform audio I/O via Oboe, MIDI, and a new GUI) while we keep the
*engine* — the part worth keeping.

The architecture is one shared core feeding every target:

```
        libbristol engine (C, static lib)          <- the reusable DSP
                     |
        BristolProcessor : juce::AudioProcessor     <- wraps engine, exposes params
            /         |          \
      LV2/VST3     Standalone    Android (Standalone wrapper)
     (desktop)     (desktop)        (APK)
```

A single Projucer project emits all of these exporters. (JUCE's CMake API is
first-class for LV2/VST3 but **does not support Android** —
`docs/CMake API.md:6` in the JUCE tree — which is why we use Projucer: it
generates both the desktop plugin builds *and* the Android Gradle project.)

## Toolchain (installed)

| Component | Version | Location |
| --- | --- | --- |
| JUCE | 8.0.13 | `~/JUCE` |
| Android SDK | platform 36.1, build-tools 37 | `~/Android/Sdk` |
| Android NDK | r27c `27.2.12479018` | `~/Android/Sdk/ndk/` |
| CMake (Gradle/NDK) | 3.22.1 | `~/Android/Sdk/cmake/` |
| JDK | 17 | system |
| Projucer | built from JUCE source | `~/JUCE/extras/Projucer/Builds/LinuxMakefile/build/` |

Host build deps for Projucer (X11 ext libs, libcurl, libasound2, libgl) were
installed via apt; `JUCE_WEB_BROWSER=0` so no GTK/WebKit needed.

## What is proven

**The DSP engine cross-compiles to Android arm64 essentially untouched.**
Compiling every `bristol/*.c` + `libbristol/*.c` with the NDK clang:

- **87 of 88 files compile cleanly** to `aarch64` objects.
- The only failure is `bristol/bristol.c:792` (`__sched_priority`, a glibc-ism
  absent in Android's Bionic libc) — and that file is the standalone **daemon
  `main()`** (fork/signals/realtime scheduling) which the in-process Android
  model replaces anyway.

Required flags for the engine on Android (differ from the desktop build):

```
-std=gnu11            # C23's K&R-prototype removal is the only language blocker
-fcommon              # legacy tentative globals
-DHAVE_CONFIG_H -DBRISTOL_VOICECOUNT=32 -DBRISTOL_RAMP_RATE=10
-DBRISTOL_LIN_ATTACK -D_BRISTOL_DRAIN -DBRISTOL_HAS_ALSA=0
# DROP the desktop flags: -msse -mfpmath=sse (x86-only), -D_BRISTOL_JACK*, ALSA/JACK
```

Audio render entry point: `bristol/audioEngine.c:104`
`doAudioOps(audioMain*, float *outbuf, float *startbuf)` — fills stereo
interleaved float, `audiomain->samplecount` frames at `audiomain->samplerate`.
`audioMain` struct: `include/bristol/bristol.h`.

## Plan

### Phase 0 — Foundation  ✅ (done / in progress)
Install JUCE + NDK/SDK/CMake; prove the engine cross-compiles; build Projucer.

### Phase 1 — Engine as a library  ✅ (in-process engine working)
Done: the engine is packaged as a host static lib and driven **in-process** with
no daemon, no sockets, no device backend. See `juceport/`:

- `engine/bristol_glue.c` — clean C API (`bristol_init`, `bristol_load_synth`,
  `bristol_render`, `bristol_note_on/off`, `bristol_set_param`). It replays the
  brighton GUI handshake (HELLO→MIDICHANNEL→REQSTART→INIT_ALGO) by calling
  `midiMsgHandler()` directly, and pulls audio via `doAudioOps()` like the JACK shim.
- `engine/bristol_stubs.c` — no-op replacements for the unused daemon/socket/device
  layer (so the engine links standalone).
- `test/test_engine.c` + `build_host_test.sh` — desktop harness: loads the Mini,
  plays a note, writes a WAV, measures RMS.

**Verified end-to-end:** with the `A440` self-test flag the full path
(init → load synth → `doAudioOps` → output buffer → WAV) **produces audio**
(`RESULT: AUDIO PRESENT`). Engine init, 16-voice allocation, MIDI note routing
(`midiNoteOn`→ringbuffer→`rbMidiNoteOn`) all confirmed working in-process.

Init-ordering gotchas discovered (all handled in `bristol_glue.c`):
`opCount=BRISTOL_SYNTHCOUNT` before `initAudioThread`; `atStatus=EXIT` during HELLO
then `OK` before INIT_ALGO; create `rb`/`rbfp` ringbuffers; clear `BRISTOL_HOLDDOWN`.

**Remaining gap (Phase 1→2 boundary):** a played note is still silent because the
freshly-loaded synth has no patch — default operator params don't yield an audible
voice. Next: load a factory `.mem` patch (or set a minimal param set) via the
per-synth GUI dispatch map. This is parameter work, not architecture.

### Phase 2 — JUCE audio shell  ✅ (note makes sound + LV2 builds)
Done:
- **A played note makes sound.** The test harness loads the Mini, plays middle C,
  and renders a real note (RMS≈0.5, peak≈0.9 after scaling). The final blocker was
  `baudio->gain` defaulting to 0 (the engine's auto-default-to-1.0 is commented out)
  — plus the Mini's `MASTER_ONOFF`/`MIX_OSC*` flags and an amp-envelope patch.
- **`BristolProcessor : juce::AudioProcessor`** (`juceport/plugin/`) wraps the engine:
  `prepareToPlay`→`bristol_init`+`bristol_load_synth`; `processBlock`→route JUCE MIDI
  to `bristol_note_on/off` and pull audio via `bristol_render`.
- **First LV2 plugin built**: `juceport/CMakeLists.txt` (`juce_add_plugin FORMATS LV2
  Standalone`) produces a valid `Bristol.lv2` bundle (manifest/dsp/ui .ttl +
  `libBristol.so`, 5 MB) with the full engine statically linked. Built host-side with
  the Android SDK's CMake (no apt). Engine flags isolated to a `bristol_engine`
  C static-lib target (`-std=gnu11 -fcommon` + Android define set).

Build: `cmake -S juceport -B juceport/build-host -G "Unix Makefiles"` then
`cmake --build juceport/build-host --target Bristol_LV2`. (Use the SDK cmake at
`~/Android/Sdk/cmake/3.22.1/bin/cmake`.) Output bundle:
`juceport/build-host/Bristol_artefacts/Release/LV2/Bristol.lv2` — load it in Carla/
Ardour/jalv on an audio-capable host to play.

Remaining for Phase 2: confirm audio in a live LV2 host (needs Carla/jalv + audio
device).

### Android APK  ✅ (builds, installable)
The JUCE Standalone + full engine cross-compiles to an **Android arm64 `.so`** via
the same CMake (`-DCMAKE_TOOLCHAIN_FILE=<ndk>/build/cmake/android.toolchain.cmake
-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29`, target `Bristol_Standalone`).
It links Oboe (bundled in JUCE). Packaged into an APK with a hand-written Gradle
project (`juceport/android/`): prebuilt `.so` → `jniLibs/arm64-v8a/libjuce_jni.so`
(JUCE's `Java.java` loads `juce_jni`), JUCE Java glue copied from the modules,
`AndroidManifest.xml` with `com.rmsl.juce.JuceApp`/`JuceActivity`. One script:
`juceport/build_android_apk.sh`. Output: `juceport/android/app/build/outputs/apk/
debug/app-debug.apk` (5.5 MB, debug-signed, minSdk 29, compileSdk 35, arm64-v8a).

Android-specific fixes: NDK clang needs `-Wno-error=implicit-function-declaration`
(+ siblings) on the legacy C; Bionic lacks `index`/`rindex`/`pthread_cancel`
(shimmed in `bristol_stubs.c`); JUCE 8.0.13 requires **compileSdk 35** + **AGP 8.6**;
dropped `VirtualMidiServices.java` (needs API-35 build) — unneeded for a synth.

### 3 synths wired
`bristol_glue` + `BristolProcessor` support **Mini / Prophet / Juno** via
`setSynthType` + `bristol_apply_demo_patch`. Host test (`SYNTH=mini|prophet|juno`):
**Mini** clean, **Juno** audible (quiet), **Prophet** routes correctly but its
demo patch needs more signal-chain params (silent for now). Real patches/GUIs
will replace the demo patches.

### Not yet verified / next
- Live audio on a real device/emulator (no audio device in this build env) and in
  an LV2 host. The APK is arm64-only (add x86_64 for the emulator).
- In-app synth **selector UI** (APK currently launches the Mini; selection is part
  of the GUI phase) + Prophet patch tuning + the 3 faithful panels.

### Phase 3 — GUI, one synth at a time
Rebuild the `brighton` front-ends as JUCE `Component`s. Start with one synth
(e.g. the Mini) as the template — knobs/switches mapped to engine
operator/controller params — then replicate across the remaining emulations.
The bitmap assets under `bitmaps/` can be reused as JUCE images.

### Phase 4 — Patches, packaging, polish
Bundle the `memory/` patch library as app assets (replacing `$HOME/.bristol`
file paths in `thesermon.c`). Per-synth LV2 plugins vs. one multi-synth plugin
is a packaging decision. Then preset management, MIDI-learn, store metadata.

## Honest scope note

Phases 0–2 (foundation + one synth audible on both targets) are the near-term,
tractable milestones. Phase 3 (faithful GUIs for all ~48 emulations) is the bulk
of the work and is genuinely a multi-month effort; it is built incrementally,
one emulation at a time, on top of the shared core.
