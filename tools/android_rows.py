"""android_rows.py: makes android/assets/rows.txt, what the Android app's first screen offers for each game: the PC
launcher's rows, missions and bosses with their words, in English and French.

    SLUG_PC=<folder of the PC's GunRun> python tools/android_rows.py

Each game's program there prints its own rows (--list-features); tools/android_rows.cpp puts them in the launcher's
places (shared/slug_layout.h) with its words (shared/slug_help.h). To be run again when one of them has changed. The
result is in the repository, so the app is made without a PC build.
android/rows-fr.txt has the French texts that recomp-common/i18n_fr.h does not have. A text alone on its line is the
same in French.
CXX: the compiler for this PC (clang++).
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
GAMES = ('mslug', 'mslug2', 'mslugx', 'mslug3', 'mslug4', 'mslug5', 'mslug6', 'mslugxx')
QUIET = {'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy', 'SDL_AUDIO_DRIVER': 'dummy', 'SLUG_QUIET': '1'}


def main():
    if not os.environ.get('SLUG_PC'):
        sys.exit(__doc__)
    pc = Path(os.environ['SLUG_PC'])
    end = '.exe' if os.name == 'nt' else ''
    with tempfile.TemporaryDirectory() as made:
        made = Path(made)
        for game in GAMES:
            rows = subprocess.run([pc / (game + end), '--list-features'], check=True, stdout=subprocess.PIPE,
                                  env={**os.environ, **QUIET}, cwd=pc).stdout
            (made / f'{game}.txt').write_bytes(rows.replace(b'\r\n', b'\n'))
        tool = made / ('rows' + end)
        subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++17', '-static', '-I' + str(HERE / 'shared'),
                        '-I' + str(HERE / 'launcher/recomp-common'), HERE / 'tools/android_rows.cpp',
                        HERE / 'launcher/recomp-common/settings.cpp', '-o', tool], check=True)
        done = subprocess.run([tool, made], check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    lines = done.stdout.decode('utf-8').replace('\r\n', '\n').splitlines()
    known, missing = {}, []
    for line in (HERE / 'android/rows-fr.txt').read_text(encoding='utf-8').splitlines():
        text, _, french = line.partition('\t')
        known[text] = french or text
    for line in done.stderr.decode('utf-8').replace('\r\n', '\n').splitlines():
        text = line.partition('not in French: ')[2]
        if text not in known:
            missing.append(text)
        elif known[text] != text:
            lines.append(f'fr\t{text}\t{known[text]}')
    out = HERE / 'android/assets/rows.txt'
    out.parent.mkdir(exist_ok=True)
    out.write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
    print(f'{out}: {len(lines)} lines')
    if missing:
        sys.exit('not in French (android/rows-fr.txt):\n' + '\n'.join(missing))


if __name__ == '__main__':
    main()
