#!/usr/bin/env bash
# Module boundary check (docs/ARCHITECTURE.md): fails when a module reaches where it must not.
# Reads the module table in docs/ARCHITECTURE.md (between the modules:start and modules:end
# markers), then greps includes and CMake links under src/ and tests/unit/. Needs no build.
# Run by verify.sh.
#
#   bash scripts/check-boundaries.sh
set -u
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root" || exit 1
failed=0
doc=docs/ARCHITECTURE.md

fail() {    # why, hits
    echo "FAIL  $1"
    printf '%s\n' "$2" | sed 's/^/      /'
    failed=1
}

# The table: one line per module, "name kind used1 used2 ...".
table=$(awk '/<!-- modules:start -->/ { on = 1; next } /<!-- modules:end -->/ { on = 0 } on' "$doc" |
    awk -F'|' 'NF > 4 && $2 ~ /`/ {
        name = $2; gsub(/[ `]/, "", name)
        kind = $3; gsub(/[ `]/, "", kind)
        uses = $4; gsub(/[`,]/, " ", uses); gsub(/^ +| +$/, "", uses); if (uses == "-") uses = ""
        print name, kind, uses
    }')
[ -n "$table" ] || { echo "FAIL  no module table in $doc"; exit 1; }
row() { printf '%s\n' "$table" | awk -v m="$1" '$1 == m'; }
kind_of() { row "$1" | awk '{ print $2 }'; }
uses_of() { row "$1" | cut -d' ' -f3-; }

sources() {    # dir: our C++ and CMake files under it
    find "$1" \( -name '*.h' -o -name '*.hpp' -o -name '*.cpp' -o -name '*.mm' \
                 -o -name CMakeLists.txt -o -name '*.cmake' \) -type f 2>/dev/null
}
grep_in() {    # dir, extended regex
    local files
    files=$(sources "$1")
    [ -n "$files" ] || return 0
    printf '%s\n' "$files" | xargs grep -nE -e "$2" 2>/dev/null
}

# Every module folder has a row; a row's kind is pure or juce.
for dir in src/*/; do
    m=$(basename "$dir")
    k=$(kind_of "$m")
    case $k in
        pure | juce) ;;
        "") fail "src/$m has no row in $doc's module table; add it first" "src/$m/" ;;
        *) fail "module $m: kind must be pure or juce, not '$k'" "$doc" ;;
    esac
done

# allowed <module> <used>: is <used> the module itself or in its May use list?
allowed() {
    [ "$1" = "$2" ] && return 0
    case " $(uses_of "$1") " in *" $2 "*) return 0 ;; esac
    return 1
}

# check_uses <module> <dir>: every synombie/<x>/ include and synombie::<x> link in <dir> is allowed.
check_uses() {
    local m=$1 dir=$2 hits bad="" line used
    hits=$(grep_in "$dir" '(include *[<"]synombie/[a-z0-9_]+/|synombie::[a-z0-9_]+)')
    while IFS= read -r line; do
        [ -n "$line" ] || continue
        for used in $(printf '%s\n' "$line" | grep -oE '(synombie/[a-z0-9_]+/|synombie::[a-z0-9_]+)' |
                      sed -E 's#synombie(/|::)##; s#/$##' | sort -u); do
            [ -n "$(row "$used")" ] || continue    # a namespace, not a module (synombie::test)
            allowed "$m" "$used" || bad="$bad$line   [$m may not use $used]"$'\n'
        done
    done <<<"$hits"
    [ -z "$bad" ] || fail "$dir: uses a module outside its May use list ($doc)" "${bad%$'\n'}"
}

for dir in src/*/; do
    m=$(basename "$dir")
    [ -n "$(row "$m")" ] || continue
    check_uses "$m" "src/$m"
    if [ "$(kind_of "$m")" = pure ]; then
        hits=$(grep_in "src/$m" '(include *[<"]juce_|juce::|JUCE_)')
        [ -z "$hits" ] || fail "src/$m is a pure module: no JUCE" "$hits"
        hits=$(grep_in "src/$m" 'include *<(thread|fstream|filesystem|future)>')
        [ -z "$hits" ] || fail "src/$m is a pure module: no threads or files of its own (contracts instead)" "$hits"
    fi
done

# Unit tests of a pure module use only what the module may use (and test tools).
for dir in tests/unit/*/; do
    [ -d "$dir" ] || continue
    m=$(basename "$dir")
    if [ "$(kind_of "$m")" != pure ]; then
        fail "tests/unit/$m: unit tests are for pure modules in $doc's table" "$dir"
        continue
    fi
    check_uses "$m" "tests/unit/$m"
    hits=$(grep_in "tests/unit/$m" '(include *[<"]juce_|juce::)')
    [ -z "$hits" ] || fail "tests/unit/$m: unit tests need no JUCE" "$hits"
done
loose=$(find tests/unit -maxdepth 1 -type f -name '*.cpp' 2>/dev/null)
[ -z "$loose" ] || fail "unit tests live in tests/unit/<module>/" "$loose"

# dsp: the audio thread's never list, as far as includes show it (AUDIO-THREAD.md R01 to R06).
if [ -d src/dsp ]; then
    hits=$(grep_in src/dsp '(include *<(mutex|shared_mutex|condition_variable|iostream|cstdio|random)>|std::(mutex|cout|cerr|random_device)|[^_]throw[ ;(])')
    [ -z "$hits" ] || fail "src/dsp: nothing that locks, does I/O or throws (AUDIO-THREAD.md R01 to R06)" "$hits"
fi

# Thin processBlock (AUDIO-THREAD.md R39): at most 60 lines; stage code moves to dsp.
maxProcessBlockLines=60
while IFS= read -r -d '' file; do
    long=$(awk -v max="$maxProcessBlockLines" -v f="$file" '
        /::processBlock[[:space:]]*\(/ && !/;[[:space:]]*$/ { start = FNR; depth = 0; open = 0 }
        start {
            line = $0
            gsub(/\/\/.*$/, "", line)
            n = gsub(/[{]/, "{", line); depth += n; if (n) open = 1
            depth -= gsub(/[}]/, "}", line)
            if (open && depth <= 0) {
                if (FNR - start + 1 > max) printf "%s:%d: processBlock is %d lines (max %d)\n", f, start, FNR - start + 1, max
                start = 0
            }
        }' "$file")
    [ -z "$long" ] || fail "processBlock: keep it a thin orchestrator (AUDIO-THREAD.md R39)" "$long"
done < <(find src -name '*.cpp' -print0)

# Test tools stay in tests/.
hits=$(grep_in src '(Catch2|include *[<"]catch2/|include *[<"](support|fakes)/|synombie_[a-z0-9_]*tests)')
[ -z "$hits" ] || fail "production code must not use test tools" "$hits"

[ "$failed" = 0 ] && echo "boundaries: ok"
exit "$failed"
