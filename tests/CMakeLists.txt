# Test executables. Catch2 and the test support code stay here: no production target links them.
include(Catch)

# Pure DSP unit tests: no JUCE, so they build and run in seconds (verify.sh --quick).
add_executable(dspws_unit_tests
    unit/GainTests.cpp)
target_link_libraries(dspws_unit_tests PRIVATE dspws::dsp Catch2::Catch2WithMain)
dspws_set_warnings(dspws_unit_tests)
catch_discover_tests(dspws_unit_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "unit: ")

# AudioProcessor, integration and offline-render tests, against the same engine the plugin ships.
juce_add_console_app(dspws_engine_tests PRODUCT_NAME "dspws_engine_tests")
target_sources(dspws_engine_tests PRIVATE
    support/AllocationTracker.cpp
    support/JuceTestListener.cpp
    support/OfflineRenderer.cpp
    support/WavFile.cpp
    integration/ProcessorTests.cpp
    audio/RenderRegressionTests.cpp)
target_include_directories(dspws_engine_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(dspws_engine_tests PRIVATE
    DSPWS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_link_libraries(dspws_engine_tests PRIVATE
    dspws::engine
    juce::juce_audio_formats
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
    Catch2::Catch2WithMain)
dspws_set_juce_warnings(dspws_engine_tests)
catch_discover_tests(dspws_engine_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "engine: ")
