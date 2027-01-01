"""Checks the Android app's list of games and how it imports the player's sets, on a PC with a JDK.

    run_games_test.py [ZIP ...]

No ROM is needed: the test's own sets hold a few bytes, made to have the checksum of the real file. Zips named here are
imported too, and what is missing from them is shown.
The .7z part needs a C++ compiler (CXX), zlib (SLUG_ZLIB: a folder with libz.a) and a tar that writes .7z
(Windows has one); without them it is left out.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SOURCE = ROOT / 'android/src/local/gunrun'
# Where each program names its files
PROGRAMS = {'mslug': 'games12/ms1/ms1game.c', 'mslug2': 'ready/toolkit2/game.c', 'mslugx': 'ready/x/native.c'}
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('ok  ' if ok else 'FAIL', what)


def crc_table():
    table = []
    for value in range(256):
        for _ in range(8):
            value = value >> 1 ^ (0xEDB88320 if value & 1 else 0)
        table.append(value)
    return table


TABLE = crc_table()


def forged(text, wanted):
    """The text and four bytes more, with the checksum `wanted`"""
    data = text.encode()
    state = wanted ^ 0xFFFFFFFF
    for _ in range(4):
        index = next(i for i in range(256) if TABLE[i] >> 24 == state >> 24)
        state = (state ^ TABLE[index]) << 8 & 0xFFFFFFFF | index
    data += (state ^ zlib.crc32(data) ^ 0xFFFFFFFF).to_bytes(4, 'little')
    assert zlib.crc32(data) == wanted
    return data


def make_set(file, files, rename=lambda name: name, repeat=1, method=zipfile.ZIP_STORED):
    with zipfile.ZipFile(file, 'w', method) as archive:
        for name, crc in files.items():
            archive.writestr(rename(name), forged(name * repeat, int(crc, 16)))
        archive.writestr('readme.txt', 'not a game file')
    return file


def damage(file, name):
    """One byte of a file's data in the zip changed. The checksum in the zip stays the real one"""
    with zipfile.ZipFile(file) as archive:
        at = archive.getinfo(name).header_offset + 30 + len(name) + 3
    data = bytearray(file.read_bytes())
    data[at] ^= 0x55
    file.write_bytes(data)


def seven_zip_library(folder):
    """The app's .7z reader for this PC; None without the tools"""
    compiler, library = os.environ.get('CXX'), os.environ.get('SLUG_ZLIB')
    if os.name != 'nt' or not compiler or not library:
        return None
    common, jdk = ROOT / 'launcher/recomp-common', Path(shutil.which('javac')).resolve().parents[1] / 'include'
    made = folder / 'library'
    made.mkdir()
    flags = ['-O2', '-w', '-DZ7_PPMD_SUPPORT', '-DZ7_EXTRACT_ONLY', f'-I{common}', f'-I{ROOT / "lib/zlib"}', f'-I{jdk}',
             f'-I{jdk / "win32"}']
    plain = [str(file) for file in (common / 'lzma').glob('*.c')]
    subprocess.run([compiler, '-shared', '-static', *flags, str(ROOT / 'android/sets.cpp'),
                    str(common / 'archive.cpp'), '-x', 'c', *plain, '-x', 'none',
                    str(Path(library) / 'libz.a'), '-o', str(made / 'sets.dll')], check=True)
    return made


def seven_zip(folder, name, files, method='lzma2'):
    """Like make_set, as a .7z"""
    inside = folder / f'inside-{name}'
    inside.mkdir()
    for file, crc in files.items():
        (inside / file).write_bytes(forged(file * 20, int(crc, 16)))
    (inside / 'readme.txt').write_text('not a game file')
    tar = Path(os.environ['SystemRoot']) / 'System32/tar.exe'
    subprocess.run([tar, '--format', '7zip', '--options', f'7zip:compression={method}', '-cf', folder / name,
                    '-C', inside, '.'], check=True)
    return folder / name


def test(folder):
    subprocess.run(['javac', '-d', folder / 'classes', SOURCE / 'Games.java', SOURCE / 'RomImport.java',
                    SOURCE / 'RomCheck.java', SOURCE / 'SevenZip.java',
                    HERE / 'GamesTest.java'], check=True)

    library = seven_zip_library(folder)

    def java(*arguments):
        command = ['java', f'-Djava.library.path={library}', '-cp', folder / 'classes', 'local.gunrun.GamesTest', *arguments]
        return subprocess.run(command, check=True, capture_output=True, text=True).stdout

    sets = {}
    for line in java('list').splitlines():
        game, name, crc = line.split()
        if game == 'mslugxx':  # Not known by checksums (XxFiles.java)
            continue
        sets.setdefault(game, {})[name] = crc

    sections = (ROOT / 'docs/ROMS.md').read_text('utf8').split('\n## ')
    # (2 Turbo has one file of its own: the rest is Metal Slug 2's, and lies with it)
    own = {game: {n: c for n, c in files.items() if game != 'mslug2t' or c not in sets['mslug2'].values()}
           for game, files in sets.items()}
    for game, files in own.items():
        section = next(part for part in sections if f'{game}.zip' in part.split('\n')[0])
        listed = dict(re.findall(r'(?m)^\| `([^`]+)` \| `(\w{8})` \|', section))
        check(files == listed or game == 'mslug2t' and list(files.values()) == list(listed.values()),
              f'{game}: the files and checksums of docs/ROMS.md')
    for game, program in PROGRAMS.items():
        names = re.findall(r'"(2\d\d-[^"]+)"', (ROOT / program).read_text('utf8', errors='replace'))
        check(set(names) == set(sets[game]), f'{game}: the names {program} opens')

    def older(name):
        """As an older set names it, and in a folder"""
        return 'some folder/' + name.rsplit('.', 1)[0].upper() + '.BIN'

    zips = {game: make_set(folder / f'{game}.zip', files, older if game == 'mslug' else lambda name: name)
            for game, files in sets.items()}
    out = java('import', folder / 'all', *zips.values())
    count = sum(map(len, sets.values()))
    check(f'kept {count} unknown {len(sets)}' in out, 'every file is known by its checksum, others are left out')
    check(all(f'missing {game} 0' in out for game in sets), 'and then nothing is missing')
    places = {'neogeo': 'bios'}
    check(all((folder / 'all' / places.get(game, f'{game}/files') / name).is_file()
              for game, files in own.items() for name in files), 'each lies where the game opens it')
    check(not list((folder / 'all').glob('import.*')), 'nothing is left behind')

    x = sets['mslugx']
    picture, program = '250-c3.bin', '250-p1.bin'
    for method, how in ((zipfile.ZIP_STORED, ''), (zipfile.ZIP_DEFLATED, ' (compressed)')):
        hurt = make_set(folder / f'hurt{method}.zip', x, repeat=20, method=method)
        damage(hurt, picture)
        games = folder / f'hurt{method}'
        file = games / 'mslugx/files' / picture

        def whole():
            return zlib.crc32(file.read_bytes()) == int(x[picture], 16)

        out = java('import', games, hurt)
        check(f'kept {len(x) - 1} unknown 1 damaged [{picture}]' in out and f'mslugx 0 damaged [{picture}]' in out,
              'a damaged picture file is named and kept, with the others' + how)
        check(file.stat().st_size == len(forged(picture * 20, 0)), 'at the size the game expects' + how)
        out = java('import', games, zips['mslugx'])
        check('mslugx 0 damaged []' in out and whole(), 'an undamaged copy takes its place' + how)
        java('import', games, hurt)
        check(whole(), 'and is not replaced by the damaged one again' + how)
        damage(hurt, program)
        out = java('import', folder / f'program{method}', hurt)
        check('missing mslugx 1 ' in out, 'a damaged program is not kept' + how)

    (folder / 'not.zip').write_bytes(b'hello')
    out = java('import', folder / 'none', folder / 'not.zip')
    check('kept 0 unknown 0 damaged [] notzip 1' in out, 'a file that is no zip does no harm')
    check('said not.zip NOT_OPEN' in out, 'and is said so')

    def said(what, kind, *files):
        folder_now = folder / f'said{len(list(folder.glob("said*")))}'
        given = java('import', folder_now, *files).splitlines()
        check(f'said {kind}' in given, what + ('' if f'said {kind}' in given else f': {[l for l in given if l[:4] == "said"]}'))

    def part(name, files, **changes):
        place = folder / 'parts'
        place.mkdir(exist_ok=True)
        return make_set(place / name, {**files, **changes})

    three, turbo, six = sets['mslug3'], sets['mslug2t'], sets['mslug6']
    first, second = list(three)[:2]
    alone = {n: c for n, c in turbo.items() if c not in sets['mslug2'].values()}
    said('a whole set', 'mslug3.zip READY mslug3 +0', zips['neogeo'], zips['mslug3'])
    said('without neogeo.zip', 'mslug3.zip NEEDS_NEOGEO mslug3 +0', zips['mslug3'])
    said('neogeo.zip itself', 'neogeo.zip BOARD - +0', zips['neogeo'])
    fewer = {n: c for n, c in three.items() if n not in (first, second)}
    said('two files missing', f'mslug3.zip MISSING mslug3 {first}+1', zips['neogeo'], part('mslug3.zip', fewer))
    said('a file of another version', f'mslug3.zip OTHER_VERSION mslug3 {first}+0',
         part('mslug3.zip', {**three, first: '12345678'}))
    said('nothing of the game', 'mslug5.zip NONE mslug5 +0', part('mslug5.zip', {'a.bin': '12345678'}))
    said('another name', 'my game (1).zip NEEDS_NEOGEO mslug3 +0', part('my game (1).zip', three))
    said('only what is new in Turbo', 'mslug2t.zip TURBO_ALONE mslug2t +0', part('mslug2t.zip', alone))
    said('with Metal Slug 2', 'mslug2t.zip READY mslug2t +0', zips['neogeo'], part('mslug2t.zip', alone), zips['mslug2'])
    board = {n: c for n, c in six.items() if n == 'bios0.ic23'}
    game = {n: c for n, c in six.items() if n != 'bios0.ic23'}
    said('6 without its board', 'mslug6.zip NEEDS_AWBIOS mslug6 +0', part('mslug6.zip', game))
    said('6 in two parts', 'awbios.zip READY mslug6 +0', part('awbios.zip', board), part('mslug6.zip', game))
    program = next(n for n in three if 'p1' in n or 'pg1' in n)
    hurt = part('mslug3.zip', three)
    damage(hurt, program)
    said('a damaged file', f'mslug3.zip DAMAGED mslug3 {program}+0', zips['neogeo'], hurt)
    if library:
        place = folder / '7z'
        place.mkdir()
        for method in ('lzma1', 'lzma2', 'ppmd', 'copy'):
            whole = seven_zip(place, f'mslug3-{method}.7z', three, method)
            games = place / method
            out = java('import', games, zips['neogeo'], whole)
            check(f'said mslug3-{method}.7z READY mslug3 +0' in out and all(
                zlib.crc32((games / 'mslug3/files' / n).read_bytes()) == int(c, 16) for n, c in three.items()),
                f'a whole set as a .7z ({method})')
        check(not list(place.glob('*/import.*')), 'nothing is left behind by a .7z')
        said('a .7z with two files missing', f'less.7z MISSING mslug3 {first}+1', zips['neogeo'],
             seven_zip(place, 'less.7z', {**fewer}))
        hurt = place / 'mslug3-copy.7z'
        data = bytearray(hurt.read_bytes())
        data[data.index(forged(program * 20, int(three[program], 16))) + 3] ^= 0x55
        hurt.write_bytes(data)
        said('a damaged .7z', f'mslug3-copy.7z DAMAGED mslug3 {program}+0', zips['neogeo'], hurt)
        cut = place / 'cut.7z'
        cut.write_bytes(data[:len(data) // 2])
        said('half a .7z', 'cut.7z NOT_OPEN - +0', zips['neogeo'], cut)
    else:
        print('not tried: .7z')
    if sys.argv[1:]:
        print(java('import', folder / 'given', *(Path(name).resolve() for name in sys.argv[1:])))


with tempfile.TemporaryDirectory() as temporary:
    test(Path(temporary))
print('Android games test:', 'FAIL' if failed else 'PASS')
sys.exit(bool(failed))
