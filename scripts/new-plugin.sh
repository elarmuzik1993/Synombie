#!/usr/bin/env bash
# Turn a fresh copy of the workshop template into a new plugin. Run once, in the new repo:
#
#   bash scripts/new-plugin.sh                        asks for anything not given
#   bash scripts/new-plugin.sh --name "Tape Sat" --code Tpst \
#       --company "Your Name" --manufacturer-code Ynme [--bundle-id com.yourname.tapesat] \
#       [--prefix tapesat] [--force]
#
# It writes the identity (cmake/PluginIdentity.cmake), renames the code prefix (dspws_ targets,
# dspws:: namespaces, DSPWS_ options, include/dspws/), removes the template-only parts (this
# script, its CI check, the README's template section) and starts a fresh STATE.md and roadmap.
# It changes files only; review with `git status`, run verify.sh, then commit.
# Works under macOS's /bin/bash 3.2 and Git Bash; edits use perl, which all three ship.
set -eu

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"

die() { echo "new-plugin: $*" >&2; exit 1; }

name='' code='' company='' manufacturer='' bundle='' prefix='' force=0
while [ $# -gt 0 ]; do
    case $1 in
        --name) name=${2-}; shift 2 ;;
        --code) code=${2-}; shift 2 ;;
        --company) company=${2-}; shift 2 ;;
        --manufacturer-code) manufacturer=${2-}; shift 2 ;;
        --bundle-id) bundle=${2-}; shift 2 ;;
        --prefix) prefix=${2-}; shift 2 ;;
        --force) force=1; shift ;;
        -h|--help) sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown option: $1 (see --help)" ;;
    esac
done

identity=cmake/PluginIdentity.cmake
[ -f "$identity" ] || die "no $identity here; run this in a copy of the template"
grep -q '>>> template-only' README.md 2>/dev/null || die "this copy was already set up; edit $identity by hand"
git rev-parse --git-dir >/dev/null 2>&1 || die "not a git repository"
if [ "$force" = 0 ] && [ -n "$(git status --porcelain)" ]; then
    die "uncommitted changes; commit or stash them first (or pass --force)"
fi

# Current values, offered as defaults when asking.
current() { sed -n "s/^set([A-Z_]*_PLUGIN_$1 *\"\{0,1\}\([^\")]*\)\"\{0,1\}).*/\1/p" "$identity"; }

ask() {    # variable, prompt, default
    local value
    [ -t 0 ] || die "missing --$(echo "$1" | tr '_' '-') (no terminal to ask on)"
    printf '%s' "$2${3:+ [$3]}: " >&2
    read -r value
    printf '%s' "${value:-$3}"
}

[ -n "$name" ] || name=$(ask name "Plugin name, as hosts show it (e.g. Tape Sat)" "")
[ -n "$code" ] || code=$(ask code "Plugin code: 4 characters, exactly one upper case, unique per plugin (e.g. Tpst)" "")
[ -n "$company" ] || company=$(ask company "Company name" "$(current COMPANY_NAME)")
[ -n "$manufacturer" ] || manufacturer=$(ask manufacturer_code \
    "Manufacturer code: 4 characters, first upper case, same for all your plugins" "$(current MANUFACTURER_CODE)")

# Derived names: "Tape Sat" -> target TapeSat, prefix tapesat, bundle ID com.<company>.tapesat.
target=$(printf '%s' "$name" | perl -pe 's/[^A-Za-z0-9]+/ /g; s/(\w+)/\u$1/g; s/ //g')
lower() { printf '%s' "$1" | tr '[:upper:]' '[:lower:]'; }
[ -n "$prefix" ] || prefix=$(lower "$target")
if [ -z "$bundle" ]; then
    bundle="com.$(lower "$company" | tr -cd 'a-z0-9').$(lower "$target")"
    [ -t 0 ] && bundle=$(ask bundle_id "Bundle ID" "$bundle")
fi
upper=$(printf '%s' "$prefix" | tr '[:lower:]' '[:upper:]')

# Checks: JUCE and Apple's rules for codes, and names that work as C++ and CMake identifiers.
[ -n "$name" ] || die "the plugin name is empty"
case $name in *[\"\\]*) die "the plugin name cannot contain quotes or backslashes" ;; esac
case $company in *[\"\\]*) die "the company name cannot contain quotes or backslashes" ;; esac
printf '%s' "$target" | grep -Eq '^[A-Za-z][A-Za-z0-9]*$' || die "the name must start with a letter: $name"
printf '%s' "$code" | grep -Eq '^[A-Za-z0-9]{4}$' || die "plugin code must be 4 letters or digits: $code"
[ "$(printf '%s' "$code" | tr -cd 'A-Z' | wc -c | tr -d ' ')" = 1 ] \
    || die "plugin code needs exactly one upper-case letter (AU rule): $code"
printf '%s' "$manufacturer" | grep -Eq '^[A-Z][A-Za-z0-9]{3}$' \
    || die "manufacturer code must be 4 letters or digits, the first upper case: $manufacturer"
printf '%s' "$bundle" | grep -Eq '^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$' || die "bad bundle ID: $bundle"
printf '%s' "$prefix" | grep -Eq '^[a-z][a-z0-9]*$' || die "prefix must be lower-case letters and digits: $prefix"

echo "new-plugin: $name (target $target, prefix ${prefix}_/${prefix}::/${upper}_, code $code," \
     "manufacturer $manufacturer, bundle $bundle)"

# 1. The code prefix, in file contents and in the include directories.
if [ "$prefix" != dspws ]; then
    git grep -lI -e dspws -e DSPWS -- . ':!scripts/new-plugin.sh' | while IFS= read -r file; do
        P=$prefix U=$upper perl -pi -e 's/dspws/$ENV{P}/g; s/DSPWS/$ENV{U}/g' "$file"
    done
    for dir in src/*/include/dspws; do
        [ -d "$dir" ] && git mv "$dir" "$(dirname "$dir")/$prefix"
    done
fi

# 2. The identity.
N=$name T=$target C=$company B=$bundle M=$manufacturer K=$code perl -pi -e '
    s/^(set\(\w+_PLUGIN_TARGET\s+)\S+\)/$1$ENV{T})/;
    s/^(set\(\w+_PLUGIN_PRODUCT_NAME\s+)"[^"]*"\)/$1"$ENV{N}")/;
    s/^(set\(\w+_PLUGIN_VERSION\s+)\S+\)/${1}0.1.0)/;
    s/^(set\(\w+_PLUGIN_COMPANY_NAME\s+)"[^"]*"\)/$1"$ENV{C}")/;
    s/^(set\(\w+_PLUGIN_BUNDLE_ID\s+)\S+\)/$1$ENV{B})/;
    s/^(set\(\w+_PLUGIN_MANUFACTURER_CODE\s+)\w+\)/$1$ENV{M})/;
    s/^(set\(\w+_PLUGIN_CODE\s+)\w+\)/$1$ENV{K})/;
' "$identity"

# 3. Template-only parts: blocks between ">>> template-only" and "<<< template-only" lines.
git grep -l '>>> template-only' -- . ':!scripts/new-plugin.sh' | while IFS= read -r file; do
    perl -ni -e 'print unless />>> template-only/ .. /<<< template-only/' "$file"
done

# 4. Fresh project notes: a STATE.md for this plugin, and a roadmap that keeps only the menu.
repo=$(basename "$root")
N=$name R=$repo perl -pi -e 's/^# dsp-workspace$/# $ENV{N}/; s/^# AGENTS\.md: dsp-workspace$/# AGENTS.md: $ENV{R}/' \
    README.md AGENTS.md
menu=$(perl -ne 'print if /<!-- menu:start -->/ .. /<!-- menu:end -->/' docs/ROADMAP.md \
       | grep -v '<!-- menu:')
cat > docs/ROADMAP.md <<EOF
# Roadmap: $name

Started from the plugin workshop template. Work through \`docs/NEW-PLUGIN.md\` first, then plan
the plugin's own milestones here.

## Milestones

- [ ] Template checklist (\`docs/NEW-PLUGIN.md\`) done; CI green with the identity of $name
- [ ] First version of the sound, with unit tests and a reference render

$menu
EOF
cat > .agents/STATE.md <<EOF
# State

_Updated $(date +%Y-%m-%d)_

## Now
- $name, just created from the plugin workshop template: smoothed-gain example still in
  place; identity in \`cmake/PluginIdentity.cmake\` (code $code, manufacturer $manufacturer).

## Next
1. Work through \`docs/NEW-PLUGIN.md\`: verify, commit, push, then replace the example.

## Decisions
- Started from the workshop template; improvements any plugin would want go back to it.

## Known issues
- None yet.
EOF

# 5. A longer or shorter prefix can move line breaks and include order: reformat, if the pinned
#    clang-format is here (scripts/format.sh); otherwise CI's format check reports it.
status=0
bash scripts/format.sh || status=$?
case $status in
    0) ;;
    3) echo "new-plugin: no pinned clang-format here; run bash scripts/format.sh where it is" ;;
    *) die "scripts/format.sh failed" ;;
esac

# 6. This script's job is done: a second run would overwrite the notes above.
git rm -q scripts/new-plugin.sh

cat <<EOF

new-plugin: done. Next:
  git status                     review what changed
  bash scripts/verify.sh         build, test and validate $name
  git add -A && git commit -m "Start $name from the plugin template"
Then follow docs/NEW-PLUGIN.md.
EOF
