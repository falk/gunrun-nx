"""Writes the list of files that GunRun's update checker reads, beside a release's download:

    python tools/update_list.py GunRun-v1.0.3-Windows-x64.zip GunRun-v1.0.3-Linux-x64.tar.gz

makes update-windows-x64.txt and update-linux-x86_64.txt (from GunRun-v1.0.6-Linux-arm64.tar.gz update-linux-arm64.txt; and from GunRun-v1.0.3-macOS-arm64.zip and -macOS-x86_64.zip,
which have GunRun.app at their top, update-macos-arm64.txt and update-macos-x86_64.txt). They go into the same release as the downloads. A release
without them isn't offered by the update checker. (The format: launcher/recomp-common/launcher/src/update.h)
"""
import hashlib
import re
import sys
import tarfile
import zipfile
from pathlib import Path

# The player's to delete: an update doesn't bring them back. (Without portable.txt, settings are kept in the account's folder)
LEFT_ALONE = ('portable.txt', 'roms/')


def files_of(archive):
    if archive.suffix == '.zip':
        with zipfile.ZipFile(archive) as package:
            for entry in package.infolist():
                mode = entry.external_attr >> 16  # (0 when the file was packed on Windows)
                if mode & 0o170000 == 0o120000:
                    sys.exit(f'{archive.name}: {entry.filename} is a link, and an update only knows files')
                if not entry.is_dir() and not entry.filename.startswith('__MACOSX/'):
                    yield entry.filename, package.read(entry), bool(mode & 0o100)
    else:
        with tarfile.open(archive) as package:
            for entry in package:
                if entry.isfile():
                    yield entry.name, package.extractfile(entry).read(), bool(entry.mode & 0o100)
                elif not entry.isdir():
                    sys.exit(f'{archive.name}: {entry.name} is a link, and an update only knows files')


def write_list(archive):
    mac = re.search(r'-macOS-(arm64|x86_64)\.zip$', archive.name)
    platform = f'macos-{mac.group(1)}' if mac else 'windows-x64' if archive.suffix == '.zip' else 'linux-arm64' if '-Linux-arm64' in archive.name else 'linux-x86_64'
    version = re.search(r'-v([0-9][^-]*)-', archive.name).group(1)
    data = archive.read_bytes()
    entries, tops = [], set()
    for name, content, executable in files_of(archive):
        if mac and name.startswith(LEFT_ALONE):
            continue  # (beside the app)
        top, path = name.split('/', 1)
        tops.add(top)
        if not path.startswith(LEFT_ALONE):
            entries.append(f'file {hashlib.sha256(content).hexdigest()} {len(content)} {"x" if executable else "-"} {path}')
    if len(tops) != 1:
        sys.exit(f'{archive.name}: one folder is expected at its top, not {sorted(tops)}')
    lines = ['recomp-update 2', f'version {version}', f'archive {hashlib.sha256(data).hexdigest()} {len(data)} {archive.name}',
             f'top {tops.pop()}', *sorted(entries, key=lambda line: line.split(' ', 4)[4])]
    target = archive.with_name(f'update-{platform}.txt')
    target.write_bytes(('\n'.join(lines) + '\n').encode('utf8'))  # (write_text's newline is new in Python 3.10; the Mac has 3.9)
    print(f'{target.name}: {version}, {len(entries)} files')


for name in sys.argv[1:]:
    write_list(Path(name))
