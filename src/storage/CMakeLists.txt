# Everything on disk: today the library folder of saved presets (LIB-04, LIB-08), the user settings (CHT-06)
# and the turn log (EVL-01). API keys go to the system's own store instead (NFR-06).
# JUCE-dependent: INTERFACE, compiled into each binary that links it.
add_library(synombie_storage INTERFACE)
add_library(synombie::storage ALIAS synombie_storage)

target_sources(synombie_storage INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/IoWorker.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/McpToken.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PresetLibrary.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SystemKeyStoreLinux.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SystemKeyStoreMac.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SystemKeyStoreWindows.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SystemTrash.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SystemTrashWindows.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TasteMemory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TurnLog.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UserSettings.cpp")
synombie_add_own_sources(IoWorker.cpp McpToken.cpp PresetLibrary.cpp SystemKeyStoreLinux.cpp SystemKeyStoreMac.cpp
    SystemKeyStoreWindows.cpp SystemTrash.cpp SystemTrashWindows.cpp TasteMemory.cpp TurnLog.cpp
    UserSettings.cpp)   # warnings as errors where it is compiled
target_include_directories(synombie_storage INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(synombie_storage INTERFACE
    synombie::agent
    synombie::patch
    nlohmann_json::nlohmann_json
    juce::juce_audio_formats   # the presets' Ogg previews
    juce::juce_core
    $<$<PLATFORM_ID:Darwin>:-framework\ Security>   # the keychain
    $<$<PLATFORM_ID:Windows>:advapi32>                # Credential Manager; Linux loads libsecret at run time
    $<$<PLATFORM_ID:Windows>:ole32>                   # these two: the Recycle Bin
    $<$<PLATFORM_ID:Windows>:shell32>)
