cmake_minimum_required(VERSION 3.22)

project(sqn_interpreter_prototype VERSION 0.1.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    # Apple Silicon only (no Intel, no Universal Binary).
    set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "" FORCE)
endif()

option(SQN_BUILD_APP "Build the JUCE standalone app (downloads JUCE)" OFF)
set(SQN_X86_LEVEL "" CACHE STRING
    "Optional x86-64 level for measurements, e.g. x86-64-v2 or x86-64-v3 (empty = compiler default)")

# Rules for the same sound on every system (see CLAUDE.md):
# no fused multiply-add, no fast-math, no -march=native.
# -fno-trapping-math and -fno-math-errno do not change any result. They only
# tell the compiler that we never read FP exception flags or errno, which lets
# GCC vectorize the branch-free own math (Clang does this by default).
add_library(sqn_flags INTERFACE)
if(MSVC)
    target_compile_options(sqn_flags INTERFACE /fp:precise /W4 /permissive-)
else()
    target_compile_options(sqn_flags INTERFACE -ffp-contract=off -fno-fast-math -fno-math-errno -fno-trapping-math -Wall -Wextra)
    if(SQN_X86_LEVEL AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(sqn_flags INTERFACE -march=${SQN_X86_LEVEL})
    endif()
endif()

add_library(sqn_core STATIC
    src/sqn/formula.cpp
    src/sqn/exec.cpp
    src/sqn/engine.cpp
    src/sqn/patches.cpp
)
target_include_directories(sqn_core PUBLIC src)
target_link_libraries(sqn_core PUBLIC sqn_flags)

add_executable(sqn_bench bench/bench_main.cpp)
target_link_libraries(sqn_bench PRIVATE sqn_core)
target_include_directories(sqn_bench PRIVATE bench)
target_compile_definitions(sqn_bench PRIVATE
    SQN_COMPILER_ID="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
    SQN_BUILD_FLAGS="${CMAKE_BUILD_TYPE} x86-level=${SQN_X86_LEVEL}")

enable_testing()
add_executable(sqn_tests tests/tests.cpp)
target_link_libraries(sqn_tests PRIVATE sqn_core)
target_include_directories(sqn_tests PRIVATE bench)
add_test(NAME sqn_tests COMMAND sqn_tests)

if(SQN_BUILD_APP)
    include(FetchContent)
    # JUCE pinned to a release tag (reproducible builds). JUCE is used under AGPLv3.
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_gui_app(sqn_proto_app
        PRODUCT_NAME "SQN Interpreter Prototype"
        COMPANY_NAME "Klirrwerk"
        BUNDLE_ID com.klirrwerk.sqn.interpreterprototype
        MICROPHONE_PERMISSION_ENABLED FALSE)
    target_sources(sqn_proto_app PRIVATE app/Main.cpp)
    target_compile_definitions(sqn_proto_app PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:sqn_proto_app,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:sqn_proto_app,JUCE_VERSION>")
    target_link_libraries(sqn_proto_app PRIVATE
        sqn_core
        juce::juce_audio_utils
        juce::juce_recommended_warning_flags)
    include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/SqnResignBundle.cmake)
    sqn_resign_bundle(sqn_proto_app)
endif()
