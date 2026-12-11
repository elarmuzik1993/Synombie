# The plugin: the engine's processor plus the editor, wrapped in each platform's native formats.
# AU exists only on macOS; the other platforms build VST3 (validated in CI by pluginval).
set(DSPWS_PLUGIN_FORMATS VST3)
if(APPLE)
    list(APPEND DSPWS_PLUGIN_FORMATS AU)
endif()

# Name, codes and bundle ID come from cmake/PluginIdentity.cmake.
juce_add_plugin(${DSPWS_PLUGIN_TARGET}
    PRODUCT_NAME "${DSPWS_PLUGIN_PRODUCT_NAME}"
    COMPANY_NAME "${DSPWS_PLUGIN_COMPANY_NAME}"
    BUNDLE_ID "${DSPWS_PLUGIN_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE ${DSPWS_PLUGIN_MANUFACTURER_CODE}
    PLUGIN_CODE ${DSPWS_PLUGIN_CODE}
    FORMATS ${DSPWS_PLUGIN_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE     # CI installs the AU itself before auval
    AU_MAIN_TYPE kAudioUnitType_Effect   # a synth: kAudioUnitType_MusicDevice, and AUVAL_TYPE aumu below
    VST3_CATEGORIES Fx)

target_sources(${DSPWS_PLUGIN_TARGET} PRIVATE PluginEntry.cpp)

target_link_libraries(${DSPWS_PLUGIN_TARGET}
    PRIVATE
        dspws::ui
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
dspws_set_juce_warnings(${DSPWS_PLUGIN_TARGET})

# Link-time optimisation: off unless DSPWS_LTO is on (CMakeLists.txt). It slows every Release
# link, MSVC's most, and the compiler cache helps less; a plugin turns it on for the builds it
# ships, and validates those builds with pluginval too.
if(DSPWS_LTO)
    target_link_libraries(${DSPWS_PLUGIN_TARGET} PUBLIC juce::juce_recommended_lto_flags)
endif()

# build/<preset>/plugin-info.env: where the built plugins are and what auval needs, one KEY=value
# per line (values unquoted, may hold spaces). verify.sh and CI read it, so neither repeats the
# identity above.
set(dspws_plugin_info
    "PLUGIN_NAME=${DSPWS_PLUGIN_PRODUCT_NAME}"
    "PLUGIN_VST3=$<GENEX_EVAL:$<TARGET_PROPERTY:${DSPWS_PLUGIN_TARGET}_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
if(APPLE)
    list(APPEND dspws_plugin_info
        "PLUGIN_AU=$<GENEX_EVAL:$<TARGET_PROPERTY:${DSPWS_PLUGIN_TARGET}_AU,JUCE_PLUGIN_ARTEFACT_FILE>>"
        "AUVAL_TYPE=aufx"
        "AUVAL_SUBTYPE=${DSPWS_PLUGIN_CODE}"
        "AUVAL_MANUFACTURER=${DSPWS_PLUGIN_MANUFACTURER_CODE}")
endif()
list(JOIN dspws_plugin_info "\n" dspws_plugin_info)
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/plugin-info.env" CONTENT "${dspws_plugin_info}\n")
