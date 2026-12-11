#!/usr/bin/env bash
# Validate a built plugin with Tracktion's pluginval, pinned to one release and checksum.
#
#   bash scripts/pluginval.sh <plugin path>     e.g. build/release/.../VST3/DSP\ Workspace\ Gain.vst3
#
# Downloads pluginval once into .cache/pluginval/ (git-ignored), verifies its SHA-256, then
# runs it at the strictness below. Plain bash 3.2, for macOS's /bin/bash. Works on Linux, macOS and Windows (Git Bash). On Linux
# without a display it runs under xvfb-run, so the editor tests run too.
set -euo pipefail

VERSION=v1.0.4
STRICTNESS=10

[ $# -eq 1 ] || { echo "usage: $0 <plugin path>" >&2; exit 2; }
plugin=$1
[ -e "$plugin" ] || { echo "no plugin at: $plugin" >&2; exit 2; }

case "$(uname -s)" in
    Linux)  os=Linux   exe=pluginval
            sum=c01c49d8063965c4c2dea8324468336768f5c9139e0b1caebde14c2400b55352 ;;
    Darwin) os=macOS   exe=pluginval.app/Contents/MacOS/pluginval
            sum=3c4c533bda0c5059eea3ddaea752d757ee2025041f0f47e6bcb0e87f6082b29f ;;
    MINGW*|MSYS*|CYGWIN*)
            os=Windows exe=pluginval.exe
            sum=c08e61ce3b96db41636f8ec7e76f4c7e2c13ebdac7fa1b5a1f52b4f32ec715ab ;;
    *) echo "unsupported OS: $(uname -s)" >&2; exit 2 ;;
esac

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
dir="$root/.cache/pluginval/$VERSION"
zip="$dir/pluginval_$os.zip"

sha256() {
    if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1
    else shasum -a 256 "$1" | cut -d' ' -f1; fi
}

if [ ! -x "$dir/$exe" ]; then
    mkdir -p "$dir"
    curl -fsSL -o "$zip" "https://github.com/Tracktion/pluginval/releases/download/$VERSION/pluginval_$os.zip"
    actual=$(sha256 "$zip")
    [ "$actual" = "$sum" ] || { echo "pluginval checksum mismatch: $actual" >&2; rm -f "$zip"; exit 1; }
    # unzip keeps the macOS app bundle's permissions; Python is the fallback (Windows runners).
    if command -v unzip >/dev/null; then unzip -q -o "$zip" -d "$dir"
    else python -m zipfile -e "$zip" "$dir" || python3 -m zipfile -e "$zip" "$dir"; fi
    chmod +x "$dir/$exe"
fi

args=(--strictness-level "$STRICTNESS" --validate-in-process --timeout-ms 300000
      --output-dir "$root/.cache/pluginval/logs" --validate "$plugin")

if [ "$os" = Linux ] && [ -z "${DISPLAY:-}" ] && command -v xvfb-run >/dev/null; then
    exec xvfb-run -a "$dir/$exe" "${args[@]}"
fi
exec "$dir/$exe" "${args[@]}"
