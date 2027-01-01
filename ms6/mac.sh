# Read by build.sh with SYSTEM=mac: macOS with Apple's own clang, arm64 or x86_64 (SLUG_ARCH). Needs cmake and ninja, tools/mac_sdl.py's libraries and the engines (ready/objects.py neogecomp).
# The names are those of the other systems' files; tools/mac_six.py sets the folders and calls build.sh.
[ -n "$SDKROOT" ] || unset SDKROOT	# (set but empty, it stops xcrun)
ARCH=${SLUG_ARCH:-arm64}; OLDEST=12.0
SO=dylib; EXE=; GAMELIB=libms6_game.dylib; HIDE_PATHS=1; XARGS=
CXX=$(xcrun -f clang++); CMAKE=${CMAKE:-$(command -v cmake)}; NINJA=${NINJA:-$(command -v ninja)}
[ -x "$CMAKE" ] && [ -x "$NINJA" ] || { echo "cmake and ninja are needed"; exit 1; }
SYSROOT=$(xcrun --sdk macosx --show-sdk-path)
# (no a * b + c in one rounding: the PC versions round twice)
TARGET="-arch $ARCH -mmacosx-version-min=$OLDEST -isysroot $SYSROOT -ffp-contract=off"
TOOLCHAIN=; COREOPT=(-DCMAKE_OSX_ARCHITECTURES=$ARCH -DCMAKE_OSX_DEPLOYMENT_TARGET=$OLDEST "-DCMAKE_OSX_SYSROOT=$SYSROOT" -DCMAKE_POLICY_VERSION_MINIMUM=3.5
	"-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local;/opt/local" -DENABLE_ZSTD=OFF)	# (nothing of this computer's own: only what is on every Mac)
LINK="$TARGET -Wl,-rpath,@loader_path -Wl,-dead_strip"
GAMEOPT="$TARGET -fPIC -fvisibility=hidden"; GAMELINK="$LINK -install_name @rpath/$GAMELIB -Wl,-x"; PLAYLINK=$LINK
PRIVATE=${SLUG_PRIVATE:-$W/slug-private}; MACSDK=${SLUG_MAC_SDK:-$PRIVATE/sdk/mac}
SDL=$MACSDK/SDL3; SDLLIB=$MACSDK/SDL3/lib/libSDL3.0.dylib; LIBRASHADER=${LIBRASHADER:-$MACSDK/librashader.dylib}; SYSLIBS="-framework CoreFoundation"
ZLIBINC=$SYSROOT/usr/include; ZLIBLIB=$SYSROOT/usr/lib/libz.tbd
ENCODERS=${ENCODERS:-$PRIVATE/mac-$ARCH/objects/neogecomp/libvideo_encoders.a}
