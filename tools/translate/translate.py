"""translate.py GAME OUT [--roms FOLDER]: a game's program translated into C, into the folder OUT (never into slug-src: it is made from the game). GAME: 1 2 2t x 3 4 5.
What the builds use lies in slug-private/translated/GAME; the places the code was seen to reach (only addresses, found by running the games for a long time) lie in entries/GAME beside this file. 3, 4 and 5 also need slug-private/translate/GAME, which programs.py makes from the player's ROMs.
1, 2, 2t, x: the toolkit's translator (lib/toolkitN/tools/m68krecomp), built here first; reads the ROMs in --roms (the zips, or the files unpacked). Then the instructions the wide picture rewrites are left to the interpreter,
and every instruction is written once (dedupe.py). 3, 4, 5: recomp.py (upstream's, with --interpret) for the 68000 and upstream's recompz80.py for the sound program, whose bytes are then
replaced by a hash of them (z80_tables)."""
import argparse,re,shutil,subprocess,sys,zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H.parent));import slugbuild as B
S,P=B.S,B.P;IN=P/'translate';E=H/'entries';R=S/'ready'
a=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter);a.add_argument('game',choices=['1','2','2t','x','3','4','5']);a.add_argument('out');a.add_argument('--roms')
def run(*c):
    r=subprocess.run([str(x) for x in c],capture_output=True,text=True)
    if r.returncode:raise SystemExit(f'{Path(str(c[0])).name}: {r.stdout[-500:]} {r.stderr[-1500:]}')
    return r.stdout+r.stderr
SITES={'1':(),'2':(0x4a34,0x4c9c,0x4f08,0x89b4,0x8ba0),'2t':(0x4a34,0x4c9c,0x4f08,0x89b4,0x8ba0),'x':(0x1b972,0x1bd24,0x1c0e0,0x1c596,0x1e78a,0x1e952,0x1ea54,0x1ebbc,0x1c256,0x1edba,0x1edc4)} # (shot limits: rewritten in the program for the wide picture)
HITS=(0x77ce4,0x77fde,0x781e4) # (2 and 2 Turbo: what touches what is counted wider in Full width, ms2_hits in games12/ms2/bounds2.inc)
def hits(t):
    k=0
    for a in HITS:
        for at,old,new in((0,'(uint16_t)0x0u','(uint16_t)-ms2_hit_side'),(0x1e,'(uint16_t)0x140u','(uint16_t)(0x140+2*ms2_hit_side)'),(0x26,'(uint16_t)0x140u','(uint16_t)(0x140+2*ms2_hit_side)'),(0x2e,'(uint16_t)0x140u','(uint16_t)(0x140+2*ms2_hit_side)'),(0x54,', 4)',', ms2_hit_side?5:4)'),(0x58,', 4)',', ms2_hit_side?5:4)')):
            i=t.find('L_%06X:;\n    { NG_INSN('%(a+at)) if at!=0x2e else t.find('\n    { NG_INSN(8); uint16_t v = (uint16_t)0x140u;',t.find('L_%06X:;\n'%(a+0x2a))) if 'L_%06X:;\n'%(a+0x2a) in t else -1 # (the third has no label of its own everywhere)
            if i<0:continue
            j=t.index('\n',i+12);l=t[i:j];assert l.count(old)==1,l
            l=l.replace(old,new).replace('{ NG_INSN','{ extern int ms2_hit_side; NG_INSN')
            if at>=0x54:assert l.count('ng_cycles += 8;')==1;l=l.replace('ng_cycles += 8;','ng_cycles += ms2_hit_side?10:8;')
            t=t[:i]+l+t[j:];k+=1
    return t,k
ZIPS={'1':('neogeo','mslug'),'2':('neogeo','mslug2'),'2t':('neogeo','mslug2','mslug2t'),'x':('neogeo','mslugx')}
def unpack(g,roms,o):
    """the ROM files of a game from its zips (a later zip's files count); 2 Turbo's program under the name the translator reads"""
    o.mkdir(parents=True);z=[Path(roms)/f'{n}.zip' for n in ZIPS[g]];z=[x for x in z if x.exists()]
    for x in z:
        with zipfile.ZipFile(x) as f:
            for i in f.infolist():
                if not i.is_dir():(o/Path(i.filename.replace('\\','/')).name).write_bytes(f.read(i))
    if g=='2t' and (o/'941-p1.p1').exists():shutil.copyfile(o/'941-p1.p1',o/'241-p1.p1')
    return o if z else Path(roms)
def toolkit(g,out,roms):
    n=1 if g=='1' else 2;K=S/f'lib/toolkit{n}';M=K/'ext/musashi';own=R/f'toolkit{n}';w=out/'work';b=B.Build('translator-'+g,w);raw=w/'raw'
    cnf='-DMUSASHI_CNF="ng_musashi_conf.h"';inc=['-I'+str(x) for x in(K/'include',K/'src',K/'tools/m68krecomp',M,str(K)+'-gen')];f=['-w','-O2','-DNDEBUG','-std=gnu11',cnf,*inc]
    o=[b.cc(K/f'tools/m68krecomp/{x}.c',f) for x in('decode','emit','recomp')]+[b.cc(K/'src/romload.c',f)]+([b.cc(R/'x/generator.c',f)] if g=='x' else [b.cc(own/'recomp_main.c',f),b.cc(own/'game.c',f)]);b.wait()
    stub=w/'stub.c';stub.write_text('void ms2_interpreted_column(unsigned a,unsigned b,unsigned c,unsigned d,unsigned e,unsigned f,unsigned g){}\n');exe=w/'translator.exe';shutil.rmtree(w/'roms',ignore_errors=True);roms=unpack(g,roms,w/'roms')
    run('clang',*o,*([stub] if g!='2' and g!='2t' else []),B.OBJECTS/f'toolkit{n}/libmusashi.a','-lm','-o',exe);raw.mkdir(exist_ok=True)
    print(run(exe,'--rom-path',Path(roms).resolve(),'--out',raw,'--files','16',*([] if g=='x' else ['--entries',E/('1' if g=='1' else '2')/'68000.txt']))[-300:].strip())
    for p in sorted(raw.glob('recomp_*.c')):
        t=p.read_text()
        if g=='x':t=re.sub(r'L_([0-9A-F]{6}): /\* [0-9A-F]{6}: cmpi.w +#\$5000, D2 \*/',lambda m:m[0]+' { extern void xsubmit(unsigned,const unsigned*,const unsigned*);xsubmit(0x'+m[1]+',CPU.d,CPU.a); }' if 0xa18a<=int(m[1],16)<=0x100dc else m[0],t) # (where the game hands over its sprites)
        if p.name=='recomp_table.c' and SITES[g]:
            t,k=re.subn(r'(?m)^\s*\{0x(?:'+'|'.join('%06X'%x for x in SITES[g])+r')u, r_[0-9A-F]+\},\n','',t);t=re.sub(r'ng_recomp_count = (\d+)',lambda m:'ng_recomp_count = %d'%(int(m[1])-k),t)
        elif SITES[g]:
            for x in SITES[g]:t=re.sub(r'(?m)^(L_%06X:.*\n)'%x,lambda m:m[1]+'    { CPU.pc = 0x%06Xu; return; }\n'%x,t)
        p.write_text(t)
    print(run(sys.executable,H/'dedupe.py',raw,out)[-300:].strip());shutil.rmtree(w)
    if g in('2','2t'):
        n=0
        for p in sorted(out.glob('recomp_*.c')):
            b=p.read_bytes();t,k=hits(b.decode());n+=k
            if k:p.write_bytes(t.encode())
        assert n==18,n
def z80_tables(d):
    """the checks of the player's sound ROM: by a hash instead of its bytes (ready/345/native_z80.h)"""
    for f in d.glob('z80_*table.cpp'):
        s=f.read_text('utf8')
        if 'kBytes[]' not in s:continue
        m=re.search(r'static const uint8_t kBytes\[\] = \{(.*?)\n\};\n',s,re.S);v=[int(x,0) for x in re.findall(r'0x[0-9A-Fa-f]+',m[1])]
        n=sum((y or 65536)-x for x,y in((int(x,0),int(y,0)) for x,y in re.findall(r'\{(\w+), (\w+)\}',s[s.index('kRanges[] = {'):m.start()])));assert n==len(v),(n,len(v))
        h=0xCBF29CE484222325
        for x in v:h=((h^x)*0x100000001B3)&(1<<64)-1
        s=s[:m.start()]+s[m.end():];assert s.count(', kBytes}')==1;f.write_text(s.replace(', kBytes}',', 0x%016Xull}'%h),'utf8')
def engine(g,out):
    I=IN/g;A,Z=out/'68k',out/'z80';A.mkdir(parents=True,exist_ok=True);Z.mkdir(exist_ok=True);U=S/'lib/neogecomp';w=out/'work';w.mkdir(exist_ok=True)
    if not(I/'program.bin').exists():raise SystemExit(f'{I/"program.bin"} is not there: programs.py ROMS {g} makes it')
    G=('guesses.txt','guesses_bios.txt')
    for f in G:
        if(I/f).exists():shutil.copyfile(I/f,w/f) # (what the translator guessed the last time: it takes some minutes, and it does it again when the lists have changed)
    e=['--entries',E/g/'68000.txt','--out',A];z=['--limit','8000','--entries',E/g/'z80.txt','--out',Z]
    J=[[H/'recomp.py','--program',I/'program.bin',*e,'--guess',w/'guesses.txt','--hook-sources',U/f'games/mslug{g}/src','--interpret',H/f'interpret{g}.txt'],[H/'recomp.py','--program',I/'bios.bin','--base','C00000','--name','bios',*e,'--guess',w/'guesses_bios.txt'],
       *([U/'tools/z80/recompz80.py','--program',I/f'{n}.bin','--name',n,*z] for n in('m1','sm1'))]
    with ThreadPoolExecutor(2) as x:
        for r in x.map(lambda j:run(sys.executable,*j),J):print(r.strip().split('\n')[-1][:200])
    for f in G:shutil.copyfile(w/f,I/f)
    z80_tables(Z);shutil.rmtree(w)
if __name__=='__main__':
    a=a.parse_args();out=Path(a.out).resolve()
    if S in out.parents:raise SystemExit('not into slug-src: what comes out is made from the game')
    if a.game in'12tx' and not a.roms:raise SystemExit('--roms: the folder with the game\'s ROM files')
    out.mkdir(parents=True,exist_ok=True);toolkit(a.game,out,a.roms) if a.game in('1','2','2t','x') else engine(a.game,out);print(a.game,len(list(out.rglob('*.c*'))),'files in',out)
