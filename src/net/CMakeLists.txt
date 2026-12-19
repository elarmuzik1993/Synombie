# Everything on a socket: the HTTPS client behind agent::IHttpClient; the local MCP server joins
# in M3. JUCE-dependent: INTERFACE, compiled into each binary that links it.
add_library(synombie_net INTERFACE)
add_library(synombie::net ALIAS synombie_net)

target_sources(synombie_net INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/JuceHttpClient.cpp")
synombie_add_own_sources(JuceHttpClient.cpp)   # warnings as errors where it is compiled
target_include_directories(synombie_net INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(synombie_net INTERFACE
    synombie::agent
    juce::juce_core)
