#!/bin/sh
# Host-side smoke test for Husk's pinned Khronos OpenXR runtime negotiation ABI.
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
CXX="${CXX:-clang++}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT INT TERM

"$CXX" -std=c++17 -Wall -Wextra -Werror \
  -I"$ROOT/src/app/Husk/HuskVR" \
  "$ROOT/src/app/Husk/HuskVR/HuskVROpenXRABI.cpp" \
  "$ROOT/tests/openxr_abi_smoke.cpp" \
  -o "$TMP/openxr_abi_smoke"

"$TMP/openxr_abi_smoke"
echo "OpenXR ABI smoke tests passed."
