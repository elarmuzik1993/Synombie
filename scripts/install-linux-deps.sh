#!/usr/bin/env bash
# System packages a Linux build needs, for CI, cloud sessions and new machines alike. The list
# is JUCE's (docs/Linux Dependencies.md in the pinned JUCE) minus what this project turns off:
# WebKit, JACK, LADSPA and OpenGL. libcurl carries the chat's HTTPS calls. xvfb gives pluginval
# a display.
set -euo pipefail

packages=(
    build-essential cmake ninja-build pkg-config
    libasound2-dev
    libcurl4-openssl-dev
    libfreetype-dev libfontconfig1-dev
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev
    libxrandr-dev libxrender-dev libxi-dev
    xvfb
)

sudo=""
[ "$(id -u)" -eq 0 ] || sudo="sudo"
$sudo apt-get update -q
$sudo apt-get install -y -q --no-install-recommends "${packages[@]}"
