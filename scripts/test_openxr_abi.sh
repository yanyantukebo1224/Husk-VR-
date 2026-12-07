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
  "$ROOT/tests/husk_vr_metal_bridge_stub.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRSystemProvider.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRHeadsetCalibration.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRTrackingSnapshot.cpp" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRSessionFrameLoop.cpp" \
  "$ROOT/tests/openxr_abi_smoke.cpp" \
  -o "$TMP/openxr_abi_smoke"

"$TMP/openxr_abi_smoke"

"$CXX" -std=c++17 -Wall -Wextra -Werror -pthread \
  -I"$ROOT/src/app/Husk/HuskVR" \
  -c "$ROOT/src/app/Husk/HuskVR/HuskVRTrackingAdapter.cpp" \
  -o "$TMP/tracking_adapter.o"

"$CXX" -std=c++17 -Wall -Wextra -Werror -pthread \
  -I"$ROOT/src/app/Husk/HuskVR" \
  -c "$ROOT/src/app/Husk/HuskVR/HuskVRARKitRuntimeBridge.cpp" \
  -o "$TMP/arkit_runtime_bridge.o"

echo "OpenXR Metal binding, swapchain, stereo compositor routing, reference-space, stereo-view, and tracking bridge smoke tests passed."
