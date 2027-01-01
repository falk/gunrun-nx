#!/bin/bash
# Builds Metal Slug XX for the Android app: build.sh SRC OUT [configure|make|runtime|copy ...]   (no part named: all, in this order)
#   SRC   rexglue's folder with this one in it as xx/, both patches put in and the game translated, as for ../build.sh
#   OUT   gets libmslugxx.so, librexruntime.so, libc++_shared.so and libxxcopy.so: tools/android_apk.py packs them
# XX_NDK  the NDK 26.  XX_LLVM  the bin folder of llvm-mingw with clang 20.  XX_SDL  SDL 3 built for arm64-v8a (include/, lib/)
# CMAKE, NINJA, PYTHON  if they aren't in the PATH.  LIMIT=270: stops after so many seconds;
# the next call goes on. XX_BUILD  half-made files, else OUT/obj
set -e
HERE=$(cd "$(dirname "$0")" && (pwd -W 2>/dev/null || pwd)); S=$(cd "$1" && (pwd -W 2>/dev/null || pwd)); mkdir -p "$2"; OUT=$(cd "$2" && (pwd -W 2>/dev/null || pwd)); shift 2
ROOT=$(dirname "$(dirname "$HERE")"); B=${XX_BUILD:-$OUT/obj}; N=$(echo "${XX_NDK:?}"/toolchains/llvm/prebuilt/*); T=--target=aarch64-linux-android29
: "${XX_LLVM:?}" "${XX_SDL:?}"; export XX_NDK XX_LLVM XX_SDL
PAGE="-Wl,-z,max-page-size=16384 -Wl,--build-id=none"	# (Android 15 has phones with pages of 16 KB)

runtime() {	# one C++ library for the engine and the game. The NDK's own is the same, but for pages of 4 KB only
	mkdir -p "$B/rt"; local L=$N/sysroot/usr/lib/aarch64-linux-android
	"$N/bin/clang++" $T -shared -nostdlib++ -Wl,-soname,libc++_shared.so $PAGE -Wl,--no-undefined -Wl,--whole-archive "$L/libc++_static.a" "$L/libc++abi.a" \
		-Wl,--no-whole-archive -lm -ldl -s -o "$B/rt/libc++_shared.so"
	cp "$B/rt/libc++_shared.so" "$OUT/"
}
configure() {	# (a plain char has a sign, as on the PC: the project says so for all but the translated files, which have none that matters)
	local F="-I$HERE/compat -I$S/xx/engine/include -I$ROOT/shared -ffile-prefix-map=$S/=/ -ffile-prefix-map=$ROOT/=/ -ffile-prefix-map=$B/=/"
	"${CMAKE:-cmake}" -S "$S/metalslugxx" -B "$B" -G Ninja ${NINJA:+-DCMAKE_MAKE_PROGRAM="$NINJA"} -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$HERE/toolchain.cmake" \
		${PYTHON:+-DPython3_EXECUTABLE="$PYTHON"} "-DCMAKE_C_FLAGS=$F" "-DCMAKE_ASM_FLAGS=$F" \
		"-DCMAKE_CXX_FLAGS=$F -include $HERE/compat/android_cxx.h -include $S/xx/linux/first.h -DREXGLUE_ENABLE_PERF_COUNTERS" \
		-DREXSDK_DIR="$S" -DSLUG="$ROOT" -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF
}
make() {
	timeout ${LIMIT:-100000} "${NINJA:-ninja}" -C "$B" -j${JOBS:-3} metalslugxx || { [ $? = 124 ] && exit 75; exit 1; }
	cp "$B/libmslugxx.so" "$S/out/linux-arm64/librexruntime.so" "$OUT/"; "$N/bin/llvm-strip" --strip-unneeded "$OUT/libmslugxx.so" "$OUT/librexruntime.so"
}
copy() {	# libxxcopy.so: the import of the player's own copy and the settings, from the launcher's sources
	local L=$ROOT/launcher O=$B/xxcopy f; mkdir -p "$O"
	local F="$T -fPIC -fsigned-char -O2 -DNDEBUG -DZ7_PPMD_SUPPORT -DZ7_EXTRACT_ONLY -ffunction-sections -fdata-sections -fvisibility=hidden -ffile-prefix-map=$ROOT/=/"
	for f in 7zAlloc 7zArcIn 7zBuf 7zCrc 7zCrcOpt 7zDec 7zStream Bcj2 Bra Bra86 BraIA64 CpuArch Delta Lzma2Dec LzmaDec Ppmd7 Ppmd7Dec; do
		"$N/bin/clang" $F -c "$L/recomp-common/lzma/$f.c" -o "$O/$f.o"
	done
	for f in "$L/recomp-common/archive.cpp" "$L/recomp-common/settings.cpp" "$HERE/xxcopy.cpp"; do
		"$N/bin/clang++" $F -std=c++20 -I"$L/recomp-common" -I"$L/slug" -I"$ROOT/shared" -c "$f" -o "$O/$(basename "$f" .cpp).o"
	done
	"$N/bin/clang++" $T -shared $PAGE -Wl,--gc-sections -Wl,--no-undefined -Wl,-soname,libxxcopy.so -s "$O"/*.o -lz -o "$OUT/libxxcopy.so"
}
for part in ${*:-runtime configure make copy}; do $part; echo "$part done"; done
