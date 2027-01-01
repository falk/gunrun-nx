"""objects.py [SET ...] [again] [Nm]: builds the ready-made objects the games link into slug-private/objects, from slug-src and slug-private/translated.
Sets: neogecomp toolkit1 toolkit2 345 x (engines and libraries), 1 2 2t 3 4 5 (translated code; x: with its own bus). None named: all.
Built is what is not there yet, or was made from sources that have changed since (sources.json in each folder), or all with 'again'. With e.g. 4m it starts nothing new after 4 minutes: call it again to go on (the translated code takes about an hour in all).
Section steps for the training's saves are not done here but by the games' build scripts (tools/sections.py)."""
import hashlib,json,os,shutil,subprocess,sys,time
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path[:0]=[str(H.parent/'tools'),str(H.parent/'games345')]
import slugbuild as B
from calls import AT # (four translated files of 3, 4 and 5 get our calls and are compiled by games345/build.py)
Q=['-w'] # (no warnings about the engines' and the generated files)
S,P=B.S,B.P;L=S/'lib';N=L/'neogecomp';T=P/'translated';O=B.OBJECTS;end=[None]
def inc(*f):return ['-I'+str(x) for x in f]
def system(*f):return [y for x in f for y in('-isystem',x)]
def name(x): # a path that does not depend on where the folders lie
    x=str(x)
    for a,b in((S,'src/'),(P,'own/')):x=x.replace(str(a)+os.sep,b).replace(a.as_posix()+'/',b)
    return x.replace(os.sep,'/')
SHA={}
def sha(q):
    f=(S if q[:4]=='src/' else P)/q[4:]
    if q not in SHA:SHA[q]=hashlib.sha256(f.read_bytes()).hexdigest() if f.is_file() else None
    return SHA[q]
def resource(s,o):subprocess.run([str(B.BIN/'windres'),'-O','coff','-I',str(N),str(s),str(o)],check=True);return o
class Set:
    """the objects of one folder; jobs: (name, source, flags) are compiled, libraries: name -> jobs"""
    def __init__(self,name):self.name,self.dir=name,O/name;self.jobs,self.libs=[],{}
    def add(self,sources,flags,lib=None,full=True): # full: a.cpp -> a.cpp.obj, else a.obj; a source may come with its own object name: (name, source)
        for s in sources:
            n,s=s if isinstance(s,tuple) else (None,Path(s));(self.libs.setdefault(lib,[]) if lib else self.jobs).append((n or (s.name if full else s.stem)+'.obj',s,flags))
    def build(self,again):
        self.dir.mkdir(parents=True,exist_ok=True);late=lambda:end[0] and time.time()>end[0];left=made=0;note=self.dir/'sources.json';notes=json.loads(note.read_text()) if note.exists() else {}
        for lib,jobs in[(None,self.jobs),*self.libs.items()]:
            if not jobs:continue
            k=lib or 'objects';n=notes.get(k,{});flags=hashlib.sha256(repr([(o,name(s),[name(x) for x in f]) for o,s,f in jobs]).encode()).hexdigest();there=[self.dir/f'lib{lib}.a'] if lib else [self.dir/o for o,*_ in jobs]
            if again or n.get('flags')!=flags or any(sha(q)!=h for q,h in n['read'].items()): # (asked for, made another way, or something they were made from has changed since)
                for o in there:o.unlink(missing_ok=True)
                n={'flags':flags,'read':{}}
            todo=[q for q,o in zip(jobs,there) if not o.exists()] if not lib else jobs if not there[0].exists() else []
            if lib and todo and late():left+=1;continue
            if not todo:continue
            b=B.Build(self.name+'-'+k,B.OUT/'ready');o=[]
            for m,s,f in todo:
                if not lib and late():left+=1;continue
                steps,wraps=B.X.ready(self.name,m) if B.MAC else ((),None);o.append(resource(s,b.obj/m) if s.suffix=='.rc' else b.cc(s,[*f,*Q],m,steps,wraps))
            b.wait();n['read'].update({q:sha(q) for q in sorted({name(x) for x in b.read}) if q[:4] in('src/','own/')})
            if lib:o=[b.lib(lib,o)]
            for x in o:os.replace(x,self.dir/x.name)
            made+=len(o);shutil.rmtree(b.obj);notes[k]=n;note.write_text(json.dumps(notes,indent=0))
        print(f'{self.name}: {made} made'+(f', {left} still to do' if left else ', complete'),flush=True);return left
Z=L/'zlib'
def engine(*defines,o='-O3',extra=(),before=(),std=True,warn=()):return ['-DNEOGECOMP_68K',*defines,*before,*inc(N/'machine',N/'recomp-common'),*extra,*system(Z),o,'-DNDEBUG',*(['-std=gnu++20'] if std else []),'-Wall','-Wextra','-Wno-unused-parameter',*warn]
# Not in the libraries, because every game brings its own: the engine's menu.cpp (and main.cpp, shading.cpp), toolkit 1's neogeo.c and video.c, toolkit 2's neogeo.c and exec.c
def neogecomp():
    t=Set('neogecomp');port=['-DNEOGECOMP_INTERPRETED_BUILD=1','-DRECOMP_MENU_BUTTON_DEFAULT="guide"','-DRECOMP_VERSION="0.4.0-beta.1"'];x=inc(B.SDL3/'include',N/'third_party',L/'faac/include',L/'switchres')
    t.add([N/f'port/{f}.cpp' for f in 'match_replay user_cheats scene video_record crash_log gpu_base gpu_neo netplay touch soundtrack'.split()]+[N/f'recomp-common/{f}.cpp' for f in('launcher/src/online','launcher/src/run_program')],engine(*port,extra=x))
    t.add([N/'port/decoders.cpp'],engine(*port,extra=x,warn=['-w']));B.LINUX or B.MAC or B.ANDROID or t.add([H/'345/icon.rc'],[])
    t.add([N/'games/mslug3/src/game.cpp',*[N/f'runtime/{f}.cpp' for f in 'features board_settings fight beat shmup runngun sports'.split()],N/'recomp-common/settings.cpp'],engine(),'neogecomp_game')
    t.add([N/'runtime/romset.cpp',*[N/f'machine/{f}.cpp' for f in 'm68k neogeo neogeo_cart neogeo_video neogeo_sound soundtrack z80'.split()]],engine(),'neogecomp_machine');t.add([N/f'third_party/{f}.cpp' for f in('ymfm_opn','ymfm_ssg','ymfm_adpcm')],engine(warn=['-w']),'neogecomp_machine');t.add([N/'runtime/recomp68k.cpp',N/'runtime/recomp_z80.cpp'],engine(),'neogecomp_machine')
    t.add([N/f'runtime/{f}.cpp' for f in('no_blocks68k','no_bios68k','no_z80_blocks')],engine(),'neogecomp_gen')
    t.add([N/'runtime/game_config.cpp'],engine(before=inc(L/'neogecomp-gen')),'neogecomp_game_config')
    a=lambda std:['-DNEOGECOMP_68K','-DZ7_EXTRACT_ONLY','-DZ7_PPMD_SUPPORT',*inc(N/'recomp-common'),*system(Z),'-O3','-DNDEBUG',*std,'-Wall','-Wextra','-Wno-unused-parameter']
    t.add([N/'recomp-common/archive.cpp'],a(['-std=gnu++20']),'recomp_archive')
    t.add([N/f'recomp-common/lzma/{f}.c' for f in '7zAlloc 7zArcIn 7zBuf 7zCrc 7zCrcOpt 7zDec 7zStream Bcj2 Bra Bra86 BraIA64 CpuArch Delta Lzma2Dec LzmaDec Ppmd7 Ppmd7Dec'.split()],a([]),'recomp_archive')
    t.add([N/'port/encoders.c',N/'port/encoders_mp4.c',*[L/f'faac/libfaac/{f}.c' for f in 'bitstream blockswitch channels cpu_compute faac fft filtbank frame huff2 huffdata quantize ratecontrol resample sbr sbr_analysis sbr_bitstream sbr_tables stereo tns util'.split()]],
        ['-DH264E_SVC_API=0','-DH264E_VUI_BT709=1','-DNDEBUG','-DNEOGECOMP_68K',*inc(N/'third_party',L/'faac/include',L/'faac/libfaac'),'-O3','-DNDEBUG','-w','-include',N/'port/faac_config.h'],'video_encoders')
    return t
MU='-DMUSASHI_CNF="ng_musashi_conf.h"'
def kit(n):K=L/f'toolkit{n}';return K,L/f'toolkit{n}-gen',K/'ext/musashi'
def kitinc(n): # what the toolkit's own files are compiled with
    K,G,M=kit(n);return [MU,'-DNG_HAVE_SDL',*inc(K/'include',K/'src',K/'ext/stb',K/'ext/font8x8',M,G,K/'ext/z80'),*system(K/'ext/ymfm/src',B.SDL2/'include/SDL2')]
def codeinc(n,first,gen): # what a game's own files and the translated code are compiled with
    K,G,M=kit(n);return [*inc(first,gen,K/'include',M,G,K/'src',K/'ext/z80'),*system(K/'ext/ymfm/src',B.SDL2/'include/SDL2')]
def toolkit(n):
    t=Set(f'toolkit{n}');K,G,M=kit(n);own=H/f'toolkit{n}';c=['-O0','-DNDEBUG','-std=gnu11']
    t.add([own/'main.c'],['-DMSLUG_HAVE_RECOMP',MU,*codeinc(n,own,T/str(n)),*c])
    k=[*kitinc(n),*c,'-Wall','-Wextra'];s=lambda *f:[K/f'src/{x}.c' for x in f];cpp=[*kitinc(n),'-O2','-DNDEBUG','-std=gnu++14']
    if n==1: # (its own sound and main loop, from the launcher's first days; the names in the library are older than the files')
        l='arcade1';t.add([('arcade1exec.c.obj',own/'exec.c'),*s('cpu','bus','lspc','io'),('arcade1audio.c.obj',own/'audio.c')],k,l);t.add([('arcade1ym2610.cpp.obj',own/'ym2610.cpp')],cpp,l)
    else:l='neogeorecomp';t.add([*s('cpu','bus','lspc','video'),own/'io.c',*s('audio')],k,l);t.add([K/'src/ym2610.cpp'],cpp,l)
    t.add(s('platform','romload','window_sdl'),k,l)
    t.add([M/'m68kcpu.c',M/'m68kdasm.c',M/'softfloat/softfloat.c',G/'m68kops.c',K/'src/musashi_glue.c'],[MU,*inc(M,G,K/'src'),*c,'-w'],'musashi')
    t.add([K/f'ext/ymfm/src/ymfm_{f}.cpp' for f in('opn','adpcm','ssg','misc')],[*system(K/'ext/ymfm/src'),'-O2','-DNDEBUG','-std=gnu++14'],'ymfm')
    t.add([K/'ext/z80/z80.c'],[*inc(K/'ext/z80'),*c],'z80core');return t
def translated12(g):
    t=Set(g);n=1 if g=='1' else 2;t.add(sorted((T/g).glob('recomp_*.c')),['-std=gnu11','-Oz','-fno-strict-aliasing','-fwrapv','-DNDEBUG','-DMSLUG_HAVE_RECOMP',MU,*codeinc(n,H/f'toolkit{n}',T/g)],full=False)
    if g in('2','2t'):t.add([('game.o',H/'toolkit2/game.c')],['-std=gnu11','-O0','-DNDEBUG','-DMSLUG_HAVE_RECOMP',MU,*codeinc(2,H/'toolkit2',T/g)])
    if g=='x':
        for f,o in(('bus','-O2'),('native','-O0'),('m68kops','-O0')):t.add([(f+'.o',H/f'x/{f}.c')],['-std=gnu11',o,'-w','-DNDEBUG',*kitinc(2)])
    return t
RUN=N/'runtime'
def common345():
    t=Set('345');t.add([('cart.obj',H/'345/neogeo_cart.cpp'),H/'345/recomp_z80.cpp'],engine(extra=inc(H/'345',RUN)),full=False);return t
def translated345(g):
    t=Set(g);A,Q=T/g/'68k',T/g/'z80';more=inc(RUN,A,Q)+['-Wno-unused-label','-Wno-unused-variable']
    t.add([f for f in sorted(A.glob('*.cpp')) if f.stem[7:] not in AT[g] or f.stem[:7]!='native_'],engine(o='-O2')+more,full=False)
    t.add([f for f in sorted(Q.glob('*.cpp')) if not f.name.endswith('table.cpp')],engine(o='-O2')+more,full=False)
    t.add(sorted(Q.glob('*table.cpp')),engine(before=inc(H/'345'),extra=inc(RUN,Q)),full=False) # (they know the sound program by a hash, not by its bytes: 345/native_z80.h)
    if g in'45':t.add([('config.obj',RUN/'game_config.cpp')],engine(before=inc(H/f'345/{g}',L/'neogecomp-gen')))
    return t
SETS={'neogecomp':neogecomp,'toolkit1':lambda:toolkit(1),'toolkit2':lambda:toolkit(2),'345':common345,**{g:(lambda g=g:translated12(g)) for g in('x','1','2','2t')},**{g:(lambda g=g:translated345(g)) for g in'345'}}
if __name__=='__main__':
    a=sys.argv[1:];m=[int(x[:-1]) for x in a if x[-1]=='m' and x[:-1].isdigit()]
    if m:end[0]=time.time()+60*m[0]
    left=[k for k in([x for x in a if x in SETS] or SETS) if SETS[k]().build('again' in a)];print('still to do: '+' '.join(left) if left else 'all there');sys.exit(3 if left else 0)
