"""android_apk.py: makes GunRun.apk, the Android app of Metal Slug 1, 2 and X (android/). Experimental.

    SLUG_ANDROID_HOME=<Android SDK> python tools/android_apk.py [--out FILE]

It packs the libraries that games12/build.py made with SLUG_TARGET=android (libmslug.so, libmslug2.so, libmslugx.so:
those that are there) with SDL 2's. SDL is in slug-private/sdk/android/SDL2: lib/libSDL2.so, and java/, the Java files
of the same release (android-project/app/src/main/java).
It needs a JDK, Pillow, and the SDK's build-tools and one of its platforms. The key it signs with is made the first
time (slug-private/android-debug.keystore).
SLUG_ANDROID_KEY: a folder with the key of the apps that are given out (gunrun-release.keystore, its password.txt).
Shaders: liblibrashader.so (librashader 0.12.1 built for arm64, and the NDK's libc++_shared.so) beside the games' libraries.
The libraries hold translated code, made from the player's ROMs: the app is for that player alone.
"""
import argparse
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    Image = None  # Then the icon is made by ffmpeg

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
os.environ.setdefault('SLUG_TARGET', 'android')
import android_sets
import slugbuild

APP = HERE.parent / 'android'
SDL = slugbuild.SDL2
SDL3 = slugbuild.SDL3  # Only for 3, 4 and 5
WORK = slugbuild.MADE / 'apk'
INTRO = slugbuild.P / 'parts/intro'  # The PC launcher's pictures (made from the games: not in the repository)
KEY = slugbuild.P / 'android-debug.keystore'
# A folder with the key of the apps that are given out, gunrun-release.keystore, and its password.txt
RELEASE = Path(os.environ['SLUG_ANDROID_KEY']) if os.environ.get('SLUG_ANDROID_KEY') else None
SHADERS = slugbuild.P / 'parts/engine/shaders'
GAMES = ('mslug', 'mslug2', 'mslug2t', 'mslugx', 'mslug3', 'mslug4', 'mslug5', 'mslug6', 'mslugxx')
MORE = {'mslug6': ('libms6core.so', 'libms6_game.so'),
        'mslugxx': ('librexruntime.so', 'libc++_shared.so', 'libxxcopy.so')}  # What a game's library loads (ms6/android.sh, msxx/android/build.sh)
OLDEST, TARGET = '29', '35'  # (Android 10: tools/android.py)


def run(*command):
    subprocess.run([str(part) for part in command], check=True)


def newest(folder):
    """The folder with the highest version in its name"""
    def version(path):
        return [int(part) if part.isdigit() else 0 for part in path.name.replace('-', '.').split('.')]

    return max(folder.iterdir(), key=version)


def android_sdk():
    for name in ('SLUG_ANDROID_HOME', 'ANDROID_HOME', 'ANDROID_SDK_ROOT'):
        if os.environ.get(name):
            return Path(os.environ[name])
    sys.exit('SLUG_ANDROID_HOME: where is the Android SDK?')


def make_icon(file):
    """GunRun's logo: as it is, and on a dark square"""
    if not Image:
        source = HERE.parent / 'docs/logo.png'
        folder = file.parents[1] / 'drawable-nodpi'
        folder.mkdir(parents=True)
        file.parent.mkdir(parents=True)
        run('ffmpeg', '-v', 'error', '-i', source, '-vf', 'scale=480:480:force_original_aspect_ratio=decrease',
            '-frames:v', '1', folder / 'logo.png')
        run('ffmpeg', '-v', 'error', '-f', 'lavfi', '-i', 'color=0x141210:s=192x192', '-i', source, '-filter_complex',
            '[1]scale=176:176:force_original_aspect_ratio=decrease[l];[0][l]overlay=(W-w)/2:(H-h)/2', '-frames:v', '1', file)
        return
    logo = Image.open(HERE.parent / 'docs/logo.png').convert('RGBA')
    large = logo.copy()
    large.thumbnail((480, 480))
    (file.parents[1] / 'drawable-nodpi').mkdir(parents=True)
    large.save(file.parents[1] / 'drawable-nodpi/logo.png')  # The first screen's
    logo.thumbnail((176, 176))
    icon = Image.new('RGBA', (192, 192), (20, 18, 16, 255))
    icon.alpha_composite(logo, ((192 - logo.width) // 2, (192 - logo.height) // 2))
    file.parent.mkdir(parents=True)
    icon.save(file)


def make_pictures(folder):
    """The launcher's pictures of the places, the bosses and the ways to play, as WebP: half the size"""
    folder.mkdir(parents=True)
    for file in sorted(INTRO.glob('*.png')) if INTRO.is_dir() else ():
        if file.stem.startswith('place-') or file.stem in ('attack', 'speedrun', 'bossrush'):
            run('ffmpeg', '-v', 'error', '-i', file, '-quality', '80', '-frames:v', '1', folder / f'{file.stem}.webp')
    return sorted(folder.iterdir())


def version(repair):
    """The PC launcher's (launcher/VERSION), and a number that is higher for each later one: 1.0.6 is 1000600. repair: the
    app alone was made again for the same version"""
    name = (HERE.parent / 'launcher/VERSION').read_text('utf8').split()[0]
    parts = [*map(int, name.split('.')), 0, 0, 0][:4]
    if max(parts[1:]) > 99 or parts[3] and repair or not 0 <= repair <= 99:
        sys.exit(f'no version number for {name}, repair {repair}')
    return name, parts[0] * 1000000 + parts[1] * 10000 + parts[2] * 100 + parts[3] + repair


def make_shaders(file):
    """The PC's shader presets in one file (Shaders.java), with their licences"""
    with zipfile.ZipFile(file, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as packed:
        for one in sorted(SHADERS.rglob('*')):
            if one.is_file():
                text = one.read_bytes()
                if one.name == 'LICENSES.md':
                    text = text.replace(b'librashader.dll 0.12.0', b'liblibrashader.so (librashader 0.12.1, built for Android)')
                packed.writestr(one.relative_to(SHADERS).as_posix(), text)
    return file


def licences():
    """What the app shows under Licenses: this repository's, and those of what is taken ready-made"""
    root, parts = HERE.parent, slugbuild.P / 'parts'
    found = {'GunRun.txt': root / 'LICENSE', 'Third-party notices.txt': root / 'THIRD_PARTY_NOTICES.md', 'Shaders.txt': SHADERS / 'LICENSES.md'}
    for file in (*parts.glob('LICENSE-*.txt'), *(root / 'licenses').glob('*.txt')):
        found[file.name.replace('LICENSE-', '')] = file
    return {name: file for name, file in sorted(found.items()) if file.is_file()}


def make_apk(tools, android_jar, games, name, number):
    """The APK before it is signed"""
    if WORK.exists():
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    make_icon(WORK / 'res/mipmap/icon.png')
    shutil.copytree(APP / 'res', WORK / 'res', dirs_exist_ok=True)
    apk = WORK / 'unsigned.apk'
    run(tools / 'aapt2', 'compile', '--dir', WORK / 'res', '-o', WORK / 'res.zip')
    run(tools / 'aapt2', 'link', '-I', android_jar, '--manifest', APP / 'AndroidManifest.xml', '--java', WORK / 'gen',
        '--custom-package', 'local.gunrun', '--version-name', name, '--version-code', number, '--min-sdk-version', OLDEST, '--target-sdk-version', TARGET, '-o', apk,
        WORK / 'res.zip')

    folders = (WORK / 'gen', APP / 'src', SDL / 'java', SDL3 / 'java')
    sources = [file for folder in folders for file in sorted(folder.rglob('*.java'))]
    classes = WORK / 'classes'
    run('javac', '-nowarn', '-source', '11', '-target', '11', '-Xlint:-options', '-encoding', 'UTF-8', '-cp',
        android_jar, '-d', classes, *sources)
    # (the two Java tools without their scripts, which have other names on Windows; the classes as one file: they are many)
    packed = Path(shutil.make_archive(str(WORK / 'classes'), 'zip', classes))
    run('java', '-cp', tools / 'lib/d8.jar', 'com.android.tools.r8.D8', '--release', '--min-api', OLDEST, '--lib',
        android_jar, '--output', WORK, packed)

    with zipfile.ZipFile(apk, 'a') as file:
        file.write(WORK / 'classes.dex', 'classes.dex')
        # The games the first screen offers (LauncherActivity.java)
        file.writestr('assets/games.txt', ''.join(game + '\n' for game in games))
        file.write(APP / 'assets/rows.txt', 'assets/rows.txt')  # (tools/android_rows.py)
        for picture in make_pictures(WORK / 'intro'):
            file.write(picture, f'assets/intro/{picture.name}', compress_type=zipfile.ZIP_STORED)
        for border in sorted((slugbuild.P / 'parts/engine/borders').glob('*.png')):
            file.write(border, f'assets/borders/{border.name}')
        file.write(make_shaders(WORK / 'shaders.zip'), 'assets/shaders.zip', compress_type=zipfile.ZIP_STORED)
        for name, text in licences().items():
            file.write(text, f'assets/licences/{name}', compress_type=zipfile.ZIP_DEFLATED)
        if 'mslugxx' in games:  # The tables its scenery is made from (XxFiles.java)
            for table in sorted((slugbuild.OUT / 'xx').iterdir()):
                file.write(table, f'assets/xx/{table.name}', compress_type=zipfile.ZIP_DEFLATED)
        names = [name for game in games for name in MORE.get(game, ())]
        if (slugbuild.OUT / 'liblibrashader.so').exists():
            names += ['liblibrashader.so', 'libc++_shared.so']
        else:
            print('no liblibrashader.so: the games have no shaders')
        more = [slugbuild.OUT / name for name in dict.fromkeys(names)]
        # Not compressed, and aligned below: Android loads a library from the APK as it lies there
        for library in (android_sets.make(WORK / 'sets'), SDL / 'lib/libSDL2.so', SDL3 / 'lib/libSDL3.so', *games.values(), *more):
            file.write(library, f'lib/arm64-v8a/{library.name}', compress_type=zipfile.ZIP_STORED)
    aligned = WORK / 'aligned.apk'
    run(tools / 'zipalign', '-f', '-P', '16', '4', apk, aligned)
    return aligned


def sign(tools, apk, out):
    if RELEASE:  # (the password is read by the tool itself: not on a command line)
        run('java', '-jar', tools / 'lib/apksigner.jar', 'sign', '--ks', RELEASE / 'gunrun-release.keystore', '--ks-type', 'PKCS12',
            '--ks-key-alias', 'gunrun', '--ks-pass', f"file:{RELEASE / 'password.txt'}", '--out', out, apk)
        return
    if not KEY.exists():
        run('keytool', '-genkeypair', '-keystore', KEY, '-storepass', 'android', '-keypass', 'android', '-alias',
            'gunrun', '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=GunRun local build')
    run('java', '-jar', tools / 'lib/apksigner.jar', 'sign', '--ks', KEY, '--ks-pass', 'pass:android', '--key-pass', 'pass:android', '--out',
        out, apk)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out', type=Path, default=slugbuild.OUT / 'GunRun.apk')
    parser.add_argument('--repair', type=int, default=0, help='1, 2 ...: the app alone again, for the same version')
    options = parser.parse_args()
    out = options.out
    libraries = {game: slugbuild.OUT / f'lib{game}.so' for game in GAMES}
    games = {game: library for game, library in libraries.items() if library.exists()}
    if not games:
        sys.exit(f'no game in {slugbuild.OUT}: games12/build.py makes them')
    for needed in (SDL / 'lib/libSDL2.so', SDL / 'java', SDL3 / 'lib/libSDL3.so', SDL3 / 'java'):
        if not needed.exists():
            sys.exit(f'missing: {needed}')
    sdk = android_sdk()
    tools = newest(sdk / 'build-tools')
    sign(tools, make_apk(tools, newest(sdk / 'platforms') / 'android.jar', games, *version(options.repair)), out)
    print(f'{out}: {out.stat().st_size} bytes, {" ".join(games)}')


if __name__ == '__main__':
    main()
