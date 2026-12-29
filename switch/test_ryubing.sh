#!/usr/bin/env bash
# Runs gunrun.nro in Ryubing on the desktop and says whether it passed (switch/README.md, Testing).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${GUNRUN_BUILD_DIR:-${GUNRUN_OUT:-$ROOT/out}/switch}"
NRO="$BUILD_DIR/gunrun.nro"
PROFILE="${RYUJINX_CONFIG_DIR:-$HOME/.config/Ryujinx}"
SD="$PROFILE/sdcard/switch/gunrun"
LOG_DIR="$BUILD_DIR/runs"
mkdir -p "$SD" "$LOG_DIR"

[ -r "$NRO" ] || { echo "Missing $NRO — run switch/build.sh first" >&2; exit 2; }
cp "$NRO" "$SD/gunrun.nro"

cat > "$SD/autotest.ini" <<EOF
target=${GUNRUN_TEST_TARGET:-hwtest}
launcher_frames=${GUNRUN_LAUNCHER_FRAMES:-20}
game_frames=${GUNRUN_GAME_FRAMES:-180}
capture=${GUNRUN_CAPTURE:-1}
gameplay=${GUNRUN_GAMEPLAY:-0}
cpu_speed=${GUNRUN_CPU_SPEED:-5}
picture_size=${GUNRUN_PICTURE_SIZE:-2}
picture_look=${GUNRUN_PICTURE_LOOK:-0}
EOF

rm -f "$SD/launcher.bmp" "$SD/game.bmp" "$SD/pause.bmp" "$SD/gunrun.log"

APP="${RYUBING_APP:-Ryujinx}"
# Always the real desktop: a virtual display has no GPU presentation, so nothing measured on one holds
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
export DISPLAY="${DISPLAY:-:0}"
if [[ -z ${XAUTHORITY:-} ]]; then
  for auth in "$XDG_RUNTIME_DIR"/.mutter-Xwaylandauth.*; do
    if [[ -f "$auth" ]]; then export XAUTHORITY="$auth"; break; fi
  done
fi
GPU=()
if [[ -f /usr/share/vulkan/icd.d/nvidia_icd.json ]]; then # with two graphics cards, the fast one
  export VK_DRIVER_FILES="${VK_DRIVER_FILES:-/usr/share/vulkan/icd.d/nvidia_icd.json}"
  export VK_ICD_FILENAMES="$VK_DRIVER_FILES" __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia
  export __VK_LAYER_NV_optimus=NVIDIA_only
  GPU=(--preferred-gpu-vendor NVIDIA)
fi
export LANG=C.UTF-8
export DOTNET_EnableAlternateStackCheck=1
unset LIBGL_ALWAYS_SOFTWARE GALLIUM_DRIVER

LOG="$LOG_DIR/ryubing_latest.log"
"$APP" nogui "$SD/gunrun.nro" \
  --root-data-dir "$PROFILE" \
  --graphics-backend Vulkan \
  "${GPU[@]}" \
  --backend-threading Off \
  --vsync-mode "${GUNRUN_VSYNC:-Switch}" \
  --disable-docked-mode \
  --skip-user-profiles-manager \
  > "$LOG" 2>&1 &
RYU_PID=$!
cleanup() {
  kill "$RYU_PID" 2>/dev/null || true
}
trap cleanup EXIT

DEADLINE=$((SECONDS + ${GUNRUN_TIMEOUT:-45}))
while (( SECONDS < DEADLINE )); do
  if grep -qE "\[AUTOTEST\] (PASS|FAIL|CHECK_PERF)" "$LOG" 2>/dev/null || \
     grep -qE "\[AUTOTEST\] (PASS|FAIL|CHECK_PERF)" "$SD/gunrun.log" 2>/dev/null; then
    sleep 1
    break
  fi
  if ! kill -0 "$RYU_PID" 2>/dev/null; then
    break
  fi
  sleep 0.5
done
kill "$RYU_PID" 2>/dev/null || true
wait "$RYU_PID" 2>/dev/null || true
trap - EXIT

# Remove autotest.ini after run so manual launches stay interactive
rm -f "$SD/autotest.ini"

echo "=== gunrun OutputDebugString ==="
grep -E "OutputDebugString:" "$LOG" || true
echo "=== gunrun.log ==="
cat "$SD/gunrun.log" 2>/dev/null || echo "(no gunrun.log)"
echo "=== Ryubing errors ==="
grep -E "\|E\||Fatal|Exception" "$LOG" | tail -n 20 || true
ls -lh "$SD/launcher.bmp" "$SD/game.bmp" 2>/dev/null || true
if grep -q "\[AUTOTEST\] PASS" "$LOG" 2>/dev/null || grep -q "\[AUTOTEST\] PASS" "$SD/gunrun.log" 2>/dev/null; then
  echo "RYUBING VERIFICATION: PASS"
  exit 0
else
  echo "RYUBING VERIFICATION: FAILED (check $LOG)"
  exit 1
fi
