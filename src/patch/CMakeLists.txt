# The patch model (RDD PAT-01 to PAT-06, SCH-04, SCH-05): values, mod routes, wavetable scripts
# and meta; validated edits, transactions, diff, undo; the sparse preset JSON. A port of
# reference/synthproto/patch.py. Pure C++20: no JUCE (docs/ARCHITECTURE.md).
add_library(synombie_patch STATIC
    CloseMatches.cpp
    Coerce.cpp
    Diff.cpp
    Idle.cpp
    LfoPoints.cpp
    Patch.cpp
    PatchState.cpp
    Preset.cpp)
add_library(synombie::patch ALIAS synombie_patch)

target_include_directories(synombie_patch PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_patch PUBLIC cxx_std_20)
# PUBLIC: edit values, meta and diff entries are JSON values in the public headers.
target_link_libraries(synombie_patch PUBLIC synombie::schema nlohmann_json::nlohmann_json)
set_target_properties(synombie_patch PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_patch)
