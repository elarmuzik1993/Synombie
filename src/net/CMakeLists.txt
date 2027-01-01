# Everything on a socket: the HTTPS client behind agent::IHttpClient and the local MCP server
# (its tools come from engine). JUCE-dependent: INTERFACE, compiled into each binary that links it.
add_library(synombie_net INTERFACE)
add_library(synombie::net ALIAS synombie_net)

target_sources(synombie_net INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/JuceHttpClient.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/LocalHttpClient.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/McpProtocol.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/McpServer.cpp")
synombie_add_own_sources(JuceHttpClient.cpp LocalHttpClient.cpp McpProtocol.cpp McpServer.cpp)   # warnings as errors where it is compiled
target_include_directories(synombie_net INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(synombie_net INTERFACE
    synombie::agent
    synombie::tools
    nlohmann_json::nlohmann_json
    juce::juce_core)
