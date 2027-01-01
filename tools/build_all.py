"""build_all.py [NAME ...] [--out FOLDER] [--sums LIST]: builds the ten programs (all, or the named: 1 2 2t x 3 4 5 launcher slug-go slug-crt) with their own build scripts
and says of each whether it is, byte for byte, the one in LIST (lines "sha256 name.exe"; without it slug-private/expected.txt). FOLDER: where the programs go, without it slug-private/out.
What is missing of the ready-made objects is built first (ready/objects.py; from nothing that takes about an hour)."""
import argparse,hashlib,os,subprocess,sys,time
from pathlib import Path
H=Path(__file__).resolve().parent;S=H.parent
PROGRAMS={'1':('mslug.exe','games12'),'2':('mslug2.exe','games12'),'2t':('mslug2t.exe','games12'),'x':('mslugx.exe','games12'),'3':('mslug3.exe','games345'),'4':('mslug4.exe','games345'),'5':('mslug5.exe','games345'),'launcher':('GunRun.exe','launcher'),'slug-go':('slug-go.exe','launcher'),'slug-crt':('slug-crt.exe','launcher')}
a=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter);a.add_argument('names',nargs='*');a.add_argument('--out');a.add_argument('--sums');a=a.parse_args()
if bad:=[n for n in a.names if n not in PROGRAMS]:sys.exit(f'not known: {bad}; there are {list(PROGRAMS)}')
MAC=os.environ.get('SLUG_TARGET')=='mac'
if MAC:PROGRAMS.pop('slug-crt') # (no CRT output there)
if a.out:os.environ['SLUG_OUT']=str(Path(a.out).resolve())
sys.path.insert(0,str(H));import slugbuild as B;from sums import sums
L=Path(a.sums) if a.sums else B.P/'expected.txt';want={l.split()[1]:l.split()[0] for l in L.read_text().splitlines() if l.strip()} if L.exists() else {}
def run(*c):return subprocess.run([sys.executable,*map(str,c)],capture_output=True,text=True,errors='replace')
if any(n not in('launcher','slug-go','slug-crt') for n in a.names or PROGRAMS):
    r=run(S/'ready/objects.py',*(['neogecomp','toolkit1','toolkit2','345',*(n for n in a.names if n in('1','2','2t','x','3','4','5'))] if a.names else [])) # (of the translated games only the named ones: nobody has to have all the ROMs)
    if r.returncode:sys.exit('the ready-made objects are not complete:\n'+(r.stdout+r.stderr)[-1500:])
if MAC:want={} # (nothing to compare with yet)
wrong=[];before=sums(B.P)
for n in a.names or PROGRAMS:
    e,d=PROGRAMS[n];e=e[:-4] if MAC else e;f=B.OUT/e;t=time.time();f.unlink(missing_ok=True);r=run(S/d/'build.py',n)
    if not f.exists():m='NOT BUILT\n'+(r.stdout+r.stderr)[-1500:]
    else:h=hashlib.sha256(f.read_bytes()).hexdigest();m='the same as in the list' if want.get(e)==h else f'built, but not in the list ({h})' if e not in want else f'DIFFERENT from the list: {h}'
    if m!='the same as in the list' and not(MAC and m[:5]=='built'):wrong.append(e)
    print(f'{e}: {m} ({time.time()-t:.0f} s)',flush=True)
now=sums(B.P);changed=[k for k in {*before,*now} if before.get(k)!=now.get(k)]
if changed:print('SOURCES CHANGED DURING THE BUILD: build again:',changed[:8])
print('ALL BUILT' if MAC and not wrong else 'ALL AS IN THE LIST' if not wrong else 'NOT as in the list: '+', '.join(wrong));sys.exit(bool(wrong or changed))
