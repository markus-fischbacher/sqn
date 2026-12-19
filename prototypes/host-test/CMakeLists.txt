cmake_minimum_required(VERSION 3.22)

project(sqn_host_test VERSION 0.1.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT APPLE)
    message(FATAL_ERROR "The host test plugin is macOS (Apple Silicon) only.")
endif()
# Apple Silicon only (no Intel, no Universal Binary).
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "" FORCE)

include(FetchContent)
# JUCE pinned to a release tag, same as the interpreter prototype. Used under AGPLv3.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Separate TEST identity. Not the frozen product IDs (Sqn1).
# COPY_PLUGIN_AFTER_BUILD stays off: nothing is installed automatically.
juce_add_plugin(sqn_host_test
    PRODUCT_NAME "SQN Host Test"
    COMPANY_NAME "Klirrwerk"
    BUNDLE_ID com.klirrwerk.sqn.hosttest
    PLUGIN_MANUFACTURER_CODE Klrw
    PLUGIN_CODE SqHt
    FORMATS VST3 AU Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE
    MICROPHONE_PERMISSION_ENABLED FALSE)

target_sources(sqn_host_test PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_compile_definitions(sqn_host_test PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# Same sound rules as the product (see CLAUDE.md): no fused multiply-add,
# no fast-math, no -march=native.
target_compile_options(sqn_host_test PRIVATE -ffp-contract=off -fno-fast-math)

# JUCE writes Contents/Resources/moduleinfo.json into the VST3 bundle in its own
# POST_BUILD step, after the linker's ad-hoc signature. That breaks the bundle seal and
# Live rejects it ("not a plugin"). Re-sign once the bundle is final.
if(TARGET sqn_host_test_VST3)
    add_custom_command(TARGET sqn_host_test_VST3 POST_BUILD
        COMMAND codesign --force --sign - --timestamp=none
            "$<GENEX_EVAL:$<TARGET_PROPERTY:sqn_host_test_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
        VERBATIM)
endif()

target_link_libraries(sqn_host_test
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
