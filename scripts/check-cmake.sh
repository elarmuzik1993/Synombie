#!/usr/bin/env bash
# Target-based CMake check (docs/ARCHITECTURE.md, "CMake"): usage requirements travel on targets,
# never through directory-wide state. Reads our own CMake files only (vendored cmake/CPM.cmake
# excluded); needs no build. Run by verify.sh.
#
#   bash scripts/check-cmake.sh
#
# Fails on:
#   - directory-wide commands: include_directories, link_directories, link_libraries,
#     add_definitions, add_compile_definitions, add_compile_options, add_link_options,
#     and assignments to CMAKE_<LANG>_FLAGS* or CMAKE_INCLUDE_PATH
#   - a target_* command whose call carries no PUBLIC / PRIVATE / INTERFACE keyword
# Allowed exception: cmake/Sanitizers.cmake, which applies one sanitizer to the whole build on
# purpose (JUCE and the tests must be instrumented with the same flags).
set -u
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root" || exit 1
failed=0

files=$(git ls-files '*CMakeLists.txt' '*.cmake' 2>/dev/null | grep -v '^cmake/CPM\.cmake$')
[ -n "$files" ] || { echo "cmake: no CMake files found"; exit 1; }

# Join each command to one line (comments removed), then test it.
scan() {
    awk '
        { sub(/#.*/, "") }
        buf != "" { buf = buf " " $0; if ($0 ~ /\)/) { print FILENAME ":" start ": " buf; buf = "" } ; next }
        /^[ \t]*[A-Za-z_]+[ \t]*\(/ {
            if ($0 ~ /\)/) print FILENAME ":" FNR ": " $0
            else { buf = $0; start = FNR }
        }
    ' "$@"
}

for f in $files; do
    case $f in cmake/Sanitizers.cmake) continue ;; esac
    scan "$f"
done > "${TMPDIR:-/tmp}/synombie-cmake-cmds.$$"
cmds="${TMPDIR:-/tmp}/synombie-cmake-cmds.$$"
trap 'rm -f "$cmds"' EXIT

bad=$(grep -iE '^[^ ]+: *(include_directories|link_directories|link_libraries|add_definitions|add_compile_definitions|add_compile_options|add_link_options)[ \t]*\(' "$cmds")
bad="$bad$(grep -iE '^[^ ]+: *set[ \t]*\([ \t]*(CMAKE_[A-Z]+_FLAGS[A-Z_]*|CMAKE_INCLUDE_PATH)[ \t)]' "$cmds")"
if [ -n "$bad" ]; then
    echo "FAIL  directory-wide CMake state; attach it to a target with target_* instead"
    printf '%s\n' "$bad" | sed 's/^/      /'
    failed=1
fi

nokw=$(grep -iE '^[^ ]+: *target_(sources|include_directories|link_libraries|compile_definitions|compile_options|compile_features|link_options)[ \t]*\(' "$cmds" \
       | grep -vE '[ \t(](PUBLIC|PRIVATE|INTERFACE)[ \t)]')
if [ -n "$nokw" ]; then
    echo "FAIL  target_* call without PUBLIC, PRIVATE or INTERFACE"
    printf '%s\n' "$nokw" | sed 's/^/      /'
    failed=1
fi

[ "$failed" = 0 ] && echo "cmake: ok"
exit "$failed"
