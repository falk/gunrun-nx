#!/usr/bin/env bash
# Builds gunrun.nro in Docker: only Docker and git are needed on this computer.
#   docker/build.sh ROMS    ROMS: the folder with your ROM sets (mslug.zip..., neogeo.zip). It is only read
#   docker/build.sh         again, with the games translated before (or, the first time, with none: see below)
# The games' programs are translated from your ROM sets into native code first (switch/translate_games.sh), then built
# in. That code is made from the games: the program is for your own Switch, do not pass it on. Built with no ROMs, it
# holds nothing from the games and can be shared, but runs them on the interpreters, too slowly for 60 fps without the
# arcade's slowdown.
#   GUNRUN_OUT=<dir>   where everything built goes (out/ in the repository)
#   JOBS=<n>           parallel compile jobs (all the processors)
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${GUNRUN_OUT:-$REPO/out}"
IMAGE="gunrun-nx-builder:latest"
mkdir -p "$OUT/docker-build"
OUT="$(cd "$OUT" && pwd)"
ROMS=()
if [ $# -gt 0 ]; then
    [ -d "$1" ] || { echo "no such folder: $1" >&2; exit 2; }
    ROMS=(-v "$(cd "$1" && pwd):/roms:ro")
fi

docker build -t "$IMAGE" -f "$REPO/docker/Dockerfile" "$REPO"
docker run --rm -u "$(id -u):$(id -g)" \
    -v "$REPO:/work:ro" -v "$OUT:/out" "${ROMS[@]}" \
    -e GUNRUN_M68K_OPT="${GUNRUN_M68K_OPT:-none}" -e JOBS="${JOBS:-$(nproc)}" "$IMAGE" bash -c '
    set -euo pipefail
    [ ! -d /roms ] || GUNRUN_OUT=/out/docker-translate GUNRUN_NATIVE_DIR=/out/native JOBS=4 \
        /work/switch/translate_games.sh /roms
    cmake -S /work/switch -B /out/docker-build -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake" \
        -DCMAKE_BUILD_TYPE=Release -DGUNRUN_NATIVE_DIR=/out/native
    cmake --build /out/docker-build --target gunrun_nro -j "$JOBS"
    cp /out/docker-build/gunrun.nro /out/gunrun.nro
'
ls -lh "$OUT/gunrun.nro"
[ -f "$OUT/native/games.cpp" ] || echo "Built WITHOUT the games' native code: too slow for 60 fps with no slowdown." \
    "Give this script the folder with your ROM sets."
