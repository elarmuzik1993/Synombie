# The editor. Depends on the engine's parameters; the engine never depends on the UI.
# INTERFACE for the same reason as dspws_engine.
add_library(dspws_ui INTERFACE)
add_library(dspws::ui ALIAS dspws_ui)

target_sources(dspws_ui INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/GainEditor.cpp")
dspws_add_own_sources(GainEditor.cpp)
target_include_directories(dspws_ui INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(dspws_ui INTERFACE
    dspws::engine
    juce::juce_gui_basics)
