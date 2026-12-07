#!/bin/sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
CXX="${CXX:-clang++}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT INT TERM
"$CXX" -std=c++17 -Wall -Wextra -Werror -pedantic \
  -I"$ROOT/src/app/Husk/HuskVR" \
  "$ROOT/src/app/Husk/HuskVR/HuskVRTrackingAdapter.cpp" \
  "$ROOT/tests/tracking_adapter_smoke.cpp" \
  -o "$TMP/tracking_adapter_smoke"
"$TMP/tracking_adapter_smoke"
echo "ARKit tracking adapter smoke tests passed."
