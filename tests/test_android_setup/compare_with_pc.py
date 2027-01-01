"""Compares what the Android app starts a game with (Setup.java) with what the PC's launcher gives it for the same
choices (launcher/slug/go.cpp): its variables, the folder of the saves and the arguments. No game runs, and no ROM is
needed: in a copy of the PC's folder, the games' programs are one that only writes down what it was given.

    SLUG_PC=<folder of the PC's GunRun> CXX=<clang++> python compare_with_pc.py [FOLDER for the copy]
"""
import itertools
import os
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / 'android/src/local/gunrun'
SPY = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
int main(int count, char **words) {
    FILE *f = fopen(getenv("SPY_OUT"), "wb");
    for (int i = 1; i < count; i++) fprintf(f, "argument %s\n", words[i]);
    for (char **e = environ; *e; e++)
        if (!strncmp(*e, "SLUG_", 5) || !strncmp(*e, "MSLUG_", 6) || !strncmp(*e, "NEOGEOMP_", 9)) fprintf(f, "%s\n", *e);
}
'''
PARTS = {
    'mslug': '201-c1.c1 201-c2.c2 201-c3.c3 201-c4.c4 201-m1.m1 201-p1.p1 201-s1.s1 201-v1.v1 201-v2.v2',
    'mslug2': '241-c1.c1 241-c2.c2 241-c3.c3 241-c4.c4 241-m1.m1 241-p1.p1 241-p2.sp2 241-s1.s1 241-v1.v1 241-v2.v2',
    'mslugx': ' '.join(f'250-{n}.bin' for n in 'c1 c2 c3 c4 c5 c6 m1 p1 p2 s1 v1 v2 v3'.split()),
    'mslug3': '', 'mslug4': '', 'mslug5': ''}
BIOS = '000-lo.lo sfix.sfix sm1.sm1 sp-s2.sp1'
# Not the phone's: the window, the folder for videos
NOT_HERE = {'SLUG_WINDOW', 'SLUG_WINDOW_SHAPE', 'SLUG_CAPTURES', 'SLUG_QUIET', 'SLUG_ALONE', 'SLUG_PC',
            # GameActivity gives it
            'SLUG_SETTINGS'}
CHOICES = {'shape': 3, 'area': 2, 'speed': 2, 'picture': 2, 'difficulty': 8, 'lives': 9, 'volume': 11, 'blood': 2,
           'continues': 2, 'play_time': 4, 'coins': 2, 'demo_sound': 2, 'how_to_play': 2, 'show_level': 3,
           'game_language': 4, 'boot': 2, 'console': 2}
# What the first screen passes on, and the launcher's words for it
STARTS = [(0, []), (78, ['--start', 'attack']), (80, ['--start', 'speedrun']), (81, ['--start', 'bossrush']),
          (84, ['--start', 'bossrush3']), (1302, ['--start', '3', '--from', '2']),
          (1500, ['--start', '5', '--from', '0']), (2007, ['--load', '7']), (2100, ['--load', '100'])]


def main():
    pc = Path(os.environ['SLUG_PC'])
    random.seed(6)
    with tempfile.TemporaryDirectory(dir=sys.argv[1] if len(sys.argv) > 1 else None) as made:
        made = Path(made)
        (made / 'pc/engine').mkdir(parents=True)
        (made / 'spy.cpp').write_text(SPY)
        subprocess.run([os.environ.get('CXX', 'clang++'), '-static', made / 'spy.cpp', '-o', made / 'spy.exe'], check=True)
        games = [*PARTS, 'mslug2t', 'mslug6']
        for game in games:
            if game != 'mslug2t':
                shutil.copy(pc / f'{game}.exe', made / 'pc')
            shutil.copy(made / 'spy.exe', made / 'pc/engine' / ('ms6play.exe' if game == 'mslug6' else f'{game}.exe'))
        runs, wanted = [], []
        environment = {k: v for k, v in os.environ.items() if not k.startswith(('SLUG_', 'NEOGEOMP_', 'MSLUG_'))}
        environment |= {'SPY_OUT': str(made / 'spy.txt'), 'SLUG_ALONE': '1', 'SLUG_QUIET': '1'}
        for game, number in itertools.product(games, range(40)):
            start, words = STARTS[number % len(STARTS)]
            settings = {name: random.randrange(count) if number >= len(STARTS) else 0 for name, count in CHOICES.items()}
            phone = made / f'phone{number}' / game
            folder = made / f'{game}-{number}'
            text = '[features]\n' + ''.join(f'{k}={v}\n' for k, v in settings.items() if k != 'console')
            text += 'system_mode_id=' + ('aes' if settings['console'] else 'mvs') + '\n'
            # (without a word about the coin the launcher gives it Select, for who had it there before the menu was)
            text += '\n[gamepad1]\ncoin=none\n[gamepad2]\ncoin = back\n' + ('b1=leftshoulder\n' if number % 2 else '')
            for place in (folder, phone / 'saves' if game == 'mslug6' else phone):
                place.mkdir(parents=True)
                (place / 'settings.ini').write_text(text)
            console = random.choice(['neo-epo.bin', 'neo-po.bin'])
            (phone.parent / 'bios').mkdir(exist_ok=True)
            for old in (phone.parent / 'bios').iterdir():
                console = old.name
            (phone.parent / 'bios' / console).touch()
            program = 'mslug2' if game == 'mslug2t' else game
            files = folder / 'files' / ('turbo' if game == 'mslug2t' else game)
            files.mkdir(parents=True)
            for name in (PARTS.get(program, '') + ' ' + BIOS + ' ' + console).split():
                (files / name).touch()
            rom = made / f'{program}.zip'
            rom.touch()
            (made / 'spy.txt').unlink(missing_ok=True)
            subprocess.run([made / f'pc/{program}.exe', '--rom', rom, '--folder', folder, '--fullscreen',
                            *(['--version', 'turbo'] if game == 'mslug2t' else []), *words],
                           env=environment, check=True, timeout=60)
            given = {}
            arguments = []
            for line in (made / 'spy.txt').read_text(encoding='utf-8').splitlines():
                if line.startswith('argument '):
                    arguments.append(line[9:])
                else:
                    name, _, value = line.partition('=')
                    given[name] = value.replace(str(folder), 'HOME').replace('\\', '/')
            if '--saves' in arguments:
                given['saves'] = Path(arguments[arguments.index('--saves') + 1]).name
                given['cpu'] = arguments[arguments.index('--cpu-speed') + 1]
            wanted.append({k: v for k, v in given.items() if k not in NOT_HERE and v})
            runs.append(f'{phone}|{game}|{start}|0')
        (made / 'runs.txt').write_text('\n'.join(runs))
        subprocess.run(['javac', '-d', made / 'classes', SOURCE / 'Setup.java', HERE / 'SetupDump.java'], check=True)
        dump = subprocess.run(['java', '-cp', made / 'classes', 'local.gunrun.SetupDump', made / 'runs.txt'], check=True,
                              stdout=subprocess.PIPE, encoding='utf-8').stdout
    failed = 0
    for run, block, right in zip(runs, dump.split('START ')[1:], wanted):
        home, game, *_ = run.split('|')
        ours = {}
        for line in block.splitlines()[1:]:
            name, _, value = line.partition('=')
            if line.startswith('saves '):
                if 'cpu' in right:
                    ours['saves'], ours['cpu'] = line.split()[1:]
            elif name != 'SLUG_PHONE':
                ours[name] = value.replace(home, 'HOME').replace('\\', '/')
        for name in sorted(ours.keys() | right.keys()):
            if ours.get(name) != right.get(name):
                failed += 1
                if failed < 40:
                    print(f'FAIL {run.split(os.sep)[-2]} {game}: {name} is {ours.get(name)}, on the PC {right.get(name)}')
    print(f'{len(runs)} starts, {sum(map(len, wanted))} values compared:', f'{failed} differ' if failed else 'all the same')
    sys.exit(bool(failed))


if __name__ == '__main__':
    main()
