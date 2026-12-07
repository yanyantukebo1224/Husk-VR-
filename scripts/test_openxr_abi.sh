#!/bin/sh
# Host-side smoke test for Husk's pinned Khronos OpenXR runtime ABI and core dispatch.
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
CXX="${CXX:-clang++}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT INT TERM

"$CXX" -std=c++17 -Wall -Wextra -Werror -pthread \
  -I"$ROOT/src/app/Husk/HuskVR" \
  "$ROOT/src/app/Husk/HuskVR/HuskVROpenXRABI.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVROpenXRRuntime.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRSystemProvider.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRHeadsetCalibration.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRTrackingSnapshot.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRSessionFrameLoop.cpp" \
  "$ROOT/tests/openxr_abi_smoke.cpp" \
  -o "$TMP/openxr_abi_smoke"

"$TMP/openxr_abi_smoke"
echo "OpenXR negotiation, session, reference-space, and stereo-view smoke tests passed."
