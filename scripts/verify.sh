#!/usr/bin/env bash
# The one verification command for this repo. The same checks run locally, in cloud sessions
# and (spread over jobs and platforms) in .github/workflows/ci.yml.
#
#   bash scripts/verify.sh           format check, module boundary and CMake checks (and their
#                                    self-test of planted violations), configure,
#                                    build, all tests (C++ and the Python reference), pluginval
#                                    on the VST3
#   bash scripts/verify.sh --quick   SessionStart subset: rebuild and run the pure modules' unit
#                                    tests in an existing build/release/; no network, silent
#                                    when clean
#
# Exit 0 when everything passes, non-zero otherwise. Uses the `release` preset (CMakePresets.json),
# exactly as CI does: Ninja, build directory build/release/.
set -u

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build="$root/build/release"
export CPM_SOURCE_CACHE="${CPM_SOURCE_CACHE:-$root/.cache/cpm}"

if [ "${1:-}" = --quick ]; then
    if [ ! -f "$build/CMakeCache.txt" ]; then
        echo "verify --quick: no build/release/ yet, so nothing was checked; run: bash scripts/verify.sh"
        exit 0
    fi
    out=$(cd "$root" && cmake --build --preset release --target synombie_unit_tests 2>&1) \
        || { printf 'verify --quick: unit tests failed to build:\n%s\n' "$(printf '%s\n' "$out" | tail -n 20)"; exit 1; }
    out=$(cd "$root" && ctest --preset release -R '^unit: ' 2>&1) \
        || { printf 'verify --quick: unit tests failed:\n%s\n' "$(printf '%s\n' "$out" | tail -n 20)"; exit 1; }
    exit 0
fi

# The files as they are now, as one git tree hash: tracked and new ones, not ignored ones, and not
# the state note. A full pass is noted under it in the git folder, so the workflow plugin's merge
# gate, which works out the same hash for a commit, need not repeat it.
content() {
    local index hash
    index=$(mktemp "${TMPDIR:-/tmp}/verify-index.XXXXXX") || return 1
    hash=$(cd "$root" && cp "$(git rev-parse --git-path index)" "$index" && export GIT_INDEX_FILE="$index" &&
        git add -A && git rm -q --cached --ignore-unmatch .agents/STATE.md && git write-tree)
    rm -f "$index"
    [ -n "$hash" ] && echo "content:$hash"
}
before=$(content 2>/dev/null)

failed=0
step() {    # name, command...
    local name=$1; shift
    local log="$build/verify-$(echo "$name" | tr ' /' '--').log"
    mkdir -p "$build"
    if "$@" >"$log" 2>&1; then
        echo "PASS  $name"
    else
        echo "FAIL  $name (last lines of $log)"
        tail -n 30 "$log" | sed 's/^/      /'
        failed=1
    fi
}

# Presets resolve against the current directory, so run from the repo root.
cd "$root" || exit 1

# clang-format is pinned to one major version (scripts/format.sh); without it, say so and go on.
# Unformatted code fails verify, but the build and tests still run.
unformatted=0
bash "$root/scripts/format.sh" --check >/dev/null 2>&1
case $? in
    0) echo "PASS  format" ;;
    3) echo "SKIP  format (no clang-format $(sed -n 's/^MAJOR=//p' "$root/scripts/format.sh"); CI checks it)" ;;
    *) echo "FAIL  format"; bash "$root/scripts/format.sh" --check | sed 's/^/      /'; unformatted=1 ;;
esac
# Module boundaries and target-based CMake (docs/ARCHITECTURE.md): no build needed.
# Like the format check, a failure here fails verify but still lets the build and tests run.
step "boundaries" bash "$root/scripts/check-boundaries.sh"
step "cmake targets" bash "$root/scripts/check-cmake.sh"
step "rule checks self-test" bash "$root/scripts/test-checks.sh"
misplaced=$failed
failed=0
step "configure" cmake --preset release
[ "$failed" = 0 ] && step "build" cmake --build --preset release
[ "$failed" = 0 ] && step "tests" ctest --preset release
# The Python reference prototype: the behaviour the C++ ports must match (docs/design/TEST-PLAN.md).
# Its virtual environment lives in reference/.venv (git-ignored), made on the first run.
reference_tests() {
    local venv="$root/reference/.venv"
    if [ ! -x "$venv/bin/python" ] || ! cmp -s "$root/reference/requirements.txt" "$venv/requirements.txt"; then
        python3 -m venv "$venv" &&
            "$venv/bin/pip" install -q -r "$root/reference/requirements.txt" &&
            cp "$root/reference/requirements.txt" "$venv/requirements.txt" || return 1
    fi
    (cd "$root/reference" && "$venv/bin/python" -m pytest -q)
}
if command -v python3 >/dev/null 2>&1; then
    step "reference tests" reference_tests
else
    echo "SKIP  reference tests (no python3; CI runs them)"
fi
# The build writes the plugin's path to plugin-info.env (src/plugin/CMakeLists.txt).
vst3=$(sed -n 's/^PLUGIN_VST3=//p' "$build/plugin-info.env" 2>/dev/null)
[ "$failed" = 0 ] && step "pluginval VST3" bash "$root/scripts/pluginval.sh" "$vst3"

[ "$unformatted" = 0 ] || failed=1
[ "$misplaced" = 0 ] || failed=1
# Only if nothing was edited meanwhile: otherwise no one version of the files passed it all.
if [ "$failed" = 0 ] && [ -n "$before" ] && [ "$(content 2>/dev/null)" = "$before" ]; then
    echo "$before" >>"$(git rev-parse --git-common-dir)/workflow-verified"
fi
[ "$failed" = 0 ] && echo "verify: all checks passed" || echo "verify: FAILED"
exit "$failed"
