# Provider presets and adapters (RDD PRV-01 to PRV-05): request bodies built and replies parsed,
# no network. Pure C++20: no JUCE (docs/ARCHITECTURE.md).
add_library(synombie_providers STATIC
    AnthropicMessages.cpp
    OpenAiChat.cpp
    Preset.cpp
    WireJson.cpp)
add_library(synombie::providers ALIAS synombie_providers)

target_include_directories(synombie_providers PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_providers PUBLIC cxx_std_20)
target_link_libraries(synombie_providers PRIVATE nlohmann_json::nlohmann_json)
set_target_properties(synombie_providers PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_providers)
