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

# code_in dir, extended regex: like grep_in, but on code only: comments and string and character
# literals are blanked first (line numbers kept), so prose and messages never match.
code_in() {
    local files
    files=$(sources "$1" | grep -vE '(CMakeLists\.txt|\.cmake)$')
    [ -n "$files" ] || return 0
    printf '%s\n' "$files" | xargs awk '
            FNR == 1 { inComment = 0 }
            {
                line = $0; out = ""
                gsub(/\\./, "", line)
                while (length(line) > 0) {
                    if (inComment) {
                        i = index(line, "*/")
                        if (i == 0) { line = ""; break }
                        line = substr(line, i + 2); inComment = 0; continue
                    }
                    if (match(line, /\/\*|\/\/|"|\047/) == 0) { out = out line; break }
                    out = out substr(line, 1, RSTART - 1)
                    tok = substr(line, RSTART, RLENGTH); line = substr(line, RSTART + RLENGTH)
                    if (tok == "//") break
                    if (tok == "/*") { inComment = 1; out = out " "; continue }
                    i = index(line, tok)
                    if (i == 0) { line = ""; break }
                    out = out tok tok; line = substr(line, i + 1)
                }
                print FILENAME ":" FNR ":" out
            }' | grep -E -e "$2"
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

# check_uses <module> <dir>: every synombie/<x>/ include, synombie::<x> link and synombie_<x>
# target named in <dir> is the module itself or in its May use list. Names that are not modules (synombie::test,
# synombie_set_warnings, synombie_unit_tests) are skipped.
check_uses() {
    local m=$1 dir=$2 bad
    bad=$(grep_in "$dir" '(include *[<"]synombie/[a-z0-9_]+/|synombie(::|_)[a-z0-9]+)' |
        awk -v m="$m" -v uses="$m $(uses_of "$m")" -v names="$(printf '%s\n' "$table" | cut -d' ' -f1 | tr '\n' ' ')" '
            BEGIN {
                n = split(uses, u, " "); for (i = 1; i <= n; i++) may[u[i]] = 1
                n = split(names, u, " "); for (i = 1; i <= n; i++) known[u[i]] = 1
            }
            {
                rest = $0
                while (match(rest, /synombie\/[a-z0-9_]+\/|synombie(::|_)[a-z0-9]+/)) {
                    used = substr(rest, RSTART, RLENGTH); rest = substr(rest, RSTART + RLENGTH)
                    sub(/^synombie(\/|::|_)/, "", used); sub(/\/$/, "", used)
                    if ((used in known) && !(used in may)) print $0 "   [" m " may not use " used "]"
                }
            }')
    [ -z "$bad" ] || fail "$dir: uses a module outside its May use list ($doc)" "$bad"
}

# Includes name a module's public header, never a path: no ../, no src/ (ARCHITECTURE.md, Names).
hits=$(grep_in src '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^>"]*/)?(\.\.|src)/')
[ -z "$hits" ] || fail "include through a path; use #include \"synombie/<module>/X.h\"" "$hits"

# What a pure module may not reach (ARCHITECTURE.md, "What no module may contain").
pureJuce='(include[[:space:]]*[<"][^>"]*[Jj][Uu][Cc][Ee]|juce::|JUCE_)'
pureSystem='include[[:space:]]*<(thread|fstream|filesystem|future|cstdio|stdio\.h|windows\.h|unistd\.h|dlfcn\.h|sys/|netinet/|arpa/|curl/|CoreFoundation/|AudioToolbox/)'
pureCalls='(std::(thread|jthread|async|this_thread|ifstream|ofstream|fstream)|[^a-z_](fopen|popen|getenv|system)[[:space:]]*\(|(system_clock|steady_clock|high_resolution_clock)::now)'
for dir in src/*/; do
    m=$(basename "$dir")
    [ -n "$(row "$m")" ] || continue
    check_uses "$m" "src/$m"
    if [ "$(kind_of "$m")" = pure ]; then
        hits=$(grep_in "src/$m" "$pureJuce")
        [ -z "$hits" ] || fail "src/$m is a pure module: no JUCE" "$hits"
        hits=$(grep_in "src/$m" "$pureSystem")
        [ -z "$hits" ] || fail "src/$m is a pure module: no threads, files, sockets or OS headers of its own (contracts instead)" "$hits"
        hits=$(code_in "src/$m" "$pureCalls")
        [ -z "$hits" ] || fail "src/$m is a pure module: no threads, files, environment or clock of its own (IClock and other contracts instead)" "$hits"
    fi
    # No mutable statics or thread_locals (ARCHITECTURE.md rule 4, AUDIO-THREAD.md R62). A static
    # member function or constant is fine; net's MCP server is the one exception, by design.
    if [ "$m" != net ]; then
        hits=$(code_in "src/$m" '^[^:]+:[0-9]+:[[:space:]]*((inline|static|thread_local)[[:space:]]+)*(static|thread_local)[[:space:]]' |
               grep -vE '^[^:]+:[0-9]+:[[:space:]]*(inline[[:space:]]+)?static[[:space:]]+(inline[[:space:]]+)?(constexpr|const[[:space:]])' |
               grep -vE '^[^:]+:[0-9]+:[^=]*\(' )
        [ -z "$hits" ] || fail "src/$m: no mutable statics or thread_locals; several instances share one process (R62)" "$hits"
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

# dsp: the audio thread's never list, as far as the text shows it (AUDIO-THREAD.md R01 to R08,
# R37). dsp memory lives in containers sized in prepare(); raw new and malloc, node-based and
# string containers, std::function and shared ownership are refused outright. A vector resized
# in process() is not caught here: the allocation counter (R90) and RealtimeSanitizer (R91) do.
dspNever='(include[[:space:]]*<(mutex|shared_mutex|condition_variable|semaphore|latch|barrier|iostream|cstdio|stdio\.h|random|string|sstream|functional|map|unordered_map|set|unordered_set|list|deque|regex|memory_resource)>'
dspNever="$dspNever"'|std::(mutex|recursive_mutex|lock_guard|unique_lock|scoped_lock|cout|cerr|clog|random_device|string|function|shared_ptr|make_shared|map|unordered_map|list|deque|atomic_flag)'
dspNever="$dspNever"'|[^a-z_.>](malloc|calloc|realloc|free|printf|fprintf|puts|rand|srand|abort|exit)[[:space:]]*\('
dspNever="$dspNever"'|[^a-z_]new[[:space:]]+[A-Za-z_:(]|[^a-z_]delete[[:space:]]*(\[|[A-Za-z_(*])|[^_]throw[ ;(]|[^a-z_]try[[:space:]]*\{)'
if [ -d src/dsp ]; then
    hits=$(code_in src/dsp "$dspNever")
    [ -z "$hits" ] || fail "src/dsp: nothing that allocates by hand, locks, does I/O, throws or uses global randomness (AUDIO-THREAD.md R01 to R08, R37)" "$hits"
fi

# processBlock (AUDIO-THREAD.md R39, R99): its body at most 60 lines, and none of the never list
# in it. String and character literals and comments are blanked before braces are counted.
# What processBlock calls is not followed here: RealtimeSanitizer (R91) covers that.
# A literal paren is [(], never \(: awk -v unescapes \( to ( in gawk (Git Bash) but not in mawk.
maxProcessBlockLines=60
blockNever='(DBG[[:space:]]*[(]|juce::Logger|Logger::|juce::String|std::string|std::vector|std::function|make_unique|make_shared|[^a-z_]new[[:space:]]+[A-Za-z_:(]|[^a-z_]delete[[:space:]]|[^_]throw[ ;(]|callAsync|triggerAsyncUpdate|sendChangeMessage|setValueNotifyingHost|beginChangeGesture|MessageManager|ScopedLock|CriticalSection|SpinLock|std::mutex|lock_guard|unique_lock|scoped_lock|ValueTree|juce::var|juce::File|juce::URL|Thread::sleep|sleep_for|getParameter[[:space:]]*[(]|getRawParameterValue|getParameterAsValue)'
while IFS= read -r -d '' file; do
    out=$(awk -v max="$maxProcessBlockLines" -v f="$file" -v never="$blockNever" '
        function strip(s) {
            gsub(/\\./, "", s)                     # escapes, so a \" does not end a literal
            gsub(/"[^"]*"/, "\"\"", s)             # string literals
            gsub(/\047[^\047]*\047/, "0", s)          # character literals
            sub(/\/\/.*$/, "", s)                  # line comments
            return s
        }
        /::processBlock[[:space:]]*\(|[^:a-zA-Z_]processBlock[[:space:]]*\(.*\)[^;]*$/ && !/;[[:space:]]*$/ && !start { start = FNR; depth = 0; open = 0 }
        start {
            line = strip($0)
            if (open && line ~ never) printf "NEVER %s:%d: %s\n", f, FNR, $0
            n = gsub(/[{]/, "{", line); depth += n; if (n) open = 1
            depth -= gsub(/[}]/, "}", line)
            if (open && depth <= 0) {
                if (FNR - start + 1 > max) printf "LONG %s:%d: processBlock is %d lines (max %d)\n", f, start, FNR - start + 1, max
                start = 0
            }
        }' "$file")
    long=$(printf '%s\n' "$out" | sed -n 's/^LONG //p')
    never=$(printf '%s\n' "$out" | sed -n 's/^NEVER //p')
    [ -z "$long" ] || fail "processBlock: keep it a thin orchestrator (AUDIO-THREAD.md R39)" "$long"
    [ -z "$never" ] || fail "processBlock: nothing from the never list (AUDIO-THREAD.md R01 to R06, R10)" "$never"
done < <(find src \( -name '*.cpp' -o -name '*.h' \) -print0 | xargs -0 grep -l processBlock --null)

# Test tools stay in tests/.
hits=$(grep_in src '(Catch2|include *[<"]catch2/|include *[<"](support|fakes)/|synombie_[a-z0-9_]*tests)')
[ -z "$hits" ] || fail "production code must not use test tools" "$hits"

[ "$failed" = 0 ] && echo "boundaries: ok"
exit "$failed"
