cmake_minimum_required(VERSION 3.22)
project(Bristol VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- JUCE ----
# Expects JUCE at ~/JUCE (override with -DJUCE_DIR=...).
if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR "$ENV{HOME}/JUCE")
endif()
add_subdirectory(${JUCE_DIR} JUCE)

set(REPO ${CMAKE_CURRENT_SOURCE_DIR}/..)

# ---- Bristol engine (C) as a static library ----
# All DSP/synth sources except the daemon main (bristol.c), plus libbristol
# utils and the socket-free functional files, plus our in-process glue/stubs.
file(GLOB ENGINE_BRISTOL  ${REPO}/bristol/*.c)
list(FILTER ENGINE_BRISTOL EXCLUDE REGEX "/bristol\\.c$")
file(GLOB ENGINE_LIBUTIL  ${REPO}/libbristol/*.c)

add_library(bristol_engine STATIC
    ${ENGINE_BRISTOL}
    ${ENGINE_LIBUTIL}
    ${REPO}/libbristolmidi/midiFileMgt.c
    ${REPO}/libbristolmidi/midiRoutines.c
    ${REPO}/libbristolmidi/scalaParse.c
    ${REPO}/libbristolic/sid.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/bristol_glue.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/bristol_stubs.c
)
set_target_properties(bristol_engine PROPERTIES C_STANDARD 11 POSITION_INDEPENDENT_CODE ON)
# -w silences warnings, but Android clang promotes several legacy-C constructs to
# hard ERRORS by default (implicit decls, K&R idioms); downgrade those explicitly.
target_compile_options(bristol_engine PRIVATE
    -std=gnu11 -fcommon -ffast-math -w
    -Wno-error=implicit-function-declaration
    -Wno-error=implicit-int
    -Wno-error=int-conversion
    -Wno-error=incompatible-pointer-types
    -Wno-error=int-to-pointer-cast)
target_compile_definitions(bristol_engine PRIVATE
    HAVE_CONFIG_H BRISTOL_VOICECOUNT=32 BRISTOL_RAMP_RATE=10
    BRISTOL_LIN_ATTACK _BRISTOL_DRAIN BRISTOL_HAS_ALSA=0)
target_include_directories(bristol_engine PUBLIC
    ${REPO}/include ${REPO}/include/bristol ${REPO}/include/slab ${REPO}
    ${CMAKE_CURRENT_SOURCE_DIR}/engine)

# ---- JUCE plugin ----
# Desktop: LV2 + Standalone. Android: Standalone only (becomes a SHARED lib that
# the JuceActivity loads); LV2/VST3 are desktop-only formats.
if(ANDROID)
    set(BRISTOL_FORMATS Standalone)
else()
    set(BRISTOL_FORMATS LV2 Standalone)
endif()

juce_add_plugin(Bristol
    PLUGIN_MANUFACTURER_CODE Brst
    PLUGIN_CODE Bri1
    FORMATS ${BRISTOL_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    LV2URI https://github.com/bristol/bristol-juce
    PRODUCT_NAME "Bristol")

target_sources(Bristol PRIVATE
    plugin/BristolProcessor.cpp)

target_compile_definitions(Bristol PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_include_directories(Bristol PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/engine
    ${CMAKE_CURRENT_SOURCE_DIR}/plugin)

target_link_libraries(Bristol PRIVATE
    bristol_engine
    juce::juce_audio_utils
    juce::juce_audio_plugin_client
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
