#!/usr/bin/env bash
# Self-test of the rule checks (docs/ARCHITECTURE.md, "Checks grow with the rules"): copies the
# checked parts of the repo to a temporary folder, plants one violation at a time and expects
# scripts/check-boundaries.sh or scripts/check-cmake.sh to refuse it. The clean copy must pass.
# Needs no build; run by verify.sh. A new rule in a check gets a case here, in the same commit.
# The cases are shared out over a few workers, each with a copy of its own.
#
#   bash scripts/test-checks.sh
set -u
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/synombie-checks.XXXXXX")
trap 'rm -rf "$work"' EXIT
failed=0
cases=0
ran=0

workers=4
worker=0    # which of them this process is; 0 until the workers start

# One copy, made once; each case starts from its committed state (check-cmake.sh reads git ls-files).
mkdir -p "$work/clean"
(cd "$root" && tar cf - docs/ARCHITECTURE.md scripts src tests/unit tests/CMakeLists.txt cmake CMakeLists.txt) |
    (cd "$work/clean" && tar xf -)
git -C "$work/clean" init -q &&
    git -C "$work/clean" add -A &&
    git -C "$work/clean" -c user.name=check -c user.email=check@localhost commit -qm clean ||
    { echo "FAIL  could not set up the copy in $work"; exit 1; }
repo="$work/clean"
fresh() {
    git -C "$repo" reset -q --hard && git -C "$repo" clean -qfdx
}

# mine: counts the case, and says whether this worker is the one to run it.
mine() {
    cases=$((cases + 1))
    [ $((cases % workers + 1)) = "$worker" ] || return 1
    ran=$((ran + 1))
}

checks_pass() {
    (cd "$repo" && git add -A >/dev/null 2>&1 &&
        bash scripts/check-boundaries.sh >/dev/null 2>&1 && bash scripts/check-cmake.sh >/dev/null 2>&1)
}

# plant <what> <file> <text>: append <text> to <file> (made if missing) and expect a failure.
plant() {
    mine || return 0
    fresh
    mkdir -p "$repo/$(dirname "$2")"
    printf '%s\n' "$3" >>"$repo/$2"
    if checks_pass; then
        echo "FAIL  not caught: $1 ($2)"
        failed=1
    fi
}

# into_process_block <what> <code>: put <code> at the top of SynthProcessor::processBlock.
into_process_block() {
    mine || return 0
    fresh
    local f="$repo/src/engine/SynthProcessor.cpp"
    # The code goes through the environment, not -v: BSD awk (macOS) refuses a newline in a -v
    # value, and every awk unescapes one.
    code="$2" awk '{ print } /::processBlock[[:space:]]*\(/ { want = 1 } want && /^\{/ { print ENVIRON["code"]; want = 0 }' \
        "$f" >"$f.new" && mv "$f.new" "$f"
    if checks_pass; then
        echo "FAIL  not caught: $1 (processBlock)"
        failed=1
    fi
}

fresh
checks_pass || { echo "FAIL  the clean repo does not pass its own checks"; exit 1; }

dsp=src/dsp/Gain.cpp
all_cases() {
# Module boundaries.
plant "unlisted module folder" src/foo/Foo.cpp 'int foo;'
plant "pure module includes a module outside May use" src/dsp/Gain.cpp '#include "synombie/engine/SynthProcessor.h"'
plant "ui includes dsp" src/ui/SynthEditor.cpp '#include "synombie/dsp/Gain.h"'
plant "include through ../" $dsp '#include "../engine/include/synombie/engine/Parameters.h"'
plant "include through src/" src/ui/SynthEditor.cpp '#include "src/engine/include/synombie/engine/Parameters.h"'
plant "CMake link by target name, no ::" src/dsp/CMakeLists.txt 'target_link_libraries(synombie_dsp PUBLIC synombie_engine)'
plant "CMake link by alias" src/dsp/CMakeLists.txt 'target_link_libraries(synombie_dsp PUBLIC synombie::ui)'
plant "unit test of a JUCE module" tests/unit/engine/EngineTests.cpp 'int x;'
plant "unit test outside a module folder" tests/unit/LooseTests.cpp 'int x;'
plant "production code uses test support" src/plugin/PluginEntry.cpp '#include "support/Signals.h"'
plant "production code uses Catch2" src/engine/SynthProcessor.cpp '#include <catch2/catch_test_macros.hpp>'
# Pure modules.
plant "JuceHeader.h in a pure module" $dsp '#include <JuceHeader.h>'
plant "juce_core in a pure module" src/schema/Schema.cpp '#include <juce_core/juce_core.h>'
plant "juce:: in a pure module" $dsp 'juce::String name;'
plant "<thread> in a pure module" $dsp '#include <thread>'
plant "<fstream> in a pure header" src/dsp/include/synombie/dsp/Gain.h '#include <fstream>'
plant "<cstdio> in a pure module" src/schema/Schema.cpp '#include <cstdio>'
plant "curl in a pure module" src/schema/Schema.cpp '#include <curl/curl.h>'
plant "fopen in a pure module" src/schema/Schema.cpp 'void f() { fopen ("a", "r"); }'
plant "getenv in a pure module" src/schema/Schema.cpp 'void f() { getenv ("HOME"); }'
plant "sleep_for in a pure module" src/schema/Schema.cpp 'void f() { std::this_thread::sleep_for (t); }'
plant "a clock of its own in a pure module" src/schema/Schema.cpp 'auto t = std::chrono::steady_clock::now();'
plant "mutable static" $dsp 'static int counter = 0;'
plant "mutable static member" src/dsp/include/synombie/dsp/Gain.h 'struct S
{
    static float shared;
};'
plant "thread_local" $dsp 'thread_local int scratch;'
# dsp never list (AUDIO-THREAD.md R01 to R08, R37).
plant "new in dsp" $dsp 'void f() { auto* p = new float[4]; }'
plant "delete in dsp" $dsp 'void f (float* p) { delete[] p; }'
plant "malloc in dsp" $dsp 'void f() { malloc (4); }'
plant "std::free in dsp" $dsp 'void f (void* p) { std::free (p); }'
plant "std::string in dsp" $dsp 'std::string label;'
plant "std::function in dsp" $dsp 'std::function<void()> callback;'
plant "shared_ptr in dsp" $dsp 'std::shared_ptr<float> table;'
plant "std::map in dsp" $dsp '#include <map>'
plant "printf in dsp" $dsp 'void f() { printf ("x"); }'
plant "a lock in dsp" $dsp '#include <mutex>'
plant "lock_guard in dsp" $dsp 'void f() { std::lock_guard<int> g (x); }'
plant "a spin lock in dsp" $dsp 'std::atomic_flag busy;'
plant "throw in dsp" $dsp 'void f() { throw 1; }'
plant "try in dsp" $dsp 'void f() { try { g(); } catch (...) {} }'
plant "global randomness in dsp" $dsp 'int f() { return rand(); }'
plant "random_device in dsp" $dsp 'std::random_device seed;'
# processBlock (R39, R99).
into_process_block "DBG" '    DBG ("block");'
into_process_block "juce::String" '    juce::String name ("x");'
into_process_block "std::vector" '    std::vector<float> scratch (64);'
into_process_block "new" '    auto* p = new float[64];'
into_process_block "callAsync" '    juce::MessageManager::callAsync ([] {});'
into_process_block "setValueNotifyingHost" '    state.getParameter ("x")->setValueNotifyingHost (0.5f);'
into_process_block "a lock" '    const juce::ScopedLock sl (lock);'
into_process_block "a parameter lookup by id" '    auto* v = state.getRawParameterValue ("master.volume_db");'
into_process_block "over 60 lines" "$(for _ in $(seq 61); do printf '    buffer.clear();\n'; done)"
into_process_block "over 60 lines, braces hidden in a string" "    const char* braces = \"}}}}\";
$(for _ in $(seq 61); do printf '    buffer.clear();\n'; done)"
# Target-based CMake.
plant "directory-wide include_directories" CMakeLists.txt 'include_directories(foo)'
plant "directory-wide compile options" src/dsp/CMakeLists.txt 'add_compile_options(-O3)'
plant "CMAKE_CXX_FLAGS assignment" src/dsp/CMakeLists.txt 'set(CMAKE_CXX_FLAGS "-O3")'
plant "target_* without visibility" src/dsp/CMakeLists.txt 'target_link_libraries(synombie_dsp m)'
}

for worker in $(seq "$workers"); do
    (
        repo="$work/$worker"
        cp -R "$work/clean" "$repo" || exit 1
        all_cases
        echo "$cases $ran $failed" >"$work/$worker.done"
    ) >"$work/$worker.log" 2>&1 &
done
wait

# Every worker must have finished, and together they must have run every case.
total=0
for worker in $(seq "$workers"); do
    cat "$work/$worker.log"
    if read -r cases ran bad 2>/dev/null <"$work/$worker.done"; then
        total=$((total + ran))
        [ "$bad" = 0 ] || failed=1
    else
        echo "FAIL  worker $worker did not finish"
        failed=1
    fi
done
[ "$total" = "$cases" ] && [ "$total" -gt 0 ] || { echo "FAIL  ran $total of $cases cases"; failed=1; }

# scripts/docs-only.sh: which changes let CI skip its builds. kind <docs|code> <file>...
kind() {
    local want=$1 got=code; shift
    printf '%s\n' "$@" | bash "$root/scripts/docs-only.sh" && got=docs
    [ "$got" = "$want" ] || { echo "FAIL  docs-only.sh says $got, not $want: $*"; failed=1; }
}
kind docs docs/plans/a.md docs/design/img/a.png .agents/STATE.md README.md reference/README.md
kind code docs/ROADMAP.md src/dsp/Gain.cpp
kind code src/dsp/Gain.cpp docs/ROADMAP.md
kind code .agents/bootstrap.sh
kind code .github/workflows/ci.yml
kind code CMakeLists.txt
kind code src/agent/guide.md
kind code tests/fixtures/README.md
kind code ""

if [ "$failed" = 0 ]; then
    echo "checks: ok ($cases planted violations caught)"
fi
exit "$failed"
