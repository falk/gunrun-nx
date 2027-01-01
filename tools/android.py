"""android.py: what slugbuild.py needs to build for Android on 64-bit ARM (SLUG_TARGET=android). Experimental.
A game becomes a shared library, lib<program>.so: an app loads it with SDL 2's own (libSDL2.so) and calls its main.
The compiler is the NDK's clang: SLUG_LLVM is its folder (toolchains/llvm/prebuilt/<host>/bin). SDL comes from
SLUG_ANDROID_SDK, else slug-private/sdk/android: SDL2/ (include/SDL2, and lib/libSDL2.so for arm64-v8a) and SDL3/ (only
its headers, which the shared menu files read).
The objects are ELF, as Linux's: the section steps are linux.py's. Four things differ from Linux:
- A plain char has a sign, as on the PC and the Mac: ARM's own rule is none.
- Android 10 (API 29) at least. Below it the NDK makes thread_local variables "emulated" (__emutls_v.*), without the
  .tdata and .tbss sections the steps look for.
- No a*b+c in one step and no merged globals, as on the Mac (tools/mac.py): the sums stay the PC's, and each variable
  stays a section of its own.
- The code can lie anywhere (-fPIC), and the library calls its own functions directly (-Bsymbolic)."""
import os
from pathlib import Path

import linux

TARGET = ['--target=aarch64-linux-android29']
SDK = Path(os.environ['SLUG_ANDROID_SDK']).resolve() if os.environ.get('SLUG_ANDROID_SDK') else None
FOLDERS = [SDK] if SDK else []
COMPILE = [
    *TARGET, '-fPIC', '-fdata-sections', '-ffp-contract=off', '-mno-global-merge', '-fno-emulated-tls',
    '-DSLUG_ANDROID=1', '-fsigned-char',
]
STEPS = linux.STEPS


def folder(slug_private):
    """Where SDL2/ and SDL3/ are"""
    return SDK or Path(slug_private) / 'sdk/android'


def link(obj):
    """The options at the end. 16384: phones with 16 KB pages. A missing function stops the link, not the game"""
    return [
        *TARGET, '-shared', '-fuse-ld=lld', '-static-libstdc++', '-Wl,-Bsymbolic', '-Wl,--build-id=none',
        '-Wl,-z,relro', '-Wl,-z,max-page-size=16384', '-Wl,--no-undefined',
        '-Wl,-s' if os.environ.get('SLUG_STRIP') else '-Wl,--strip-debug', '-llog', '-landroid',
    ]
