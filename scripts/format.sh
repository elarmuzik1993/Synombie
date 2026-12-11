#!/usr/bin/env bash
# Format our C++ (src/, tests/) with clang-format and the repo's .clang-format (JUCE style).
#
#   bash scripts/format.sh           rewrite files in place
#   bash scripts/format.sh --check   change nothing; list unformatted files, exit 1 if any
#
# clang-format is pinned to one major version, because each major version formats a little
# differently. The script uses clang-format-<major>, or a clang-format of that major version;
# CI's format job installs it. Without one it exits 3, which verify.sh reports as skipped.
# Upgrading: change MAJOR, run the script, review and commit the reformat in one commit.
# Plain bash 3.2, for macOS's /bin/bash.
set -euo pipefail

MAJOR=18

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"

check=0
case "${1:-}" in
    --check) check=1 ;;
    "") ;;
    *) echo "usage: $0 [--check]" >&2; exit 2 ;;
esac

tool=''
for candidate in "clang-format-$MAJOR" clang-format; do
    if command -v "$candidate" >/dev/null \
        && "$candidate" --version | grep -Eq "version $MAJOR\."; then
        tool=$candidate
        break
    fi
done
if [ -z "$tool" ]; then
    echo "format: no clang-format $MAJOR found (Ubuntu: apt install clang-format-$MAJOR)" >&2
    exit 3
fi

files=()
while IFS= read -r file; do files+=("$file"); done \
    < <(git ls-files -- 'src/*.cpp' 'src/*.h' 'tests/*.cpp' 'tests/*.h')
[ ${#files[@]} -gt 0 ] || { echo "format: no files" >&2; exit 2; }

if [ "$check" = 0 ]; then
    "$tool" -i --style=file "${files[@]}"
    exit 0
fi

unformatted=0
for file in "${files[@]}"; do
    if ! "$tool" --style=file --dry-run -Werror "$file" >/dev/null 2>&1; then
        echo "not formatted: $file"
        unformatted=1
    fi
done
[ "$unformatted" = 0 ] || echo "format: run bash scripts/format.sh, then commit"
exit "$unformatted"
