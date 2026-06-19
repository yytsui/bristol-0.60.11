#!/bin/bash
# Build the Bristol Android APK: cross-compile the JUCE Standalone + engine .so
# for arm64, then package it (prebuilt .so in jniLibs) into an APK with Gradle.
# Prereqs: NDK r27c, SDK platform android-35 + cmake 3.22.1, Gradle 8.7, JDK 17.
set -e
cd "$(dirname "$0")/.."                       # repo root
ROOT=$(pwd)
export ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}
CM=$ANDROID_HOME/cmake/3.22.1/bin/cmake
NDK=$ANDROID_HOME/ndk/27.2.12479018
GRADLE=${GRADLE:-$HOME/gradle-dl/gradle-8.7/bin/gradle}
STRIP=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip
ABI=arm64-v8a

echo "== 1. configure + build the Android .so (JUCE Standalone + engine) =="
"$CM" -S juceport -B juceport/build-android -G "Unix Makefiles" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-29 -DCMAKE_BUILD_TYPE=Release
"$CM" --build juceport/build-android --target Bristol_Standalone -j"$(nproc)"

echo "== 2. strip + install as libjuce_jni.so (JUCE loads 'juce_jni') =="
SO=juceport/build-android/Bristol_artefacts/Release/Standalone/libBristol_Standalone.so
DEST=juceport/android/app/src/main/jniLibs/$ABI
mkdir -p "$DEST"
"$STRIP" -o "$DEST/libjuce_jni.so" "$SO"

echo "== 3. package the APK with Gradle =="
cd juceport/android
echo "sdk.dir=$ANDROID_HOME" > local.properties
"$GRADLE" :app:assembleDebug --no-daemon

echo "== APK: =="
ls -lh app/build/outputs/apk/debug/app-debug.apk
