# Audio-processing and plugin logic: the AudioProcessor, its parameters and state. No editor.
#
# An INTERFACE library on purpose: JUCE modules must be compiled once per binary, with that
# binary's configuration, so the plugin and the test executables each compile these sources
# together with their own copy of JUCE.
add_library(synombie_engine INTERFACE)
add_library(synombie::engine ALIAS synombie_engine)

target_sources(synombie_engine INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/AgentApps.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AgentCommands.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ChatWorker.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/History.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/KeyRing.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/LfoDrawing.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/McpHub.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/McpTools.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Parameters.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PatchBinding.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Providers.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ResultSaver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SoundCheck.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SynthProcessor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SystemCommandRunner.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ToolRunner.cpp")
synombie_add_own_sources(AgentApps.cpp AgentCommands.cpp ChatWorker.cpp History.cpp KeyRing.cpp LfoDrawing.cpp McpHub.cpp McpTools.cpp Parameters.cpp PatchBinding.cpp Providers.cpp
    ResultSaver.cpp SoundCheck.cpp SynthProcessor.cpp SystemCommandRunner.cpp ToolRunner.cpp)   # warnings as errors where it is compiled
target_include_directories(synombie_engine INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_link_libraries(synombie_engine INTERFACE
    synombie::dsp
    synombie::schema
    synombie::patch
    synombie::render
    synombie::ears
    synombie::tools
    synombie::providers
    synombie::agent
    synombie::net
    synombie::storage
    nlohmann_json::nlohmann_json
    juce::juce_audio_processors
    juce::juce_audio_basics)

# Features the engine never needs; keeps Linux builds free of WebKit. HTTPS for the chat (RDD
# PRV-02) comes from NEEDS_CURL on each binary that compiles the engine (libcurl on Linux).
target_compile_definitions(synombie_engine INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    SYNOMBIE_PLUGIN_PRODUCT_NAME="${SYNOMBIE_PLUGIN_PRODUCT_NAME}"    # cmake/PluginIdentity.cmake
    SYNOMBIE_PLUGIN_VERSION="${SYNOMBIE_PLUGIN_VERSION}")
