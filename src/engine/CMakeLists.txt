# Audio-processing and plugin logic: the AudioProcessor, its parameters and state. No editor.
#
# An INTERFACE library on purpose: JUCE modules must be compiled once per binary, with that
# binary's configuration, so the plugin and the test executables each compile these sources
# together with their own copy of JUCE.
add_library(dspws_engine INTERFACE)
add_library(dspws::engine ALIAS dspws_engine)

target_sources(dspws_engine INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/GainProcessor.cpp")
dspws_add_own_sources(GainProcessor.cpp)   # warnings as errors where it is compiled
target_include_directories(dspws_engine INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_link_libraries(dspws_engine INTERFACE
    dspws::dsp
    juce::juce_audio_processors
    juce::juce_audio_basics)

# Features a headless engine never needs; also keeps Linux builds free of curl and WebKit.
target_compile_definitions(dspws_engine INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    DSPWS_PLUGIN_PRODUCT_NAME="${DSPWS_PLUGIN_PRODUCT_NAME}")   # cmake/PluginIdentity.cmake
