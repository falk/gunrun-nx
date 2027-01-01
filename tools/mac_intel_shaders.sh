#!/bin/bash
# mac_intel_shaders.sh RUST SOURCE: librashader for Intel Macs, which its makers don't offer -> slug-private/sdk/mac-x86_64/librashader.dylib; then INTEL=1 build.sh six xx app.
# RUST: a folder with bin/cargo and bin/rustc for this Mac, and rust-std for aarch64- and x86_64-apple-darwin (static.rust-lang.org/dist: rustc, cargo and rust-std, unpacked into one
# folder; nothing has to be installed). SOURCE: librashader's source, unpacked (tag librashader-v0.12.1, .tar.gz with the SHA-256 in launcher/tools/librashader.sh).
# cargo downloads the source's parts itself (up to 98 MB, into SOURCE/../cargo): ask the user first. About 2 minutes and 1 GB on an M1. OpenGL is for 1 to 6, Vulkan for XX.
set -e -o pipefail
R=$(cd "$1" && pwd); W=$(cd "$2" && pwd); P=$(cd "$(dirname "$0")/../.." && pwd); D=${SLUG_MAC_SDK:-$P/slug-private/sdk/mac-x86_64}; C=$(dirname "$W")/cargo; mkdir -p "$C" "$D"
export PATH=$R/bin:$PATH CARGO_HOME=$C MACOSX_DEPLOYMENT_TARGET=11.0 CARGO_INCREMENTAL=0
export RUSTFLAGS="--remap-path-prefix=$W=/librashader --remap-path-prefix=$C=/cargo --remap-path-prefix=$R=/rustup --remap-path-prefix=$HOME=/home" # (no folder names of this Mac in it)
(cd "$W" && cargo build --quiet --profile optimized --locked -p librashader-capi --lib --no-default-features --features runtime-opengl,runtime-vulkan --target x86_64-apple-darwin)
L=$D/librashader.dylib; rm -f "$L"; cp "$W/target/x86_64-apple-darwin/optimized/liblibrashader_capi.dylib" "$L"
strip -x "$L" 2>/dev/null; install_name_tool -id @rpath/librashader.dylib "$L" 2>/dev/null; codesign --force --sign - "$L"; ! strings - "$L" | grep -q /Users/; echo "$L for $(lipo -archs "$L")"
