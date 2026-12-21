# The editor: the knob page generated from the schema, the mod routes. Depends on the engine's
# parameters; the engine never depends on the UI.
# INTERFACE for the same reason as synombie_engine.
add_library(synombie_ui INTERFACE)
add_library(synombie::ui ALIAS synombie_ui)

target_sources(synombie_ui INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/KnobPage.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/McpPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ModulationPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ProviderPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SynthEditor.cpp")
synombie_add_own_sources(KnobPage.cpp McpPanel.cpp ModulationPanel.cpp ProviderPanel.cpp SynthEditor.cpp)
target_include_directories(synombie_ui INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(synombie_ui INTERFACE
    synombie::engine
    synombie::patch
    synombie::schema
    juce::juce_gui_basics)
