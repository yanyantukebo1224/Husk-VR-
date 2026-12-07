#!/bin/sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
CXX="${CXX:-clang++}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT INT TERM
"$CXX" -std=c++17 -Wall -Wextra -Werror -pedantic -I"$ROOT/src/app/Husk/HuskVR" \
 "$ROOT/src/app/Husk/HuskVR/HuskVRSessionFrameLoop.cpp" \
 "$ROOT/tests/session_frame_loop_smoke.cpp" -o "$TMP/session_frame_loop_smoke"
"$TMP/session_frame_loop_smoke"
echo "Session lifecycle and frame-loop smoke tests passed."
