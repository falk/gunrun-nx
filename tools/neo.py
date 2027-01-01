"""Makes the ROM sets GunRun reads (mslug.zip, mslug3.zip ...) from .neo files, one file for a whole cartridge.

    tools/neo.py FROM [TO]

FROM: a .neo file, or a folder with some. TO: where the zips go, without it roms/ in this repository, which git leaves
alone. Which game a file is stands in its header. Of several versions of a game (AES, MVS, JAMMA) the one GunRun knows
is taken: every chip has to have the CRC-32 in docs/ROMS.md, or no zip is written. A zip that is there stays.
neogeo.zip is not in a .neo file: it has to be put there by hand. The work is done by tools/neo/neo.cpp, built here
first; the .neo files are only read. Needed: clang++ or g++. CXX says which, without it the one the other tools use
(docs/BUILDING.md) or one on the PATH.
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
# The cartridge's number (NGH) in the header
SETS = {0x201: 'mslug', 0x241: 'mslug2', 0x250: 'mslugx', 0x256: 'mslug3', 0x263: 'mslug4'}


def number(file):
    """The cartridge's number, None if it isn't a .neo file"""
    with open(file, 'rb') as opened:
        header = opened.read(0x30)
    return int.from_bytes(header[0x28:0x2C], 'little') if len(header) == 0x30 and header[:4] == b'NEO\1' else None


def compiler():
    tools = os.environ.get('SLUG_LLVM', HERE.parents[1] / 'llvm-mingw-20250613-ucrt-x86_64/bin')
    found = (os.environ.get('CXX') or shutil.which('clang++', path=str(tools)) or shutil.which('clang++')
             or shutil.which('g++'))
    return found or sys.exit('A C++ compiler is needed: clang++ or g++. CXX=... says where it is')


def build(folder):
    program = Path(folder) / ('neo.exe' if os.name == 'nt' else 'neo')
    more = ['-static'] if os.name == 'nt' else ['-pthread']  # (Windows: the compiler's libraries aren't on the PATH)
    # (SDKROOT: set but empty, it stops a Mac's compiler)
    environment = {name: value for name, value in os.environ.items() if name != 'SDKROOT' or value}
    done = subprocess.run([compiler(), '-std=c++20', '-O2', *more, str(HERE / 'neo/neo.cpp'), '-o', str(program)],
                          env=environment)
    return program if done.returncode == 0 else sys.exit('tools/neo/neo.cpp could not be built')


def names():
    """The chips' names in docs/ROMS.md by their CRC-32: the translators look for some by name"""
    listed = re.findall(r'^\| `(\S+)` \| `([0-9a-f]{8})` \|$', (HERE.parent / 'docs/ROMS.md').read_text('utf8'), re.M)
    return {int(crc, 16): name for name, crc in listed}


def pack(folder, target):
    """The chips in one zip, always with the same date"""
    part, listed = target.with_suffix('.part'), names()
    chips = {}
    for file in Path(folder).iterdir():
        data = file.read_bytes()
        chips[listed[zlib.crc32(data)]] = data
    with zipfile.ZipFile(part, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as packed:
        for name in sorted(chips):
            entry = zipfile.ZipInfo(name, (1996, 12, 24, 23, 32, 0))
            entry.compress_type = zipfile.ZIP_DEFLATED
            packed.writestr(entry, chips[name])
    os.replace(part, target)


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    source = Path(sys.argv[1])
    target = Path(sys.argv[2]) if len(sys.argv) == 3 else HERE.parent / 'roms'
    if not source.exists():
        sys.exit(f'{source}: not found')
    files = {}
    for file in sorted(source.glob('*.neo')) if source.is_dir() else [source]:
        if name := SETS.get(number(file)):
            files.setdefault(name, []).append(file)
    if not files:
        sys.exit(f'{source}: no .neo file of a Metal Slug game')
    target.mkdir(parents=True, exist_ok=True)
    missing = []
    with tempfile.TemporaryDirectory() as work:
        program = build(work)
        for name, versions in files.items():
            zipped = target / f'{name}.zip'
            if zipped.exists():
                print(f'{zipped.name}: there already')
                continue
            said = []
            for file in versions:
                with tempfile.TemporaryDirectory(dir=work) as chips:
                    done = subprocess.run([program, name, file, chips], capture_output=True, text=True)
                    if done.returncode == 0:
                        pack(chips, zipped)
                        count = len(done.stdout.splitlines())
                        print(f'{zipped.name}: {count} chips, all as in docs/ROMS.md, from {file.name}')
                        break
                    wrong = ', '.join(line.split()[0] for line in done.stdout.splitlines() if line.endswith('WRONG'))
                    said.append(f'  {file.name}: {done.stderr.strip() or "other chips than in docs/ROMS.md: " + wrong}')
            else:
                missing.append(name)
                print('\n'.join([f'{zipped.name}: not made', *said]))
    if not (target / 'neogeo.zip').exists():
        print(f'neogeo.zip is not in {target} yet, and every one of these games needs it (docs/ROMS.md)')
    sys.exit(bool(missing))


if __name__ == '__main__':
    main()
