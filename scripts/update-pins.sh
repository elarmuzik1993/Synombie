#!/usr/bin/env bash
# Find newer releases of the pinned dependencies, and move a pin to its newest release.
#
#   bash scripts/update-pins.sh                list every pin as: <pin> <current> <newest>
#   bash scripts/update-pins.sh --outdated     the same, only pins with a newer release
#   bash scripts/update-pins.sh --apply <pin>  rewrite that pin to its newest release
#
# Pins: every CPMAddPackage in cmake/Dependencies.cmake (by lower-case NAME: juce, nlohmann_json, catch2),
# cpm (the vendored cmake/CPM.cmake), pluginval (scripts/pluginval.sh, checksums recomputed) and
# sccache (SCCACHE_VERSION in .github/workflows/ci.yml). GitHub Actions are Dependabot's
# (.github/dependabot.yml). "Newest" is the highest plain release tag (1.2.3 or v1.2.3).
# The weekly Pins workflow (.github/workflows/pins.yml) opens one PR per bump; run CI on it by
# hand before merging. Needs git, curl and perl; plain bash 3.2.
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"

deps=cmake/Dependencies.cmake
cpm=cmake/CPM.cmake
pluginval=scripts/pluginval.sh
ci=.github/workflows/ci.yml

die() { echo "update-pins: $*" >&2; exit 1; }

newest_tag() {    # repository URL
    git ls-remote --tags --refs "$1" | sed 's#.*refs/tags/##' \
        | grep -E '^v?[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -n 1
}

commit_of() {    # repository URL, tag: the commit it points to (annotated tags peeled)
    local refs
    refs=$(git ls-remote "$1" "refs/tags/$2" "refs/tags/$2^{}")
    printf '%s\n' "$refs" | awk '/\^\{\}$/ { print $1; found = 1 } END { if (!found) exit 1 }' \
        || printf '%s\n' "$refs" | awk 'NR == 1 { print $1 }'
}

sha256() {
    if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1
    else shasum -a 256 "$1" | cut -d' ' -f1; fi
}

# Every pin as: <pin> <repository URL> <current tag>
pins() {
    perl -0ne 'while (/CPMAddPackage\(\s*NAME\s+(\S+)\s+GIT_REPOSITORY\s+(\S+)\s+GIT_TAG\s+(\S+)/g)
               { print lc($1), " $2 $3\n" }' "$deps"
    echo "cpm https://github.com/cpm-cmake/CPM.cmake.git v$(sed -n 's/^set(EXTRACTED_CPM_VERSION \(.*\))$/\1/p' "$cpm")"
    echo "pluginval https://github.com/Tracktion/pluginval.git $(sed -n 's/^VERSION=//p' "$pluginval")"
    echo "sccache https://github.com/mozilla/sccache.git $(sed -n 's/^ *SCCACHE_VERSION: *\([^ ]*\).*/\1/p' "$ci")"
}

apply() {    # pin, repository URL, current tag, new tag
    local pin=$1 url=$2 old=$3 new=$4
    case $pin in
        cpm)
            local tmp
            tmp=$(mktemp -d)
            git clone -q --depth 1 --branch "$new" "$url" "$tmp/cpm" 2>/dev/null || die "cannot clone CPM $new"
            {
                echo "# CPM.cmake $new, vendored unchanged except this version line (the release build adds it)."
                echo "set(EXTRACTED_CPM_VERSION ${new#v})"
                echo
                cat "$tmp/cpm/cmake/CPM.cmake"
            } > "$cpm"
            rm -rf "$tmp" ;;
        pluginval)
            local tmp os sum
            tmp=$(mktemp -d)
            for os in Linux macOS Windows; do
                curl -fsSL -o "$tmp/$os.zip" \
                    "https://github.com/Tracktion/pluginval/releases/download/$new/pluginval_$os.zip" \
                    || die "pluginval $new has no pluginval_$os.zip"
                sum=$(sha256 "$tmp/$os.zip")
                OS=$os SUM=$sum perl -0pi -e 's/(os=$ENV{OS}\b[^\n]*\n\s*sum=)[0-9a-f]{64}/$1$ENV{SUM}/' "$pluginval"
                grep -q "$sum" "$pluginval" || die "could not write the $os checksum"
            done
            NEW=$new perl -pi -e 's/^VERSION=.*/VERSION=$ENV{NEW}/' "$pluginval"
            rm -rf "$tmp" ;;
        sccache)
            NEW=$new perl -pi -e 's/^( *SCCACHE_VERSION: *)\S+/$1$ENV{NEW}/' "$ci" ;;
        *)    # a CPMAddPackage in Dependencies.cmake; a commit comment after the tag is updated too
            local commit
            commit=$(commit_of "$url" "$new")
            [ -n "$commit" ] || die "cannot resolve $pin $new to a commit"
            URL=$url NEW=$new COMMIT=$commit perl -0pi -e '
                s{(GIT_REPOSITORY\s+\Q$ENV{URL}\E\s+GIT_TAG\s+)\S+([ \t]+#[ \t]*)[0-9a-f]{40}}{$1$ENV{NEW}$2$ENV{COMMIT}}
                    or s{(GIT_REPOSITORY\s+\Q$ENV{URL}\E\s+GIT_TAG\s+)\S+}{$1$ENV{NEW}};' "$deps"
            grep -Eq "GIT_TAG +$new( |\$)" "$deps" || die "could not write $pin $new to $deps" ;;
    esac
    echo "update-pins: $pin $old -> $new"
}

mode=${1:-}
case $mode in
    ""|--outdated)
        pins | while read -r pin url current; do
            [ -n "$current" ] || die "cannot read the current version of $pin"
            newest=$(newest_tag "$url")
            [ -n "$newest" ] || die "no release tags found for $pin ($url)"
            if [ "$mode" = "" ] || [ "$newest" != "$current" ]; then echo "$pin $current $newest"; fi
        done ;;
    --apply)
        want=${2:-}
        [ -n "$want" ] || die "usage: $0 --apply <pin>"
        line=$(pins | awk -v p="$want" '$1 == p')
        [ -n "$line" ] || die "unknown pin: $want (see: bash $0)"
        set -- $line
        newest=$(newest_tag "$2")
        [ -n "$newest" ] || die "no release tags found for $want"
        if [ "$newest" = "$3" ]; then echo "update-pins: $want is already at $newest"; exit 0; fi
        apply "$1" "$2" "$3" "$newest" ;;
    -h|--help) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//' ;;
    *) die "unknown option: $mode (see --help)" ;;
esac
