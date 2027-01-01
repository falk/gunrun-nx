# Read by build.sh with SYSTEM=linux: Linux x86-64 (Steam Deck), or with SLUG_ARCH=arm64 Linux on ARM, built here with the same clang. Nothing newer than glibc 2.31 is asked for; the C++ library is linked in.
SLUG_ARCH=${SLUG_ARCH:-x86_64}; L64=obj6l; MADE6=linux; SDK6=sniper; export LINUX6=x86_64
# ARM: no a*b+c in one step, a plain char with a sign (both as on the PC), and pages of memory up to 64 KB, whatever the system has
if [ $SLUG_ARCH = arm64 ]; then L64=obj6l-arm64; MADE6=linux-arm64; SDK6=sniper-arm64; LINUX6=aarch64; ARM="-ffp-contract=off -fsigned-char"; PAGES="-Wl,-z,max-page-size=65536 "; fi
TRI=$LINUX6-linux-gnu
export SLUG_SYSROOT=${SLUG_SYSROOT:-../linux-sdk/$SDK6}
SO=so; EXE=; GAMELIB=libms6_game.so; HIDE_PATHS=1
TMP=${TMPDIR6:-$MS6/$L64}; mkdir -p "$TMP/gcc"
CXX=$TOOLS/bin/clang++.exe; TOOLCHAIN=-DCMAKE_TOOLCHAIN_FILE=$HERE/linux.cmake
G14=$SLUG_SYSROOT/usr/lib/gcc-14/lib/gcc/$TRI/14
TARGET="--target=$TRI --sysroot=$SLUG_SYSROOT --gcc-install-dir=$G14${ARM:+ $ARM}"
cp "$SLUG_SYSROOT/lib/$TRI/libgcc_s.so.1" "$TMP/gcc/libgcc_s.so"	# (missing in gcc 14's folder)
LINK="$TARGET -fuse-ld=lld -L$TMP/gcc -static-libstdc++ -Wl,-rpath,\$ORIGIN -Wl,--as-needed -Wl,-z,relro ${PAGES}-Wl,-z,defs -Wl,--build-id=none"
export CFLAGS="--gcc-install-dir=$G14${ARM:+ $ARM}" CXXFLAGS="--gcc-install-dir=$G14${ARM:+ $ARM}"
export LDFLAGS="${LINK#*--gcc-install-dir=$G14${ARM:+ $ARM} }"	# (cmake adds the target and the gcc folder itself)
GAMEOPT="$TARGET -fPIC -fvisibility=hidden"; GAMELINK="$LINK -Wl,-Bsymbolic -s"; PLAYLINK="$LINK -s"
SDL=$SLUG_SYSROOT/usr; SDLLIB=$SLUG_SYSROOT/usr/lib/$TRI/libSDL3.so.0; SYSLIBS="-lpthread -ldl -lm"
ZLIBINC=$SLUG_SYSROOT/usr/include; ZLIBLIB=$SLUG_SYSROOT/usr/lib/$TRI/libz.so
# The video encoders as the port has built them
ENCODERS=${ENCODERS:-$P/port/made2/$MADE6/objects/neogecomp/libvideo_encoders.a}
[ $SLUG_ARCH = arm64 ] && LIBRASHADER=${LIBRASHADER:-none}	# (the release has one built from its source: docs/BUILDING.md)
LIBRASHADER=${LIBRASHADER:-../linux-sdk/librashader-new/x/librashader.so}
