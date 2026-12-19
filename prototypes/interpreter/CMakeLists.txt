cmake_minimum_required(VERSION 3.22)

# The library, tests and benchmark moved to ../../core (Phase 1, package 2a).
# This project only keeps the optional JUCE listening app from Phase 0.
project(sqn_interpreter_prototype VERSION 0.1.0 LANGUAGES C CXX)

add_subdirectory(../../core core)

option(SQN_BUILD_APP "Build the JUCE standalone app (downloads JUCE)" OFF)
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
    include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/SqnResignBundle.cmake)
    sqn_resign_bundle(sqn_proto_app)
endif()
