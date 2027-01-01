"""pkgconfig.py: the few things cmake asks pkg-config for, answered from the .pc files of the Linux SDK (XX_SDK), whose folder is put before every path."""
import os, re, sys

SDK = os.environ['XX_SDK'].replace('\\', '/')
FOLDERS = [SDK + '/usr/lib/' + os.environ.get('XX_CPU', 'x86_64') + '-linux-gnu/pkgconfig', SDK + '/usr/share/pkgconfig', SDK + '/usr/lib/pkgconfig']


def load(name, seen={}):
    if name not in seen:
        seen[name] = None
        for d in FOLDERS:
            if os.path.isfile(f'{d}/{name}.pc'):
                var, key = {'pc_sysrootdir': '', 'pcfiledir': d}, {}
                fill = lambda s: re.sub(r'\$\{([^}]+)\}', lambda m: var.get(m[1], ''), s)
                for line in open(f'{d}/{name}.pc', encoding='utf8', errors='replace').read().replace('\\\n', ' ').split('\n'):
                    m = re.match(r'\s*([\w.]+)\s*([=:])\s*(.*?)\s*$', line)
                    if m:
                        (var if m[2] == '=' else key)[m[1]] = fill(m[3])
                seen[name] = (var, key)
                break
    return seen[name]


def wanted(text):
    return re.findall(r'([A-Za-z][\w.+-]*)\s*(?:(>=|<=|=|<|>|!=)\s*([\w.]+))?', text)


def number(v):
    return [int(x) for x in re.findall(r'\d+', v)]


def good(have, op, v):
    a, b = number(have), number(v)
    return {'>=': a >= b, '<=': a <= b, '=': a == b, '<': a < b, '>': a > b, '!=': a != b}[op]


def walk(names, out, missing):
    for name, op, v in names:
        p = load(name)
        if not p or op and not good(p[1].get('Version', '0'), op, v):
            missing.append(name)
        elif name not in out:
            out.append(name)
            walk(wanted(p[1].get('Requires', '')), out, missing)


args = [a for a in sys.argv[1:] if a.startswith('-')]
names = wanted(' '.join(a for a in sys.argv[1:] if not a.startswith('-')))
if '--version' in args:
    sys.exit(print('0.29.2'))
found, missing = [], []
walk(names, found, missing)
if missing:
    if '--print-errors' in args or '--errors-to-stdout' in args:
        print('not in the SDK: ' + ' '.join(missing), file=sys.stdout if '--errors-to-stdout' in args else sys.stderr)
    sys.exit(1)
for a in args:
    if a == '--modversion':
        for n in names:
            print(load(n[0])[1].get('Version', ''))
    if a.startswith('--variable='):
        print(load(names[0][0])[0].get(a[11:], ''))
# (the compiler's own folder is left out, as pkg-config does: named by hand it would come before the C++ library's)
cflags = [f for f in ' '.join(load(n)[1].get('Cflags', '') for n in found).split() if f not in ('-I/usr/include', '-I/usr/include/')]
libs = ' '.join(load(n)[1].get('Libs', '') for n in found).split()
place = lambda f: f[:2] + SDK + f[2:] if f[:3] in ('-I/', '-L/') else f
out = []
for a in args:
    if a in ('--cflags', '--cflags-only-I'):
        out += [place(f) for f in cflags if f.startswith('-I')]
    if a in ('--cflags', '--cflags-only-other'):
        out += [f for f in cflags if not f.startswith('-I')]
    if a in ('--libs', '--libs-only-L'):
        out += [place(f) for f in libs if f.startswith('-L')]
    if a in ('--libs', '--libs-only-l'):
        out += [f for f in libs if f.startswith('-l')]
    if a in ('--libs', '--libs-only-other'):
        out += [f for f in libs if f[:2] not in ('-l', '-L')]
if any(a.startswith(('--cflags', '--libs')) for a in args):
    print(' '.join(dict.fromkeys(out)))
