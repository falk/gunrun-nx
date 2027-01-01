"""Builds Metal Slug 6 on a Mac, for tools/mac_app.py --six.

    tools/mac_six.py ROMS RELEASE

ROMS: the folder with your mslug6.zip, only read. RELEASE: a GunRun for Linux, unpacked. From its
engine/libms6_game.so only the addresses are taken where the game's pieces of code begin: the translator can't find
them all by itself, and there is no list of them here yet. The code itself is translated from your ROM, and has to
have the same checksums as the code the release was made from.

It gets the emulator core the patch in ms6/ is for (with git, the commit the patch names), puts ms6/ into it, builds
it, lets it start the game once, translates, and compiles that. Everything goes to slug-private/mac-ARCH/ms6; what the
app needs is in out/ there. Needed: Xcode's command line tools, cmake, ninja, tools/mac_sdl.py's libraries and
ready/objects.py neogecomp. What is made here is made from the game: don't publish it.
"""
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

S = Path(__file__).resolve().parents[1]
P = Path(os.environ.get('SLUG_PRIVATE', S.parent / 'slug-private')).resolve()
HOME = P / f'mac-{os.environ.get("SLUG_ARCH", "arm64")}' / 'ms6'
FLYCAST, OUT, GEN = HOME / 'flycast', HOME / 'out', HOME / 'gen'
# Of the project's submodules only what this build reads
MODULES = ('asio', 'libjuice', 'websocketpp', 'rcheevos', 'xbyak', 'luabridge', 'libchdr')


def run(*command, **more):
    subprocess.run([str(part) for part in command], check=True, **more)


def source():
    """The core at the patch's commit, with the patch and ms6/ in it"""
    patch = S / 'ms6/flycast.patch'
    url, commit = re.search(r'(https://\S+), commit ([0-9a-f]{40})', patch.read_text('utf8').split('\n')[0]).groups()
    stamp, state = HOME / 'source.txt', hashlib.sha256(patch.read_bytes()).hexdigest()
    if not stamp.exists() or stamp.read_text() != state:
        FLYCAST.mkdir(parents=True, exist_ok=True)
        run('git', 'init', '-q', cwd=FLYCAST)
        run('git', 'fetch', '-q', '--depth', '1', url, commit, cwd=FLYCAST)
        run('git', 'checkout', '-q', '-f', commit, cwd=FLYCAST)
        run('git', 'submodule', 'update', '-q', '--init', '--depth', '1', '--jobs', '4',
            *(f'core/deps/{module}' for module in MODULES), cwd=FLYCAST)
        run('git', 'apply', patch, cwd=FLYCAST)
        stamp.write_text(state)
    shutil.rmtree(FLYCAST / 'ms6', ignore_errors=True)
    shutil.copytree(S / 'ms6', FLYCAST / 'ms6')


def build(*parts):
    run('bash', FLYCAST / 'ms6/build.sh', OUT, *parts, env={
        **os.environ, 'SYSTEM': 'mac', 'SLUG': str(S), 'SLUG_PRIVATE': str(P), 'GEN': str(GEN),
        'JOBS': os.environ.get('JOBS', str(max(1, (os.cpu_count() or 4) - 1)))})


def blocks(library):
    """The table in the release's library, 24 bytes a piece: address, floating point mode, checksum, size, function"""
    data, best, at = library.read_bytes(), [], 0

    def piece(at):
        if at + 24 > len(data):
            return None
        address, mode, checksum, size = struct.unpack_from('<4I', data, at)
        return (address, mode, checksum, size) if address >> 24 in (0x8C, 0xAC) and not address & 1 and \
            not mode & ~0x1C0003 and 0 < size < 4096 else None
    while at + 24 <= len(data):
        found = []
        while one := piece(at + 24 * len(found)):
            found.append(one)
        best = max(best, found, key=len)
        at += 24 * len(found) or 4
    if len(best) < 10000:
        sys.exit(f"{library}: the game's table was not found in it")
    return best


def translate(roms, release):
    """The game's program as C++ in gen/"""
    wanted = blocks(release / 'engine/libms6_game.so')
    save, seeds = HOME / 'first', HOME / 'entries.txt'
    for folder in (save, GEN):
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
    seeds.write_text(''.join(f'{address:08x}\n' for address in sorted({piece[0] for piece in wanted})))

    def play(frames, **more):
        # (nothing translated yet: the slow way, by the interpreter)
        run(OUT / 'ms6play', '--roms', roms, '--save', save, '--settings', save / 'none.ini', '--nopace', '--mute',
            '--frames', frames, timeout=600, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            env={**os.environ, 'VNBA_AOT': '1', 'SLUG_QUIET': '1', **more})
    (OUT / 'libms6_game.dylib').unlink(missing_ok=True)
    play(600)  # (the board's own start, about 10 seconds; what comes after it is kept for the next starts)
    if not (save / 'ms6_boot.state').exists():
        sys.exit('the game did not start: is mslug6.zip complete, with bios0.ic23 in it?')
    play(5, VNBA_GENERATE=str(GEN), VNBA_AOT_DUMP=str(GEN / 'dump.cpp'), VNBA_AOT_STATIC=str(seeds),
         VNBA_AOT_STATIC_PTR='1', VNBA_AOT_STATIC_SZ1='1')
    (GEN / 'dump.cpp').unlink()
    made = {(int(a, 16), int(b, 16), int(c, 16), int(d)) for a, b, c, d in
            re.findall(r'\{ 0x(\w{8})u, 0x(\w{6})u, 0x(\w{8})u, (\d+)u,', (GEN / 'aot_gen_table.cpp').read_text())}
    missing = set(wanted) - made
    print(len(made), 'pieces of code translated;', len(wanted) - len(missing), 'of', len(wanted),
          "of the release's are the same")
    if missing:
        sys.exit(f'{len(missing)} are missing or differ, the first at {min(missing)[0]:08X}: '
                 'another version of the game?')


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    roms, release = (Path(folder).resolve() for folder in sys.argv[1:])
    for file in (roms / 'mslug6.zip', release / 'engine/libms6_game.so'):
        if not file.exists():
            sys.exit(f'{file} is not there')
    if not os.environ.get('SDKROOT'):
        os.environ.pop('SDKROOT', None)  # (set but empty, it stops xcrun)
    source()
    build('core', 'player')
    translate(roms, release)
    build('game')
    print('put it into the app: tools/mac_app.py --six', OUT)


if __name__ == '__main__':
    main()
