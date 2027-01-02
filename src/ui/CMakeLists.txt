# The editor: the knob page generated from the schema, the mod routes, the chat. Depends on the engine's
# parameters; the engine never depends on the UI.
# INTERFACE for the same reason as synombie_engine.
add_library(synombie_ui INTERFACE)
add_library(synombie::ui ALIAS synombie_ui)

# The typeface and the logo, compiled in: a plugin has no folder of its own to read them from.
juce_add_binary_data(synombie_ui_assets
    HEADER_NAME SynombieUiAssets.h
    NAMESPACE synombie::ui::assets
    SOURCES assets/Inter-Regular.ttf assets/Inter-Bold.ttf assets/monolit-beatz.png)

target_sources(synombie_ui INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/AgentRow.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AgentRows.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AiAppsView.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ChatArea.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ChatPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ConnectQuestion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/DiffCard.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/HistoryButton.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/KnobPage.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/LfoDrawingPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/LibraryButton.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Look.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/McpPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ModulationPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SavePanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SynthEditor.cpp")
synombie_add_own_sources(AgentRow.cpp AgentRows.cpp AiAppsView.cpp ChatArea.cpp ChatPanel.cpp ConnectQuestion.cpp DiffCard.cpp
    HistoryButton.cpp KnobPage.cpp LfoDrawingPanel.cpp LibraryButton.cpp Look.cpp McpPanel.cpp ModulationPanel.cpp SavePanel.cpp SynthEditor.cpp)
target_include_directories(synombie_ui INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(synombie_ui INTERFACE
    synombie::engine
    synombie::patch
    synombie::schema
    synombie_ui_assets
    juce::juce_gui_basics)
