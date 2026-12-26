# Patch to sound, written once (docs/ARCHITECTURE.md): mod routes resolved to indices, the
# modulation maths, and the offline note render. A port of the patch-to-engine half of
# reference/synthproto/engine.py. Pure C++20: no JUCE.
add_library(synombie_render STATIC
    BuiltinWavetables.cpp
    Modulation.cpp
    NoteRender.cpp
    Tempo.cpp
    Variations.cpp
    VoiceMapping.cpp)
add_library(synombie::render ALIAS synombie_render)

target_include_directories(synombie_render PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_render PUBLIC cxx_std_20)
target_link_libraries(synombie_render PUBLIC synombie::dsp synombie::schema synombie::patch)
set_target_properties(synombie_render PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_render)
