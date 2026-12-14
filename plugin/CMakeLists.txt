juce_add_plugin(Lattice
  COMPANY_NAME "Lattice"
  PRODUCT_NAME "Lattice"
  PLUGIN_MANUFACTURER_CODE Ltcs
  PLUGIN_CODE Ltc1
  FORMATS VST3 Standalone
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  VST3_CATEGORIES Instrument Synth
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Lattice PRIVATE PluginProcessor.cpp Parameters.cpp)
target_include_directories(Lattice PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(Lattice PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Lattice
  PUBLIC lattice_dsp juce::juce_audio_utils
  PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
