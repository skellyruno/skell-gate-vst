#!/usr/bin/env bash
# Build and render the actual plugin editor using pinned local source trees.
# Usage: quick4-offline.sh /path/to/JUCE /path/to/skellcore-vst-template [build-dir]
set -euo pipefail
plugin="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
  echo "Usage: $0 JUCE_DIR SKELLCORE_DIR [BUILD_DIR]" >&2
  exit 2
fi
juce="$(realpath "$1")"
core="$(realpath "$2")"
build="$(realpath -m "${3:-$plugin/build-quick4}")"
test -f "$juce/CMakeLists.txt" || { echo "Missing offline JUCE source" >&2; exit 2; }
test -f "$core/SkellCore/CMakeLists.txt" || { echo "Missing offline SkellCore source" >&2; exit 2; }
test -f "$plugin/CMakeLists.txt" || { echo "Missing plugin source" >&2; exit 2; }
cmake -S "$plugin" -B "$build" -G Ninja \
  -DJUCE_DIR="$juce" -DSKELLCORE_DIR="$core" \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
  -DCMAKE_BUILD_TYPE=Release -DSKELL_BUILD_UI_SMOKE=ON
cmake --build "$build" --target SkellGlitchUISmoke --parallel "${SKELL_JOBS:-2}"
binary="$build/SkellGlitchUISmoke_artefacts/Release/SkellGlitchUISmoke"
test -x "$binary" || { echo "Missing compiled editor smoke target: $binary" >&2; exit 3; }
cd "$build"
if [ -n "${DISPLAY:-}" ]; then
  "$binary"
elif command -v xvfb-run >/dev/null 2>&1; then
  xvfb-run -a "$binary"
else
  echo "Set DISPLAY or install Xvfb from the offline dependencies kit" >&2
  exit 4
fi
