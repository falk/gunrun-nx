"""Builds Metal Slug 3, 4 and 5 (mslug3, mslug4, mslug5).

    games345/build.py [3] [4] [5]      (all three, if none is named)

The programs go into ../../slug-private/out. How a file is compiled and linked is in tools/slugbuild.py.

main, features, neogeo, runngun and video_lag are one source for all three games. margin/ is for 4 and 5, and 3 uses
four of its files too. msN/ holds what is the game's own. In ms4 and ms5, normal/ draws the game's picture and sixty/
the 60fps one: their files have the same names, so the folder given to the compiler chooses.

The order of the flags and of the things to link matters: the finished programs are compared with
slug-private/expected.txt, byte for byte.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / 'tools')]
import slugbuild
import calls

LINUX, MAC = slugbuild.LINUX, slugbuild.MAC
ANDROID = slugbuild.ANDROID  # (tools/android.py)
SOURCE = slugbuild.S
PRIVATE = slugbuild.P
OBJECTS = slugbuild.OBJECTS
ENGINE = SOURCE / 'lib/neogecomp'
SHARED = SOURCE / 'shared'
SHADING = SHARED / 'shaders/shading'
SHADERS = SHARED / 'shaders/common'
TRAINING = SHARED / 'training'
LOOK = SHARED / 'look/recomp-common'


def include(*folders):
    return [f'-I{folder}' for folder in folders]


ENGINE_FLAGS = [
    '-DNEOGECOMP_68K', *include(ENGINE / 'machine', ENGINE / 'recomp-common'), '-isystem', SOURCE / 'lib/zlib',
    '-DNDEBUG', '-std=gnu++20', '-w',
]
OWN_FLAGS = [*ENGINE_FLAGS, '-O3']
WINDOW_FLAGS = [
    '-DRECOMP_MENU_BUTTON_DEFAULT="guide"', '-DRECOMP_VERSION="0.4.0-beta.1"',
    *include(slugbuild.SDL3 / 'include', ENGINE / 'third_party', SOURCE / 'lib/faac/include', SOURCE / 'lib/switchres'),
    *OWN_FLAGS,
]
PLAYER_FLAGS = ['-DNEOGECOMP_INTERPRETED_BUILD=1', *WINDOW_FLAGS]
CAPTURE_FLAGS = [
    '-w', '-std=c++20', '-O2', '-DNDEBUG',
    *include(ENGINE / 'third_party', SOURCE / 'lib/faac/include', ENGINE / 'port'),
]

# Ready-made objects of the engine, before and after our shading.cpp
ENGINE_FIRST = ('match_replay.cpp', 'user_cheats.cpp', 'scene.cpp', 'video_record.cpp', 'crash_log.cpp', 'gpu_base.cpp')
ENGINE_SECOND = (
    'gpu_neo.cpp', 'netplay.cpp', 'touch.cpp', 'soundtrack.cpp', 'decoders.cpp', 'online.cpp', 'run_program.cpp',
)

OPTIMIZE = ['-O3', '-DNDEBUG']
IMAGE_VERSION = '-Wl,--major-image-version,0,--minor-image-version,0'
SDL3_LIBRARY = PRIVATE / 'sdk/SDL3/lib/libSDL3.dll.a'
WINDOWS_LIBRARIES = [
    '-lgdi32', '-luser32', '-ladvapi32', '-lkernel32', '-luser32', '-lgdi32', '-lwinspool', '-lshell32', '-lole32',
    '-loleaut32', '-luuid', '-lcomdlg32', '-ladvapi32',
]
# The SDK's libSDL3.so.0 goes beside the programs
LINUX_LIBRARIES = ['-lSDL3', '-lz', '-lpthread', '-ldl', '-lm']
ANDROID_LIBRARIES = [slugbuild.SDL3 / 'lib/libSDL3.so', '-lz', '-ldl', '-lm'] if ANDROID else []
MAC_LIBRARIES = [slugbuild.SDL3 / 'lib/libSDL3.0.dylib', '-lz'] if MAC else []


def engine_objects(names):
    return [OBJECTS / f'neogecomp/{name}.obj' for name in names]


def library(name):
    return OBJECTS / f'neogecomp/lib{name}.a'


def margin_folders(number):
    """The flags for the wide picture's sides: for the game's picture, for the 60fps one, for everything else"""
    game = HERE / f'ms{number}'
    if number == '3':
        # Its own files name each other's places
        folders = include(game, HERE / 'margin')
        return folders, folders, folders

    def version(name):
        return [
            f'-DMARGIN_GAME={number}',
            *include(game / name, game / 'margin', HERE / 'margin' / name, HERE / 'margin'),
        ]

    return version('normal'), version('sixty'), include(HERE / 'margin')


def build_game(number):
    build = slugbuild.Build(f'mslug{number}', slugbuild.OUT)
    if MAC:
        build.steps = ['sides-weak']
    game = f'games345/ms{number}'
    normal, sixty, margin = margin_folders(number)

    main = build.cc(f'{game}/main{number}.cpp', [
        *margin,
        *include(TRAINING, SHADING, SHADERS, LOOK, ENGINE / 'runtime', TRAINING / 'look/port', ENGINE / 'port'),
        *WINDOW_FLAGS,
    ], 'main.obj')
    shading = build.cc('shared/shaders/shading/shading.cpp', [
        *include(SHADING, SHADERS, ENGINE / 'port'), *PLAYER_FLAGS,
    ])
    video = build.cc('games345/video_lag.cpp', [f'-DSLUG_GAME={number}', *normal, *OWN_FLAGS], 'video.obj', ['sides'])
    if not MAC:
        # For less input lag: what lies before and behind a game's state in memory
        sides_begin = build.cc('shared/slug_tls_lo.c', ['-O2'])
        sides_end = build.cc('shared/slug_tls_hi.c', ['-O2'])
        state_begin = build.cc('shared/slug_keep_lo.c', ['-O2'], None, ['gather-lo'])
        state_end = build.cc('shared/slug_keep_hi.c', ['-O2'], None, ['gather-hi'])
    neogeo = build.cc('games345/neogeo.cpp', [*margin, *OWN_FLAGS])
    features = build.cc('games345/features.cpp' if number == '3' else f'{game}/features{number}.cpp', [
        '-DSLUG_HAS60', *include(SHADERS, ENGINE / 'runtime', ENGINE / 'port'), *OWN_FLAGS,
    ], 'features.obj')
    processor = build.cc(f'{game}/m68k.cpp', [*normal, *OWN_FLAGS], 'cpu60.obj')
    video60 = build.cc(f'{game}/shared60.cpp', [*sixty, *OWN_FLAGS], 'video60.obj')
    game_call = build.cc(f'{game}/game_call.cpp', [*include(ENGINE / f'games/mslug{number}/src'), *OWN_FLAGS])
    menu = build.cc('shared/look/recomp-common/menu.cpp', OWN_FLAGS)
    arcade = build.cc('lib/neogecomp/recomp-common/arcade_screen.cpp', PLAYER_FLAGS)
    border = build.cc('shared/shaders/common/slug_border.cpp', [
        *include(SHADING, ENGINE / 'runtime', SHADERS, ENGINE / 'port'), *PLAYER_FLAGS,
    ], 'border.obj')
    hdr = build.cc('shared/shaders/common/slug_hdr_vk.cpp', [*include(SHADERS), *PLAYER_FLAGS], 'hdr.obj')
    runngun = build.cc('games345/runngun.cpp', [*include(TRAINING, ENGINE / 'runtime'), *OWN_FLAGS])
    attack = build.cc('shared/training/slug_attack.cpp', [
        *include(TRAINING, LOOK, ENGINE / 'port'), *PLAYER_FLAGS,
    ])
    capture = build.cc('shared/slug_capture.cpp', CAPTURE_FLAGS)

    # The translated game: a few files are changed and compiled here, the rest is ready-made
    translated = PRIVATE / 'translated' / number
    translated_flags = [
        *margin, *include(ENGINE / 'runtime', translated / '68k', translated / 'z80'), *ENGINE_FLAGS, '-O2',
    ]
    changed = [build.cc(file, translated_flags) for file in calls.patch(number)]
    replaced = {'config.obj', *(file.name for file in changed)}
    ready = [file for file in (OBJECTS / number).glob('*.obj') if file.name not in replaced]
    code = sorted([*changed, *ready], key=lambda file: file.name)

    if number == '3':
        early, late = [], [runngun, attack, game_call, capture]
    else:
        early, late = [game_call, OBJECTS / number / 'config.obj'], [runngun, attack, capture]
    ours = [
        neogeo, features, OBJECTS / '345/cart.obj', OBJECTS / '345/recomp_z80.obj', processor, video60, *early, menu, arcade,
        border, hdr, *late, code,
    ]
    machine = [library('neogecomp_machine'), library('neogecomp_gen')]
    if ANDROID:
        # A library, lib<program>.so, beside SDL 3's own in the app (android/): the activity loads both and calls SDL_main
        start = build.cc('lib/neogecomp/port/android.cpp', PLAYER_FLAGS)
        return build.link([
            *OPTIMIZE, sides_begin, state_begin, main, start, *engine_objects(ENGINE_FIRST), shading,
            *engine_objects(ENGINE_SECOND), video, sides_end, state_end, *ours,
            '-Wl,--start-group', library('neogecomp_game'), *machine, library('neogecomp_game_config'),
            library('video_encoders'), library('recomp_archive'), '-Wl,--end-group', *ANDROID_LIBRARIES,
        ])
    if LINUX:
        # The marks stand before and behind the sides' variables: tools/linux.py. No icon
        return build.link([
            *OPTIMIZE, sides_begin, state_begin, main, *engine_objects(ENGINE_FIRST), shading,
            *engine_objects(ENGINE_SECOND), video, sides_end, state_end, *ours,
            '-Wl,--start-group', library('neogecomp_game'), *machine, library('neogecomp_game_config'),
            library('video_encoders'), library('recomp_archive'), '-Wl,--end-group', *LINUX_LIBRARIES,
        ])
    if MAC:
        # No marks, and nothing hangs on the order: tools/mac.py
        return build.link([
            *OPTIMIZE, main, *engine_objects(ENGINE_FIRST), shading, *engine_objects(ENGINE_SECOND), video, *ours,
            library('neogecomp_game'), *machine, library('neogecomp_game_config'), library('video_encoders'),
            library('recomp_archive'), *MAC_LIBRARIES,
        ])
    return build.link([
        *OPTIMIZE, '-static', main, *engine_objects(ENGINE_FIRST), shading,
        *engine_objects([*ENGINE_SECOND, 'icon.rc']), build.utf8(), video, sides_begin, sides_end, state_begin, state_end, *ours,
        IMAGE_VERSION, library('neogecomp_game'), *machine, library('neogecomp_game_config'), SDL3_LIBRARY,
        library('video_encoders'), '-lws2_32', '-liphlpapi', *machine, *machine,
        library('recomp_archive'), PRIVATE / 'sdk/zlib/libz.a', *WINDOWS_LIBRARIES,
    ], PRIVATE / 'expected.txt')


def main():
    results = [build_game(number) for number in sys.argv[1:] or '345']
    sys.exit(not all(results))


if __name__ == '__main__':
    main()
