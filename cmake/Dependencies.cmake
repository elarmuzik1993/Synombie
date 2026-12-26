# Every third-party dependency and its pinned version, in one place. pluginval is the only
# exception: it is a CI tool, pinned with its checksums in scripts/pluginval.sh.
#
# Sources come from `git clone` of an exact tag (GIT_SHALLOW). Tarball downloads are avoided on
# purpose: cloud sessions can clone public repos but are refused codeload archive URLs.
# Clones are shared by every build directory (one per preset) through CPM_SOURCE_CACHE, which
# defaults to .cache/cpm/ in the repo; an environment variable or -D value overrides it.
#
# All are SYSTEM: their headers are included as system headers (-isystem, /external:I), so our
# warnings, which are errors, never fire inside them (cmake/CompilerWarnings.cmake).
#
# Upgrading: change the tag here, run `bash scripts/verify.sh`, and record it in .agents/STATE.md.

if(NOT DEFINED CPM_SOURCE_CACHE AND NOT DEFINED ENV{CPM_SOURCE_CACHE})
    set(CPM_SOURCE_CACHE "${PROJECT_SOURCE_DIR}/.cache/cpm" CACHE PATH "Shared dependency clones")
endif()
include(CPM)

# JUCE 9 (AGPLv3 or commercial JUCE licence). Production dependency of engine/ui/plugin only.
CPMAddPackage(
    NAME JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7              # ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a
    GIT_SHALLOW TRUE
    SYSTEM TRUE
    OPTIONS "JUCE_BUILD_EXAMPLES OFF" "JUCE_BUILD_EXTRAS OFF")

# nlohmann/json (MIT). The one JSON library every module shares (docs/ARCHITECTURE.md, "JSON"):
# pure modules cannot use juce::JSON, and a value never changes representation between modules.
CPMAddPackage(
    NAME nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0            # 65ee68451d8eb2b5f3a30b410476ab83deb3289b
    GIT_SHALLOW TRUE
    SYSTEM TRUE
    OPTIONS "JSON_BuildTests OFF" "JSON_Install OFF")

# Catch2 v3 (BSL-1.0). Test-only: linked by tests/ and nothing else.
if(SYNOMBIE_BUILD_TESTS)
    CPMAddPackage(
        NAME Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.16.1
        GIT_SHALLOW TRUE
        SYSTEM TRUE
        OPTIONS "CATCH_INSTALL_DOCS OFF" "CATCH_INSTALL_EXTRAS OFF")
    list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")
endif()
