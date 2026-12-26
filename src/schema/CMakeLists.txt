# The parameter table and the functions that read it (RDD SCH-01). Pure C++20: no JUCE
# (docs/ARCHITECTURE.md).
add_library(synombie_schema STATIC
    DisplayNames.cpp
    ParamSpec.cpp
    Schema.cpp
    ValueText.cpp)
add_library(synombie::schema ALIAS synombie_schema)

target_include_directories(synombie_schema PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_schema PUBLIC cxx_std_20)
set_target_properties(synombie_schema PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_schema)
