cmake_minimum_required(VERSION 3.22)

project(sqn_core_project VERSION 0.1.0 LANGUAGES C CXX)

# Standalone (cmake -S core) or add_subdirectory(core) from the root project.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(SQN_CORE_STANDALONE ON)
else()
    set(SQN_CORE_STANDALONE OFF)
endif()

if(SQN_CORE_STANDALONE)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
    if(APPLE)
        # Apple Silicon only (no Intel, no Universal Binary).
        set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "" FORCE)
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SQN_X86_LEVEL "" CACHE STRING
    "Optional x86-64 level for measurements, e.g. x86-64-v2 or x86-64-v3 (empty = compiler default)")

# Rules for the same sound on every system (see CLAUDE.md):
# no fused multiply-add, no fast-math, no -march=native.
# -fno-trapping-math and -fno-math-errno do not change any result. They only
# tell the compiler that we never read FP exception flags or errno, which lets
# GCC vectorize the branch-free own math (Clang does this by default).
add_library(sqn_flags INTERFACE)
if(MSVC)
    target_compile_options(sqn_flags INTERFACE /fp:precise)
else()
    target_compile_options(sqn_flags INTERFACE -ffp-contract=off -fno-fast-math -fno-math-errno -fno-trapping-math)
    if(SQN_X86_LEVEL AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(sqn_flags INTERFACE -march=${SQN_X86_LEVEL})
    endif()
endif()

# Warning flags are private to the core targets (consumers like JUCE targets must not inherit them).
add_library(sqn_warnings INTERFACE)
if(MSVC)
    target_compile_options(sqn_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(sqn_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_library(sqn_core STATIC
    src/formula.cpp
    src/exec.cpp
    src/engine.cpp
    src/patches.cpp
)
add_library(sqn::core ALIAS sqn_core)
target_include_directories(sqn_core PUBLIC include)
target_link_libraries(sqn_core PUBLIC sqn_flags)
target_link_libraries(sqn_core PRIVATE $<BUILD_INTERFACE:sqn_warnings>)

add_executable(sqn_bench bench/bench_main.cpp)
target_link_libraries(sqn_bench PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_bench PRIVATE bench)
target_compile_definitions(sqn_bench PRIVATE
    SQN_COMPILER_ID="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
    SQN_BUILD_FLAGS="${CMAKE_BUILD_TYPE} x86-level=${SQN_X86_LEVEL}")

enable_testing()
add_executable(sqn_core_tests tests/tests.cpp)
target_link_libraries(sqn_core_tests PRIVATE sqn_core sqn_warnings)
target_include_directories(sqn_core_tests PRIVATE bench)
add_test(NAME sqn_core_tests COMMAND sqn_core_tests)
