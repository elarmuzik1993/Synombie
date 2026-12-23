cmake_minimum_required(VERSION 3.25)

# macOS: one minimum for every target, dependencies included. Set it before project(): on macOS,
# project() creates this cache entry itself (empty), and a set() after it changes nothing.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

include(cmake/PluginIdentity.cmake)
project(${SYNOMBIE_PLUGIN_TARGET} VERSION ${SYNOMBIE_PLUGIN_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# MSVC debug info inside the object files (/Z7), not a shared .pdb (/Zi): compiler caches such
# as sccache can store those objects. Release builds carry no debug info either way.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

option(SYNOMBIE_BUILD_TESTS "Build the Catch2 test executables" ON)
option(SYNOMBIE_BUILD_PLUGIN "Build the JUCE plugin targets" ON)
option(SYNOMBIE_LTO "Link-time optimisation for the plugin's Release builds (slow links)" OFF)
set(SYNOMBIE_SANITIZERS "" CACHE STRING
    "Sanitizers for the whole build: empty, 'address;undefined' or 'thread' (Clang/GCC only)")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Sanitizers)       # before any target, so dependencies are instrumented too
include(CompilerWarnings)
include(Dependencies)

# Production chain: dsp, schema -> patch -> render, providers -> agent -> net -> engine -> ui -> plugin. Nothing here links a test tool.
add_subdirectory(src/dsp)
add_subdirectory(src/ears)
add_subdirectory(src/schema)
add_subdirectory(src/patch)
add_subdirectory(src/render)
add_subdirectory(src/tools)
add_subdirectory(src/providers)
add_subdirectory(src/agent)
add_subdirectory(src/net)
add_subdirectory(src/storage)
add_subdirectory(src/engine)
if(SYNOMBIE_BUILD_PLUGIN)
    add_subdirectory(src/ui)
    add_subdirectory(src/plugin)
endif()

if(SYNOMBIE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
