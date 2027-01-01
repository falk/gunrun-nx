"""linux.py: what slugbuild.py needs to build for Linux with the same clang (SLUG_TARGET=linux). SLUG_ARCH: x86_64 (without it) or arm64.
Only the headers and libraries of Steam Runtime 3 "sniper" are needed: SLUG_SYSROOT, else ../linux-sdk/sniper (arm64: sniper-arm64).
The C++ library is gcc 14's, linked in; the system's libgcc_s and libc are used (nothing newer than glibc 2.31).
The section steps (what tools/sections.py does to Windows objects): the sections with a game's variables get a name of their own, and the linker puts each such name in one stretch, in the order of the link:
the objects with the marks (shared/slug_keep_lo.c ..., slug_tls_lo.c ...) stand before and behind the others there."""
import os,re,shutil,struct
from pathlib import Path
ARCH=os.environ.get('SLUG_ARCH','x86_64');assert ARCH in('x86_64','arm64'),ARCH
ARM=ARCH=='arm64';SYS='aarch64-linux-gnu' if ARM else 'x86_64-linux-gnu';NAME='linux-arm64' if ARM else 'linux' # (NAME: the folder for objects and programs)
ROOT=Path(os.environ.get('SLUG_SYSROOT','../linux-sdk/sniper'+('-arm64' if ARM else ''))).resolve();FOLDERS=[ROOT]
G14=ROOT/f'usr/lib/gcc-14/lib/gcc/{SYS}/14';LIBS=ROOT/f'usr/lib/{SYS}'
# SDL 2, which 1, 2 and X use. Valve's ARM package has no classic one, only the one that works through SDL 3: SLUG_LINUX_SDL2 is a folder with
# SDL 2 built from its own source (include/SDL2 and lib/libSDL2-2.0.so.0)
OWN2=Path(os.environ['SLUG_LINUX_SDL2']).resolve() if os.environ.get('SLUG_LINUX_SDL2') else None
if OWN2:FOLDERS.append(OWN2)
CLASSIC=OWN2/'lib/libSDL2-2.0.so.0' if OWN2 else LIBS/('libSDL2-2.0.so.0' if ARM else 'sdl2-classic/libSDL2-2.0.so.0')
TARGET=[f'--target={SYS}',f'--sysroot={ROOT.as_posix()}',f'--gcc-install-dir={G14.as_posix()}']
COMPILE=[*TARGET,'-fdata-sections']      # (each variable a section of its own: SIDES chooses by name)
# ARM: no a*b+c in one step and no merged globals, as in tools/mac.py; and a plain char has a sign, as on every other system here (Linux on ARM is the exception)
if ARM:COMPILE+=['-ffp-contract=off','-mno-global-merge','-fsigned-char']
class Sdk: # (looks like slug-private/sdk/SDLx: a folder with include/ in it)
    def __init__(self,sub):self.sub=sub
    def __truediv__(self,x):return OWN2/'include/SDL2' if OWN2 and x=='include/SDL2' else ROOT/'usr/include'/(self.sub if x=='include' else {'include/SDL2':'SDL2'}[x])
SDL2,SDL3=Sdk('.'),Sdk('.')
# (65536: on ARM a page of memory has 4, 16 or 64 KB, whatever the system chose; a program made for less does not start)
def link(obj): # libgcc_s and libgcc_eh are missing in gcc 14's folder, and gcc 10's whole folder would give gcc 10's C++ library
    d=Path(obj)/'gcc';d.mkdir(exist_ok=True);shutil.copy(ROOT/f'lib/{SYS}/libgcc_s.so.1',d/'libgcc_s.so')
    return [*TARGET,'-fuse-ld=lld','-L'+d.as_posix(),'-static-libstdc++','-Wl,-rpath,$ORIGIN','-Wl,--as-needed','-Wl,-z,relro',*(['-Wl,-z,max-page-size=65536'] if ARM else []),'-Wl,--build-id=none','-Wl,-s' if os.environ.get('SLUG_STRIP') else '-Wl,--strip-debug']
# ELF objects: section headers renamed in place, the new names in a new table of names at the end of the file.
KEEP_DATA,KEEP_BSS,KEEP_TLS,OWN='slugkeep','slugkeepb','slugtls','slugv6' # (slugtls: named in the source, games345/slug_one_copy.h)
def groups(b): # what a section belongs to if it is an inline variable's: ' ' and its name
    so=struct.unpack_from('<Q',b,40)[0];n=struct.unpack_from('<H',b,60)[0];h=[struct.unpack_from('<IIQQQQIIQQ',b,so+64*i) for i in range(n)];out={}
    for x in h:
        if x[1]!=17:continue
        t=h[x[6]];s=h[t[6]];k=s[4]+struct.unpack_from('<I',b,t[4]+24*x[7])[0]
        for i in struct.unpack_from(f'<{x[5]//4-1}I',b,x[4]+4):out[i]=' '+b[k:b.index(b'\0',k)].decode()
    return out
def rename(b,choose,moved=None):
    """choose(name, thread's own, empty) -> the new name or None"""
    b=bytearray(b);assert b[:5]==b'\x7fELF\x02';own=groups(b)
    so=struct.unpack_from('<Q',b,40)[0];n,si=struct.unpack_from('<HH',b,60)[0:2];h=lambda i:so+64*i
    at,size=struct.unpack_from('<QQ',b,h(si)+24);table=bytearray(b[at:at+size]);new={}
    for i in range(1,n):
        k,ty,fl=struct.unpack_from('<IIQ',b,h(i));name=table[k:table.index(b'\0',k)].decode()+own.get(i,'')
        if ty not in(1,8) or not fl&1:continue                 # (only variables: written, PROGBITS or NOBITS)
        t=choose(name,bool(fl&0x400),ty==8)
        if not t:continue
        if t not in new:new[t]=len(table);table+=t.encode()+b'\0'
        struct.pack_into('<I',b,h(i),new[t])
        if moved is not None:moved.append((name,struct.unpack_from('<Q',b,h(i)+32)[0]))
    if new:struct.pack_into('<QQ',b,h(si)+24,len(b),len(table));b+=table
    return bytes(b)
SIDES=re.compile(r'prepare|6memoryE|4wideE|5reach5shots|3padE')
def together(b): # the names of the variables the source itself puts into KEEP_TLS
    so=struct.unpack_from('<Q',b,40)[0];n,si=struct.unpack_from('<HH',b,60);h=[struct.unpack_from('<IIQQQQIIQQ',b,so+64*i) for i in range(n)]
    name=lambda k:b[k:b.index(b'\0',k)].decode();mine={i for i,x in enumerate(h) if name(h[si][4]+x[0])==KEEP_TLS};out=set()
    for t in h:
        if t[1]==2:
            for a in range(t[4],t[4]+t[5],24):
                k,_,_,i=struct.unpack_from('<IBBH',b,a)
                if i in mine and k:out.add(name(h[t[6]][4]+k))
    return out
def sides(b,moved=None): # (sections.py, sides)
    ours=together(b)
    def f(n,tls,empty):
        if n.startswith('.bss._ZGV') and '_Z'+n.split()[0][9:] in ours and '4fillE' not in n:return KEEP_BSS # (whether one is made yet goes with it)
        if n.split()[0]==KEEP_TLS:return '.data.fill' if '4fillE' in n else None # (it owns memory: copied by name)
        if tls:raise SystemExit('a variable for each thread: '+n)
        return KEEP_BSS if empty and SIDES.search(n) and '_ZGV' not in n else None
    return rename(b,f,moved)
def members(b): # of a library: (name, where, end)
    assert b[:8]==b'!<arch>\n';p=8;long=b''
    while p<len(b):
        n=b[p:p+16].decode().rstrip();z=int(b[p+48:p+58]);x=p+60
        if n=='//':long=b[x:x+z]
        elif n not in('/','/SYM64/'):
            if n[0]=='/':k=int(n[1:]);n=re.split(rb'[\n\0]',long[k:],maxsplit=1)[0].decode()
            yield n.rstrip('/'),x,x+z
        p=x+z+(z&1)
def all_data(n,tls,empty):
    n=n.split()[0]
    if tls:return None
    return KEEP_BSS if n=='.bss' or n.startswith('.bss.') else KEEP_DATA if n=='.data' or n.startswith('.data.') and not n.startswith('.data.rel.ro') else None
def gather(b,moved=None):return rename(b,all_data,moved)
def own(b): # (60fps in 1, 2 and X: video.c's variables in a block of their own; its ends: games12/60/fps60.h)
    moved=[];b=rename(b,lambda *x:OWN if all_data(*x) else None,moved);assert moved;return b
def library(b,names): # chosen members gathered; without the index of names (lld makes its own)
    head=lambda k,z:k.ljust(16)+b'0           0     0     644     '+str(z).encode().ljust(10)+b'`\n'
    long=bytearray();rows=[]
    for n,a,e in members(b):
        m=bytes(b[a:e]);n=n.replace('\\','/').split('/')[-1]
        if n in names:m=gather(m)
        k=(n+'/').encode()
        if len(k)>16:at=len(long);long+=k+b'\n';k=b'/%d'%at
        rows.append((k,m))
    out=b'!<arch>\n'
    if long:out+=head(b'//',len(long))+bytes(long)+(b'\n' if len(long)&1 else b'')
    for k,m in rows:out+=head(k,len(m))+m+(b'\n' if len(m)&1 else b'')
    return out
GAME={'bus.c.obj','io.c.obj','cpu.c.obj','audio.c.obj','arcade1audio.c.obj','m68kcpu.c.obj'} # (as in slugbuild.py)
STEPS={'sides':sides,'own':own,'gather':gather,'gather-lib':lambda b:library(b,GAME),'gather-lo':gather,'gather-hi':gather}
