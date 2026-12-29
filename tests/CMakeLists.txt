# Test executables. Catch2 and the test support code stay here: no production target links them.
include(Catch)

# Unit tests of every pure module, one folder each (tests/unit/<module>/, docs/ARCHITECTURE.md):
# no JUCE, so they build and run in seconds (verify.sh --quick). Link each module tested.
add_executable(synombie_unit_tests
    unit/dsp/AdsrTests.cpp
    unit/dsp/DelayTests.cpp
    unit/dsp/DrawnLfoTests.cpp
    unit/dsp/DriveTests.cpp
    unit/dsp/LimiterTests.cpp
    unit/dsp/FilterTests.cpp
    unit/dsp/GainTests.cpp
    unit/dsp/LfoTests.cpp
    unit/dsp/ReverbTests.cpp
    unit/dsp/SignalPathTests.cpp
    unit/dsp/VoiceModulationTests.cpp
    unit/dsp/VoicePoolTests.cpp
    unit/dsp/WavetableTests.cpp
    unit/dsp/WavetableOscillatorTests.cpp
    unit/ears/DriftTests.cpp
    unit/ears/MeasurementsTests.cpp
    unit/schema/DisplayNamesTests.cpp
    unit/schema/SchemaTests.cpp
    unit/schema/ValueTextTests.cpp
    unit/patch/CloseMatchesTests.cpp
    unit/patch/CoerceTests.cpp
    unit/patch/DiffTests.cpp
    unit/patch/LfoPointsTests.cpp
    unit/patch/PatchTests.cpp
    unit/patch/PresetTests.cpp
    unit/render/IdleTests.cpp
    unit/render/BuiltinWavetablesTests.cpp
    unit/render/ModulationTests.cpp
    unit/render/NoteRenderTests.cpp
    unit/render/TempoTests.cpp
    unit/render/VariationsTests.cpp
    unit/render/VoiceMappingTests.cpp
    unit/providers/AnthropicMessagesTests.cpp
    unit/providers/OpenAiChatTests.cpp
    unit/agent/ChatSessionTests.cpp
    unit/agent/ProviderRequestTests.cpp
    unit/agent/TasteTests.cpp
    unit/agent/TurnRecordTests.cpp
    unit/tools/ArgumentsTests.cpp
    unit/tools/PatchToolsTests.cpp
    unit/tools/RegistryTests.cpp
    unit/tools/SoundGuideTests.cpp)
target_include_directories(synombie_unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")   # fakes/
target_link_libraries(synombie_unit_tests PRIVATE
    synombie::dsp synombie::ears synombie::schema synombie::patch synombie::render synombie::providers
    synombie::agent synombie::tools
    nlohmann_json::nlohmann_json Catch2::Catch2WithMain)
target_compile_definitions(synombie_unit_tests PRIVATE
    SYNOMBIE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
synombie_set_warnings(synombie_unit_tests)
catch_discover_tests(synombie_unit_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "unit: ")

# AudioProcessor, integration and offline-render tests, against the same engine the plugin ships.
juce_add_console_app(synombie_engine_tests PRODUCT_NAME "synombie_engine_tests" NEEDS_CURL TRUE)
target_sources(synombie_engine_tests PRIVATE
    support/AllocationTracker.cpp
    support/JuceTestListener.cpp
    support/OfflineRenderer.cpp
    support/WavFile.cpp
    integration/AgentUndoTests.cpp
    integration/ChatSwitchTests.cpp
    integration/ChatWorkerTests.cpp
    integration/EffectsTests.cpp
    integration/HandOverStressTests.cpp
    integration/HandOverTests.cpp
    integration/HostThreadTests.cpp
    integration/HostToolsTests.cpp
    integration/HttpClientTests.cpp
    integration/KeyStoreTests.cpp
    integration/LiveProviderTests.cpp
    integration/McpServerTests.cpp
    integration/McpHubTests.cpp
    integration/McpTokenTests.cpp
    integration/ModulationTests.cpp
    integration/PatchBindingTests.cpp
    integration/PresetLibraryTests.cpp
    integration/ProcessorTests.cpp
    integration/SoundCheckTests.cpp
    integration/TempoTests.cpp
    integration/SoundGuideTests.cpp
    integration/TurnLogTests.cpp
    integration/VariationToolsTests.cpp
    audio/MidNoteChangeTests.cpp
    audio/PatchFuzzTests.cpp
    audio/PerformanceTests.cpp
    audio/ReferenceTests.cpp
    audio/RenderRegressionTests.cpp)
target_include_directories(synombie_engine_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(synombie_engine_tests PRIVATE
    SYNOMBIE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    SYNOMBIE_LOCKS_HOST_CALLS=1     # the Linux behaviour, tested on every platform
    JUCE_MODAL_LOOPS_PERMITTED=1)   # tests pump the message loop while a call runs
if(SYNOMBIE_SANITIZERS)
    # Sanitized builds are slow by design: the CPU budget test reports but does not enforce.
    target_compile_definitions(synombie_engine_tests PRIVATE SYNOMBIE_SANITIZED)
endif()
target_link_libraries(synombie_engine_tests PRIVATE
    synombie::engine
    juce::juce_audio_formats
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
    Catch2::Catch2WithMain)
if(TARGET synombie::ui)
    # The editor against the same processor, with no window (docs/ARCHITECTURE.md: ui tests).
    target_sources(synombie_engine_tests PRIVATE ui/ChatPanelTests.cpp ui/KnobPageTests.cpp ui/SynthEditorTests.cpp
                                                         ui/LfoDrawingPanelTests.cpp ui/ModulationPanelTests.cpp)
    target_link_libraries(synombie_engine_tests PRIVATE synombie::ui)
endif()
synombie_set_juce_warnings(synombie_engine_tests)
catch_discover_tests(synombie_engine_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "engine: " TEST_SPEC "~[timing]")
# Tests that measure time run with nothing beside them, so `ctest -j` is safe.
catch_discover_tests(synombie_engine_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "engine: " TEST_SPEC "[timing]"
    PROPERTIES RUN_SERIAL TRUE)

# The built VST3 in a small host, as a DAW loads it: what only the finished plugin can show.
if(TARGET ${SYNOMBIE_PLUGIN_TARGET}_VST3)
    juce_add_console_app(synombie_host_tests PRODUCT_NAME "synombie_host_tests")
    target_sources(synombie_host_tests PRIVATE support/JuceTestListener.cpp host/AgentToolsTests.cpp)
    target_include_directories(synombie_host_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/plugin/include")
    target_compile_definitions(synombie_host_tests PRIVATE
        SYNOMBIE_PLUGIN_INFO="${CMAKE_BINARY_DIR}/plugin-info.env"
        JUCE_PLUGINHOST_VST3=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(synombie_host_tests PRIVATE
        juce::juce_audio_processors
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
        nlohmann_json::nlohmann_json
        Catch2::Catch2WithMain)
    synombie_set_juce_warnings(synombie_host_tests)
    add_dependencies(synombie_host_tests ${SYNOMBIE_PLUGIN_TARGET}_VST3)
    catch_discover_tests(synombie_host_tests DISCOVERY_MODE PRE_TEST TEST_PREFIX "host: ")
endif()

# Real-time handoff stress test from the reference prototype (NFR-01, NFR-02): 10 s with the audio
# thread paced at 128 frames, 48 kHz, while another thread hammers parameters and swaps
# structures. Fails on any allocation in the audio callback, a structure out of order or a full
# garbage queue; under the asan and tsan presets it also fails on any race or memory error.
find_package(Threads REQUIRED)
add_executable(synombie_rt_stress "${PROJECT_SOURCE_DIR}/reference/rt/rt_handoff.cpp")
target_compile_features(synombie_rt_stress PRIVATE cxx_std_17)
target_link_libraries(synombie_rt_stress PRIVATE Threads::Threads)
add_test(NAME "stress: real-time handoff, 10 s paced" COMMAND synombie_rt_stress paced 10)
set_tests_properties("stress: real-time handoff, 10 s paced" PROPERTIES RUN_SERIAL TRUE)

# RealtimeSanitizer (R91) proves nothing if it sees nothing: this probe mallocs in a function marked
# as the audio path is, and passes only when the sanitizer stops it.
if("realtime" IN_LIST SYNOMBIE_SANITIZERS)
    add_executable(synombie_rtsan_probe support/RealtimeProbe.cpp)
    target_link_libraries(synombie_rtsan_probe PRIVATE synombie::dsp)
    synombie_set_warnings(synombie_rtsan_probe)
    add_test(NAME "rtsan: a malloc on the audio path is caught" COMMAND synombie_rtsan_probe)
    set_tests_properties("rtsan: a malloc on the audio path is caught" PROPERTIES
        ENVIRONMENT "RTSAN_OPTIONS=halt_on_error=0"   # report it and go on: ctest fails any abort
        PASS_REGULAR_EXPRESSION "RealtimeSanitizer: unsafe-library-call")
endif()
