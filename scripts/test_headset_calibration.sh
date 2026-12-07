#!/bin/sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
CXX="${CXX:-clang++}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT INT TERM
"$CXX" -std=c++17 -Wall -Wextra -Werror -pedantic \
  -I"$ROOT/src/app/Husk/HuskVR" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRHeadsetCalibration.cpp" \
  "$ROOT/tests/headset_calibration_smoke.cpp" \
  -o "$TMP/headset_calibration_smoke"
"$TMP/headset_calibration_smoke"
echo "Headset calibration and stereo view smoke tests passed."
