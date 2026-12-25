# The AI's ears (docs/ARCHITECTURE.md): a rendered note in, its measurements and a one-line summary
# out. A port of reference/synthproto/analysis.py. Pure C++20: no JUCE.
add_library(synombie_ears STATIC
    Drift.cpp
    Measurements.cpp)
add_library(synombie::ears ALIAS synombie_ears)

target_include_directories(synombie_ears PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_ears PUBLIC cxx_std_20)
target_link_libraries(synombie_ears PRIVATE synombie::dsp)
set_target_properties(synombie_ears PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_ears)
