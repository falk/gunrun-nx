"""Metal Slug XX in the Android app, on a PC with a JDK: what the app starts it with (GameXXActivity.java,
msxx/android/xxcopy.cpp) against what the PC's launcher gives it (launcher/slug/goxx.h), and the settings that come back
from the game's own menu. No game runs, and no ROM is needed: the game's program is one that only writes down what it
was given, and its files are empty ones.

    SLUG_PC=<folder of the PC's GunRun> CXX=<clang++> SLUG_ZLIB=<folder with libz.a> python run_xx_test.py [FILE ...]

Files named here (the player's own copy, the add-on) are brought in too, as the first screen does it, with the tables for
the scenery in the folder XX_TABLES.
"""
import filecmp
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SOURCE = ROOT / 'android/src/local/gunrun'
SPY = r'''
#include <cstdio>
#include <cstdlib>
#include <filesystem>
int main(int count, char **words) {
    namespace fs = std::filesystem;
    FILE *f = fopen(getenv("SPY_OUT"), "wb");
    for (int i = 1; i < count; i++) fprintf(f, "argument %s\n", words[i]);
    fclose(f);
    fs::copy_file("options.txt", getenv("SPY_OPTIONS"), fs::copy_options::overwrite_existing);
    fs::copy_file(getenv("SPY_NEXT"), "options.txt", fs::copy_options::overwrite_existing);
}
'''
# Enough of Android and of the app's other parts for the classes to load
STUBS = {
    'android.content.Intent': 'public class Intent { private final int start; public Intent(int start) { this.start = start; }'
                              ' public int getIntExtra(String name, int none) { return start; } }',
    'android.content.Context': 'public class Context { public java.io.File getFilesDir() { return null; }'
                               ' public String getPackageName() { return ""; }'
                               ' public android.content.pm.PackageManager getPackageManager() { return null; }'
                               ' public android.content.res.AssetManager getAssets() { return null; } }',
    'android.content.pm.PackageInfo': 'public class PackageInfo { public long lastUpdateTime;'
                                      ' public long getLongVersionCode() { return 0; } }',
    'android.content.pm.PackageManager': 'public class PackageManager {'
                                         ' public static class NameNotFoundException extends Exception {}'
                                         ' public PackageInfo getPackageInfo(String name, int flags)'
                                         ' throws NameNotFoundException { return null; } }',
    'android.content.res.AssetManager': 'public class AssetManager {'
                                        ' public String[] list(String name) { return null; }'
                                        ' public java.io.InputStream open(String name) { return null; } }',
    'android.os.Bundle': 'public class Bundle {}',
    'android.os.Process': 'public class Process { public static int myPid() { return 0; }'
                          ' public static void killProcess(int id) {} }',
    'android.util.Log': 'public class Log { public static int e(String tag, String text, Throwable why) {'
                        ' throw new AssertionError(text, why); } }',
    'android.view.KeyEvent': 'public class KeyEvent {}',
    'org.libsdl3.app.SDLActivity': '''public class SDLActivity extends android.content.Context {
    public android.content.Intent intent;
    protected Object mLayout;
    public android.content.Intent getIntent() { return intent; }
    protected void onCreate(android.os.Bundle saved) {}
    protected boolean onUnhandledMessage(int command, Object value) { return false; }
    protected void onActivityResult(int question, int how, android.content.Intent answer) {}
    public boolean dispatchKeyEvent(android.view.KeyEvent event) { return false; }
    protected void onDestroy() {}
    public void onWindowFocusChanged(boolean focus) {}
    protected String[] getLibraries() { return null; }
    protected String[] getArguments() { return null; }
    protected void main() {}
    protected String getMainSharedObject() { return null; }
    protected String getMainFunction() { return null; }
    public void finish() {}
    public static void onNativeKeyDown(int code) {}
    public static void onNativeKeyUp(int code) {}
    public static int nativeRunMain(String library, String function, Object arguments) { return 0; }
}''',
    'local.gunrun.GameMenu': '''class GameMenu {
    static final int MESSAGE = 1;
    static class Pad { void callsSlug(boolean on) {} }
    Pad pad = new Pad();
    boolean told(int command, Object value) { return false; }
    boolean back(android.view.KeyEvent event) { return false; }
}''',
    'local.gunrun.GameScreen': '''class GameScreen {
    static final String START = "start";
    interface Key { void key(int code, boolean down); }
    static void variable(String name, String value) {}
    static void useLanguage(Object screen) {}
    static void hideBars(Object screen) {}
    static GameMenu addControls(Object screen, Object layout, Key key) { return null; }
}''',
    'local.gunrun.Game3Activity': 'class Game3Activity { static java.io.File log(java.io.File home) {'
                                  ' return new java.io.File(home, "log.txt"); } }',
    'local.gunrun.Media': 'class Media { static void keep(Object screen, java.io.File games) {}'
                          ' static void answered(Object screen, java.io.File games, int question, Object answer) {} }',
    'local.gunrun.LauncherActivity': 'class LauncherActivity { static java.io.File gamesFolder(Object c) { return null; }'
                                     ' static java.io.File noteFile(Object c) { return null; }'
                                     ' static void leaveNote(Object c, String text) {} }'}
CHOICES = {'xx_difficulty': 3, 'xx_lives': 10, 'blood': 2, 'play_time': 4, 'continues': 2, 'xx_language': 8, 'boot': 2,
           'shape': 3, 'area': 2, 'picture': 2, 'integer_scale': 2, 'input_lag': 2, 'fps60': 2, 'volume': 11,
           'music_volume': 11, 'effects_volume': 11, 'screen_flashes': 2, 'boss_health': 2, 'sound_filter': 3,
           'custom_soundtrack': 3, 'mute_unfocused': 2, 'rapid_fire': 2, 'xx_frontal': 2, 'xx_rumble': 2,
           'pause_unfocused': 2, 'call_vehicle': 2}
STARTS = [(0, []), (78, ['--start', 'attack']), (80, ['--start', 'speedrun']), (81, ['--start', 'bossrush']),
          (84, ['--start', 'bossrush3']), (1302, ['--start', '3', '--from', '2']), (1500, ['--start', '5', '--from', '0'])]
# Not the phone's: the window, the keys; and the log, which the phone keeps elsewhere
NOT_HERE = ('--window_', '--pause_key', '--step_key', '--fast_forward_key', '--screenshot_key', '--debug_key', '--log_file')
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('ok  ' if ok else 'FAIL', what)


def library(made, compiler, zlib):
    common, jdk = ROOT / 'launcher/recomp-common', Path(shutil.which('javac')).resolve().parents[1] / 'include'
    flags = ['-O2', '-w', '-DZ7_PPMD_SUPPORT', '-DZ7_EXTRACT_ONLY', f'-I{common}', f'-I{ROOT / "launcher/slug"}',
             f'-I{ROOT / "shared"}', f'-I{ROOT / "lib/zlib"}', f'-I{jdk}', f'-I{jdk / "win32"}', '-D_CRT_SECURE_NO_WARNINGS']
    plain = []
    for file in (common / 'lzma').glob('*.c'):
        plain.append(str(made / f'{file.stem}.o'))
        subprocess.run([compiler, '-x', 'c', *flags, '-c', str(file), '-o', plain[-1]], check=True)
    for name, own in (('xxcopy', [ROOT / 'msxx/android/xxcopy.cpp', common / 'settings.cpp']),
                      ('sets', [ROOT / 'android/sets.cpp'])):
        subprocess.run([compiler, '-shared', '-static', '-std=c++20', *flags, *map(str, own), str(common / 'archive.cpp'),
                        *plain, str(Path(zlib) / 'libz.a'), '-o', str(made / f'{name}.dll')], check=True)
    (made / 'empty.c').write_text('int nothing;')
    subprocess.run([compiler, '-x', 'c', '-shared', str(made / 'empty.c'), '-o', str(made / 'c++_shared.dll')], check=True)


def features(file):
    """The settings in it, with what stands for the usual choice left out"""
    section, found = '', {}
    for line in file.read_text('utf8').splitlines():
        if line.startswith('['):
            section = line
        elif '=' in line:
            name, _, value = (part.strip() for part in line.partition('='))
            if value not in ('0', 'off', 'false') and section != '[window]':
                found[section, name] = value
    return found


def test(made):
    compiler, pc = os.environ.get('CXX', 'clang++'), Path(os.environ['SLUG_PC'])
    library(made, compiler, os.environ['SLUG_ZLIB'])
    for name, text in STUBS.items():
        package, _, plain = name.rpartition('.')
        file = made / 'stubs' / package.replace('.', '/') / f'{plain}.java'
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(f'package {package};\n{text}')
    subprocess.run(['javac', '-d', made / 'classes', '-sourcepath', made / 'stubs', *(SOURCE / f'{name}.java' for name in (
        'GameXXActivity', 'XxFiles', 'Setup', 'Games', 'RomImport', 'SevenZip')), HERE / 'XxTest.java'], check=True)

    def java(*words):
        return subprocess.run(['java', f'-Djava.library.path={made}', '-cp', made / 'classes', 'local.gunrun.XxTest', *words],
                              check=True, stdout=subprocess.PIPE, encoding='utf8', errors='replace').stdout

    (made / 'pc/engine').mkdir(parents=True)
    (made / 'spy.cpp').write_text(SPY)
    shutil.copy(pc / 'mslugxx.exe', made / 'pc')
    subprocess.run([compiler, '-static', '-std=c++17', made / 'spy.cpp', '-o', made / 'pc/engine/metalslugxx.exe'], check=True)
    (made / 'none.txt').write_text('widescreen=true\n')
    random.seed(20)
    runs, wanted, environment = [], [], {k: v for k, v in os.environ.items() if not k.startswith(('SLUG_', 'MSXX_'))}
    environment |= {'SPY_OUT': str(made / 'spy.txt'), 'SLUG_ALONE': '1', 'SLUG_QUIET': '1', 'MSXX_HIDDEN': '1'}
    for number in range(42):
        start, words = STARTS[number % len(STARTS)]
        text = '[features]\n' + ''.join(
            f'{name}={random.randrange(count) if number >= len(STARTS) else 0}\n' for name, count in CHOICES.items())
        text += f'hdr={random.choice(["off", "subtle", "strong"])}\n'
        text += '\n[gamepad1]\ncoin=none\n[gamepad2]\ncoin = back\n' + ('b1=leftshoulder\n' if number % 2 else '')
        # (the PC moves the buttons of its own older versions' files; the app has no such files)
        text += '[buttons]\nusual=2\nhotkeys=1\n'
        text += '[controllers]\n0123=1\n' if number % 3 == 0 else ''
        folder, phone = made / f'pc-{number}', made / f'phone-{number}'
        for place in (folder, phone):
            (place / 'game/media').mkdir(parents=True)
            (place / 'game/default.xex').write_bytes(b'XEX2' + bytes(16) + struct.pack('>III', 1, 0x10100, 0x8242CF68))
            (place / 'game/media/__gmdat.xzp').touch()
            (place / 'game/media/xui.xzp').touch()
            (place / 'saves/wide').mkdir(parents=True)
            (place / 'saves/wide/ready').write_text('0')
            (place / 'settings.ini').write_text(text)
        rom = made / 'mslugxx.zip'
        rom.touch()
        # What the game's menu is said to have changed: the options of an earlier start
        following = made / f'options-{random.randrange(number)}.txt' if number > 7 else made / 'none.txt'
        environment |= {'SPY_OPTIONS': str(made / f'options-{number}.txt'), 'SPY_NEXT': str(following)}
        (made / 'spy.txt').unlink(missing_ok=True)
        subprocess.run([made / 'pc/mslugxx.exe', '--rom', rom, '--folder', folder, '--fullscreen', *words],
                       env=environment, check=True, timeout=60)
        lines = (made / 'spy.txt').read_text('utf8').splitlines()
        lines += ['option ' + line for line in (made / f'options-{number}.txt').read_text('utf8').splitlines()]
        wanted.append({line.replace(str(folder), 'HOME').replace('\\', '/') for line in lines
                       if not line[9:].startswith(NOT_HERE)})
        runs.append(f'{phone}|{start}|{following}')
    (made / 'runs.txt').write_text('\n'.join(runs))
    given = java('starts', made / 'runs.txt').split('START\n')[1:]
    check(len(given) == len(runs), 'every start was made')
    wrong, back, values = [], [], 0
    for number, (block, right) in enumerate(zip(given, wanted)):
        ours = {line.replace(str(made / f'phone-{number}'), 'HOME').replace('\\', '/') for line in block.splitlines()
                if not line[9:].startswith(NOT_HERE)}
        values += len(right)
        if ours != right:
            wrong.append((number, 'only phone', sorted(ours - right), 'only PC', sorted(right - ours)))
        pc_now, phone_now = features(made / f'pc-{number}/settings.ini'), features(made / f'phone-{number}/settings.ini')
        values += len(pc_now)
        if pc_now != phone_now:
            back.append((number, 'only phone', sorted(phone_now.items() - pc_now.items()), 'only PC', sorted(pc_now.items() - phone_now.items())))
    check(not wrong, f'{len(runs)} starts: arguments and options.txt as on the PC')
    check(not back, f'settings.ini after the game as on the PC ({values} values compared)')
    for one in (wrong + back)[:6]:
        print('    ', *one)

    if not sys.argv[1:]:
        return
    tables = Path(os.environ['XX_TABLES'])

    def bring(home, *files):
        out = java('import', made / home, tables, *files)
        check(not list((made / home).glob('import.*')), f'{home}: nothing is left behind')
        return dict(line[5:].rsplit(': ', 1) for line in out.splitlines() if line.startswith('told '))

    files = [Path(name).resolve() for name in sys.argv[1:]]
    for name, told in bring('brought', *files).items():
        check(told in ('game', 'leona'), f'{name}: {told}')
    game = made / 'brought/mslugxx/game'
    if (game / 'default.xex').is_file():
        tar = Path(os.environ['SystemRoot']) / 'System32/tar.exe'
        for name, form in (('folder.zip', 'zip'), ('folder.7z', '7zip')):
            subprocess.run([tar, '--format', form, '-cf', made / name, '-C', game.parent, 'game'], check=True)
            told = bring(f'from-{form}', made / name)[name]
            again = made / f'from-{form}/mslugxx/game'
            same = all((again / file.relative_to(game)).is_file() and filecmp.cmp(file, again / file.relative_to(game), False)
                       for file in game.rglob('*') if file.is_file())
            check(told == 'game' and same, f'the unpacked game in a {form}: {told}')


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
    test(Path(temporary))
print('Android XX test:', 'FAIL' if failed else 'PASS')
sys.exit(bool(failed))
