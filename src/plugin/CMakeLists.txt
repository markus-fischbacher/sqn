include(${PROJECT_SOURCE_DIR}/cmake/SqnIds.cmake)
include(${PROJECT_SOURCE_DIR}/cmake/SqnResignBundle.cmake)

# COPY_PLUGIN_AFTER_BUILD stays off: nothing is installed automatically.
juce_add_plugin(sqn_plugin
    PRODUCT_NAME "${SQN_PRODUCT_NAME}"
    COMPANY_NAME "${SQN_COMPANY_NAME}"
    BUNDLE_ID ${SQN_BUNDLE_ID}
    PLUGIN_MANUFACTURER_CODE ${SQN_AU_MANUFACTURER}
    PLUGIN_CODE ${SQN_AU_PLUGIN_CODE}
    VERSION ${PROJECT_VERSION}
    FORMATS VST3 AU Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE
    MICROPHONE_PERMISSION_ENABLED FALSE)

target_sources(sqn_plugin PRIVATE PluginProcessor.cpp PluginEditor.cpp)

target_compile_definitions(sqn_plugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_VST3_COMPONENT_CLASS="${SQN_VST3_COMPONENT_CLASS}"
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(sqn_plugin
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(TARGET sqn_core)
    target_link_libraries(sqn_plugin PRIVATE sqn::core)
endif()

# Last POST_BUILD step of every bundle (JUCE writes into the bundle after linking).
foreach(fmt VST3 AU Standalone)
    if(TARGET sqn_plugin_${fmt})
        sqn_resign_bundle(sqn_plugin_${fmt})
    endif()
endforeach()
