# The plugin: the engine's processor plus the editor, wrapped in each platform's native formats.
# AU exists only on macOS; every platform builds VST3 (validated in CI by pluginval) and the
# standalone app (RDD HST-01).
set(SYNOMBIE_PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND SYNOMBIE_PLUGIN_FORMATS AU)
endif()

# Name, codes and bundle ID come from cmake/PluginIdentity.cmake.
juce_add_plugin(${SYNOMBIE_PLUGIN_TARGET}
    PRODUCT_NAME "${SYNOMBIE_PLUGIN_PRODUCT_NAME}"
    COMPANY_NAME "${SYNOMBIE_PLUGIN_COMPANY_NAME}"
    BUNDLE_ID "${SYNOMBIE_PLUGIN_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE ${SYNOMBIE_PLUGIN_MANUFACTURER_CODE}
    PLUGIN_CODE ${SYNOMBIE_PLUGIN_CODE}
    FORMATS ${SYNOMBIE_PLUGIN_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_CURL TRUE                   # HTTPS for the chat on Linux (RDD PRV-02)
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE     # CI installs the AU itself before auval
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth)

target_sources(${SYNOMBIE_PLUGIN_TARGET} PRIVATE PluginEntry.cpp Vst3AgentTools.cpp)
target_include_directories(${SYNOMBIE_PLUGIN_TARGET} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_link_libraries(${SYNOMBIE_PLUGIN_TARGET}
    PRIVATE
        synombie::ui
        juce::juce_audio_utils      # the standalone app's audio and MIDI device window
        juce::juce_audio_devices
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
synombie_set_juce_warnings(${SYNOMBIE_PLUGIN_TARGET})

# Link-time optimisation: off unless SYNOMBIE_LTO is on (CMakeLists.txt). It slows every Release
# link, MSVC's most, and the compiler cache helps less; a plugin turns it on for the builds it
# ships, and validates those builds with pluginval too.
if(SYNOMBIE_LTO)
    target_link_libraries(${SYNOMBIE_PLUGIN_TARGET} PUBLIC juce::juce_recommended_lto_flags)
endif()

# build/<preset>/plugin-info.env: where the built plugins are and what auval needs, one KEY=value
# per line (values unquoted, may hold spaces). verify.sh and CI read it, so neither repeats the
# identity above.
set(synombie_plugin_info
    "PLUGIN_NAME=${SYNOMBIE_PLUGIN_PRODUCT_NAME}"
    "PLUGIN_VST3=$<GENEX_EVAL:$<TARGET_PROPERTY:${SYNOMBIE_PLUGIN_TARGET}_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
if(APPLE)
    list(APPEND synombie_plugin_info
        "PLUGIN_AU=$<GENEX_EVAL:$<TARGET_PROPERTY:${SYNOMBIE_PLUGIN_TARGET}_AU,JUCE_PLUGIN_ARTEFACT_FILE>>"
        "AUVAL_TYPE=aumu"
        "AUVAL_SUBTYPE=${SYNOMBIE_PLUGIN_CODE}"
        "AUVAL_MANUFACTURER=${SYNOMBIE_PLUGIN_MANUFACTURER_CODE}")
endif()
list(JOIN synombie_plugin_info "\n" synombie_plugin_info)
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/plugin-info.env" CONTENT "${synombie_plugin_info}\n")
