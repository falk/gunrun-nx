"""sums.py OUT: the checksum of every source a build can read (slug-src without roms/, and slug-private without what is made there: objects/, out/, parts/, mac-ARCH/, linux/) -> OUT. build_all.py takes them before and after: the same, or it was not one state of the sources."""
import hashlib,sys
from pathlib import Path
S=Path(__file__).resolve().parents[1]
def sums(private):
    r={}
    for top,skip in((S,('roms','.git')),(Path(private),('objects','out','parts','mac-arm64','mac-x86_64','linux'))):
        for f in sorted(top.rglob('*')):
            p=f.relative_to(top).parts
            if f.is_file() and p[0] not in skip and '__pycache__' not in p:r[f'{top.name}/'+'/'.join(p)]=hashlib.sha256(f.read_bytes()).hexdigest()
    return r
if __name__=='__main__':
    sys.path.insert(0,str(S/'tools'));import slugbuild as B
    r=sums(B.P);Path(sys.argv[1]).write_text(''.join(f'{h} {n}\n' for n,h in r.items()),'utf8',newline='\n');print(len(r),'sources')
