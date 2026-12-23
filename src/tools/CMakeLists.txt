# The tools the chat and MCP share (RDD MCP-01, MCP-02, PRV-04): their JSON contracts, instructions,
# sound guide, argument coercion and patch edits. Pure C++20: no JUCE (docs/ARCHITECTURE.md).
add_library(synombie_tools STATIC
    Arguments.cpp
    PatchTools.cpp
    Registry.cpp
    SoundGuide.cpp)
add_library(synombie::tools ALIAS synombie_tools)

target_include_directories(synombie_tools PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_tools PUBLIC cxx_std_20)
# PUBLIC: schemas and arguments are JSON values in the public headers.
target_link_libraries(synombie_tools PUBLIC synombie::patch synombie::schema nlohmann_json::nlohmann_json)
set_target_properties(synombie_tools PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_tools)
