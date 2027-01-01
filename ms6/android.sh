# Read by build.sh with SYSTEM=android: the Android app, arm64-v8a, Android 10 or newer. Makes libmslug6.so, libms6core.so and libms6_game.so.
# MS6_NDK  the NDK 26.  SDL  SDL 3 built for arm64-v8a (include/, lib/libSDL3.so).  ENCODERS  libvideo_encoders.a, as the other games' build makes it for Android.
# LIMIT=270: core and game stop after so many seconds; the next call goes on
SO=so; EXE=; GAMELIB=libms6_game.so; CORELIB=libms6core.so; HIDE_PATHS=1
TMP=${TMPDIR6:-$MS6/obj6a}; : "${MS6_NDK:?}" "${ENCODERS:?}"
NDK=$(echo "$MS6_NDK"/toolchains/llvm/prebuilt/*); CXX=$NDK/bin/clang++; STRIP=$NDK/bin/llvm-strip
PAGE="-Wl,-z,max-page-size=16384"	# (Android 15 has phones with pages of 16 KB)
# (a plain char has a sign and a * b + c is rounded twice, as on the PC)
TARGET="--target=aarch64-linux-android29 -fPIC -fvisibility=hidden -fsigned-char -ffp-contract=off -DSLUG_PHONE"
TOOLCHAIN=-DCMAKE_TOOLCHAIN_FILE=$MS6_NDK/build/cmake/android.toolchain.cmake
COREOPT=(-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static "-DCMAKE_SHARED_LINKER_FLAGS=$PAGE" -DMS6_DSP_CODE=OFF
	"-DCMAKE_C_FLAGS=-fsigned-char -ffile-prefix-map=$MS6=ms6" "-DCMAKE_CXX_FLAGS=-fsigned-char -ffile-prefix-map=$MS6=ms6")	# (the NDK's cmake file takes no CFLAGS from outside)
ZLIBINC=$NDK/sysroot/usr/include; ZLIBLIB=$NDK/sysroot/usr/lib/aarch64-linux-android/29/libz.so
LINK="--target=aarch64-linux-android29 -shared -static-libstdc++ $PAGE -Wl,-Bsymbolic -Wl,-z,defs -s"
GAMEOPT=$TARGET; GAMELINK="$LINK -Wl,-soname,$GAMELIB -llog -lm"; PLAYLINK="$LINK -Wl,-z,relro -Wl,-soname,libmslug6.so"
SDL=${SDL:?}; SDLLIB=$SDL/lib/libSDL3.so; SYSLIBS="-lz -llog -landroid -lEGL -ldl -lm"
