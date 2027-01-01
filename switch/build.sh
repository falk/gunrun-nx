#!/usr/bin/env bash
# Builds gunrun.nro with the devkitPro on this computer (docker/build.sh needs none).
#   GUNRUN_OUT           the folder for everything built (out/ in the repository)
#   GUNRUN_BUILD_DIR     the build's own ($GUNRUN_OUT/switch)
#   GUNRUN_NATIVE_DIR    the games' native code, from translate_games.sh ($GUNRUN_OUT/native)
#   GUNRUN_LTO           engine link-time optimization (ON by default)
#   GUNRUN_PGO           OFF, GENERATE or USE (see README.md)
#   GUNRUN_JOBS          parallel compile jobs (4)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${GUNRUN_OUT:-$ROOT/out}"
BUILD_DIR="${GUNRUN_BUILD_DIR:-$OUT/switch}"
mkdir -p "$BUILD_DIR"

export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export PATH="$DEVKITPRO/tools/bin:$DEVKITPRO/devkitA64/bin:$PATH"

NATIVE="${GUNRUN_NATIVE_DIR:-$OUT/native}"
cmake -S "$ROOT/switch" -B "$BUILD_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DGUNRUN_LTO="${GUNRUN_LTO:-ON}" \
  -DGUNRUN_PGO="${GUNRUN_PGO:-OFF}" \
  -DGUNRUN_NATIVE_DIR="$NATIVE"
nice -n 10 cmake --build "$BUILD_DIR" --target gunrun_nro -j"${GUNRUN_JOBS:-4}"

ls -lh "$BUILD_DIR/gunrun.nro"
[ -f "$NATIVE/games.cpp" ] || echo "Built WITHOUT the games' native code: too slow for 60 fps with no slowdown." \
  "Run switch/translate_games.sh ROMS first."
