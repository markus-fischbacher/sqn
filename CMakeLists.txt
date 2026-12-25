cmake_minimum_required(VERSION 3.22)

# Deployment target: macOS 11.0, the first release that runs on Apple Silicon (JUCE 9.0.7 lists
# Apple Silicon macOS 11.0 as its minimum). We never build for Intel, so nothing older is useful.
# Must be set before project(). Revisit if Live or Logic require a newer macOS.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "Apple Silicon only" FORCE)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/SqnVersion.cmake)
project(sqn VERSION ${SQN_VERSION} LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Sound rules (CLAUDE.md); warnings are set per target (core: sqn_warnings, plugin: JUCE flags): no fused multiply-add, no fast-math, no -march=native.
if(NOT MSVC)
    add_compile_options(-ffp-contract=off -fno-fast-math)
endif()

# Windows: static MSVC runtime (/MT), so the test person needs no VC++ redistributable. Must be set before the first target (JUCE reads it).
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

enable_testing()

# Row coverage of the hand-test protocol: the test executables write which protocol rows they covered into build/rows
# (tools/protocol/row_cover.h, read by tools/protocol/auto_fill.cpp). Test code only.
add_compile_definitions(SQN_ROWS_DIR="${CMAKE_BINARY_DIR}/rows")
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/tools/protocol)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/core/CMakeLists.txt)
    add_subdirectory(core)
endif()

# Unit tests of the Live test tooling (tools/live-test, no Live needed). Only if Python 3 is found: no new CI dependency.
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/live-test/tests)
    add_test(NAME sqn_live_test_tools
        COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tools/live-test/tests)
endif()
# The bill of materials (tools/make_sbom.py) matches THIRD_PARTY_LICENSES.md and the pinned versions.
if(Python3_Interpreter_FOUND)
    add_test(NAME sqn_sbom_tests COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tools/tests)
endif()

# Reader/writer of the test protocol (docs/TESTPROTOKOLL-phase*.md), plain C++. Only the tests are always built; the plugin links the
# library only with SQN_DEV_TOOLS=ON (see src/plugin/CMakeLists.txt).
add_library(sqn_protocol_file STATIC tools/protocol/ProtocolFile.cpp)
target_include_directories(sqn_protocol_file PUBLIC tools/protocol)
add_executable(sqn_protocol_tests tools/protocol/protocol_test.cpp)
target_link_libraries(sqn_protocol_tests PRIVATE sqn_protocol_file)
add_test(NAME sqn_protocol_tests COMMAND sqn_protocol_tests)
# Auto-entry of the automatic test results into the protocols (sqn_auto_fill), run by tools/live-test/cycle.sh after ctest.
add_library(sqn_protocol_autofill STATIC tools/protocol/AutoFill.cpp)
target_link_libraries(sqn_protocol_autofill PUBLIC sqn_protocol_file)
add_executable(sqn_auto_fill tools/protocol/auto_fill.cpp)
target_link_libraries(sqn_auto_fill PRIVATE sqn_protocol_autofill)
add_executable(sqn_auto_fill_tests tools/protocol/auto_fill_test.cpp)
target_link_libraries(sqn_auto_fill_tests PRIVATE sqn_protocol_autofill)
add_test(NAME sqn_auto_fill_tests COMMAND sqn_auto_fill_tests)
# Every row ID named in a test source exists in a protocol, and every protocol row that claims an automatic test is covered by one
# (a typo would otherwise cover nothing, silently).
add_test(NAME sqn_row_ids COMMAND sqn_auto_fill --rows-dir ${CMAKE_BINARY_DIR}/rows-none --src ${PROJECT_SOURCE_DIR} --strict --dry-run
    ${PROJECT_SOURCE_DIR}/docs/TESTPROTOKOLL-phase1.md ${PROJECT_SOURCE_DIR}/docs/TESTPROTOKOLL-phase2.md
    ${PROJECT_SOURCE_DIR}/docs/TESTPROTOKOLL-phase3.md)

# The standalone app's pure logic (computer keyboard layout, tap tempo, MIDI-learn map, app transport, WAV writer, recorder): plain C++, no
# JUCE, so it is built and tested on every platform including the Linux CI job.
find_package(Threads REQUIRED)
add_library(sqn_app_logic STATIC src/app_logic/KeyMap.cpp src/app_logic/MidiLearnMap.cpp src/app_logic/WavWriter.cpp src/app_logic/Recorder.cpp)
target_include_directories(sqn_app_logic PUBLIC src/app_logic)
target_compile_features(sqn_app_logic PUBLIC cxx_std_20)
target_link_libraries(sqn_app_logic PUBLIC Threads::Threads)
if(NOT MSVC)
    target_compile_options(sqn_app_logic PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()
add_executable(sqn_app_logic_tests src/app_logic/app_logic_tests.cpp)
target_link_libraries(sqn_app_logic_tests PRIVATE sqn_app_logic)
if(NOT MSVC)
    target_compile_options(sqn_app_logic_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME sqn_app_logic_tests COMMAND sqn_app_logic_tests)

# Developer tools (the hand-test window with the test protocol, gear menu). OFF by default and OFF in CI and releases:
# test tooling must not ship. Only set it in a local build (tools/live-test/cycle.sh does).
option(SQN_DEV_TOOLS "Build the developer test window into the plugin (never for CI artefacts or releases)" OFF)

# SQN_BUILD_PLUGIN=OFF builds only the JUCE-free parts (used on Linux CI, which has no JUCE system deps).
option(SQN_BUILD_PLUGIN "Build the plugin and standalone (needs JUCE)" ON)
if(SQN_BUILD_PLUGIN)
    include(FetchContent)
    # JUCE pinned to a release tag, used under AGPLv3. Keep in sync with the cache key in build.yml.
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
    # With the JUCE sources at hand, the bill of materials is also checked against JUCE's own inventory.
    if(Python3_Interpreter_FOUND)
        set_tests_properties(sqn_sbom_tests PROPERTIES ENVIRONMENT "SQN_JUCE_DIR=${juce_SOURCE_DIR}")
    endif()
    add_subdirectory(src/plugin)
endif()
