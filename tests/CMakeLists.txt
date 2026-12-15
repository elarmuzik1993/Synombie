# Test executables. Catch2 and the test support code stay here: no production target links them.
include(Catch)

# Pure DSP unit tests: no JUCE, so they build and run in seconds (verify.sh --quick).
add_executable(synombie_unit_tests
    unit/GainTests.cpp
    unit/SineVoicesTests.cpp)
target_link_libraries(synombie_unit_tests PRIVATE synombie::dsp Catch2::Catch2WithMain)
synombie_set_warnings(synombie_unit_tests)
catch_discover_tests(synombie_unit_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "unit: ")

# AudioProcessor, integration and offline-render tests, against the same engine the plugin ships.
juce_add_console_app(synombie_engine_tests PRODUCT_NAME "synombie_engine_tests" NEEDS_CURL TRUE)
target_sources(synombie_engine_tests PRIVATE
    support/AllocationTracker.cpp
    support/JuceTestListener.cpp
    support/OfflineRenderer.cpp
    support/WavFile.cpp
    integration/ProcessorTests.cpp
    audio/RenderRegressionTests.cpp)
target_include_directories(synombie_engine_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(synombie_engine_tests PRIVATE
    SYNOMBIE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_link_libraries(synombie_engine_tests PRIVATE
    synombie::engine
    juce::juce_audio_formats
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
    Catch2::Catch2WithMain)
synombie_set_juce_warnings(synombie_engine_tests)
catch_discover_tests(synombie_engine_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "engine: ")
