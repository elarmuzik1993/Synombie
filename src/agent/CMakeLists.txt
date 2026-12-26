# One chat turn (RDD CHT-02, CHT-04) and the contracts it needs (IHttpClient, IToolHost, IClock, ITurnLog). Pure C++20: no JUCE, no threads of its own (docs/ARCHITECTURE.md).
add_library(synombie_agent STATIC
    ChatSession.cpp
    Exchange.cpp
    Taste.cpp
    TasteSignal.cpp
    TurnRecord.cpp)
add_library(synombie::agent ALIAS synombie_agent)

target_include_directories(synombie_agent PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_agent PUBLIC cxx_std_20)
target_link_libraries(synombie_agent PUBLIC synombie::providers synombie::tools)
set_target_properties(synombie_agent PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_agent)
