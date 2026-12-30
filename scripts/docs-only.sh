#!/usr/bin/env bash
# Reads changed files, one per line, and succeeds only when all of them are documents that no build
# or test reads. CI then skips its builds and tests (.github/workflows/ci.yml); the format and
# boundaries job still runs, and it checks docs/ARCHITECTURE.md. Anything unknown counts as code,
# and so does an empty list. Its cases are in scripts/test-checks.sh.
#
#   git diff --name-only --no-renames main...HEAD | bash scripts/docs-only.sh
set -u
seen=0
while IFS= read -r file || [ -n "$file" ]; do
    seen=1
    case "$file" in
        docs/* | .agents/STATE.md | reference/README.md) ;;
        */*) exit 1 ;;
        *.md) ;;
        *) exit 1 ;;
    esac
done
[ "$seen" = 1 ]
