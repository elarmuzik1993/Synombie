#!/usr/bin/env bash
# Cloud session start: install the Linux build packages when any is missing. The first
# `bash scripts/verify.sh` then fetches JUCE and Catch2 (about a minute) and builds (~5 min).
set -u
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
command -v dpkg >/dev/null || exit 0
dpkg -s libxi-dev libasound2-dev ninja-build xvfb >/dev/null 2>&1 && exit 0
bash "$root/scripts/install-linux-deps.sh"
