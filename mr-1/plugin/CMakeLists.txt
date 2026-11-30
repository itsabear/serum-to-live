include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG        8.0.9
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

set(MR1_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND MR1_FORMATS AU)
endif()

juce_add_plugin(MR1
  COMPANY_NAME             "studiobehr"
  BUNDLE_ID                com.studiobehr.mr1
  PLUGIN_MANUFACTURER_CODE Sbhr
  PLUGIN_CODE              Mr1M
  FORMATS                  ${MR1_FORMATS}
  PRODUCT_NAME             "MR-1"
  IS_SYNTH                 FALSE
  NEEDS_MIDI_INPUT         FALSE
  NEEDS_MIDI_OUTPUT        FALSE
  IS_MIDI_EFFECT           FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  VST3_CATEGORIES          Analyzer
  AU_MAIN_TYPE             kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD  ${APPLE})

target_sources(MR1 PRIVATE PluginProcessor.cpp PluginEditor.cpp)

target_compile_definitions(MR1 PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(MR1
  PRIVATE
    mr_dsp
    mr_render
    juce::juce_audio_utils
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
