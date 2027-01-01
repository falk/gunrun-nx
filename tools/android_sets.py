"""android_sets.py: libsets.so, with which the Android app reads sets in a .7z (android/sets.cpp). tools/android_apk.py
makes it for the APK. It is the PC launcher's reader and the LZMA SDK's C files beside it; zlib is Android's own."""
import slugbuild

LZMA = ('7zAlloc', '7zArcIn', '7zBuf', '7zCrc', '7zCrcOpt', '7zDec', '7zStream', 'Bcj2', 'Bra', 'Bra86', 'BraIA64',
        'CpuArch', 'Delta', 'Lzma2Dec', 'LzmaDec', 'Ppmd7', 'Ppmd7Dec')


def make(folder):
    common = slugbuild.S / 'launcher/recomp-common'
    build = slugbuild.Build('sets', folder)
    flags = ['-O2', '-DNDEBUG', '-DZ7_PPMD_SUPPORT', '-DZ7_EXTRACT_ONLY', '-fvisibility=hidden', '-ffunction-sections',
             f'-ffile-prefix-map={slugbuild.S.as_posix()}=.', f'-I{common.as_posix()}']
    objects = [build.cc(common / f'lzma/{name}.c', flags) for name in LZMA]
    objects += [build.cc(file, [*flags, '-std=c++17']) for file in (common / 'archive.cpp', slugbuild.S / 'android/sets.cpp')]
    if not build.link([*objects, '-Wl,--gc-sections', '-Wl,--exclude-libs,ALL', '-Wl,-soname,libsets.so', '-Wl,-s', '-lz']):
        raise SystemExit('libsets.so was not made')
    return build.out / 'libsets.so'
