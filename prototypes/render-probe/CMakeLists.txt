cmake_minimum_required(VERSION 3.22)
project(sqn_render_probe VERSION 0.1.0 LANGUAGES C CXX)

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

include(FetchContent)
# Same JUCE pin as the interpreter prototype. JUCE is used under AGPLv3.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Rules for the same sound on every system (see CLAUDE.md).
add_library(sqn_flags INTERFACE)
target_compile_options(sqn_flags INTERFACE -ffp-contract=off -fno-fast-math -fno-math-errno -fno-trapping-math -Wall -Wextra)

# The real interpreter supplies the audio-rate data for the scopes.
set(SQN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../core)
add_library(sqn_core STATIC
    ${SQN_SRC}/src/formula.cpp ${SQN_SRC}/src/exec.cpp
    ${SQN_SRC}/src/engine.cpp ${SQN_SRC}/src/patches.cpp)
target_include_directories(sqn_core PUBLIC ${SQN_SRC}/include)
target_link_libraries(sqn_core PUBLIC sqn_flags)

juce_add_gui_app(sqn_render_probe
    PRODUCT_NAME "SQN Render Probe"
    COMPANY_NAME "Klirrwerk"
    BUNDLE_ID com.klirrwerk.sqn.renderprobe
    MICROPHONE_PERMISSION_ENABLED FALSE)
target_sources(sqn_render_probe PRIVATE src/Main.cpp)
target_compile_definitions(sqn_render_probe PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="SQN Render Probe"
    JUCE_APPLICATION_VERSION_STRING="0.1.0")
target_link_libraries(sqn_render_probe PRIVATE
    sqn_core
    juce::juce_audio_utils
    juce::juce_opengl
    juce::juce_recommended_warning_flags)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/SqnResignBundle.cmake)
sqn_resign_bundle(sqn_render_probe)
