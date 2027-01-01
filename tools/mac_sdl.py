"""mac_sdl.py FILE ...: on a Mac, takes the libraries for tools/mac.py out of the files their makers offer, into slug-private/sdk/mac (or SLUG_MAC_SDK):
SDL2-2.32.8.dmg -> SDL2/lib/libSDL2-2.0.0.dylib, SDL3-3.4.x.dmg -> SDL3/lib/libSDL3.0.dylib, librashader-*-macos-*.zip -> librashader.dylib.
The headers are slug-private/sdk's own, as on the other systems; on a computer that has none, the ones in the same file.
Each file known here is compared with its SHA-256 first. Nothing is downloaded and nothing is installed."""
import hashlib,os,platform,re,shutil,subprocess,sys,tempfile,zipfile
from pathlib import Path
KNOWN={'SDL2-2.32.8.dmg':'de07f71cc85cd8909c977e105c4f2ca419abd09b981c347e003592186caf6fa0','SDL3-3.4.22.dmg':'9f5e89a9280b25ed82fc74f647d56fc75e5aac10da3e79851db43c9725365231',
 'librashader-aarch64-macos-v0.12.0-optimized.zip':'49808004a4904f6a99e0231092dcfdfe52b7b61f68430a4c9f1e165749c4c90e','librashader-x86_64-macos-v0.12.0-optimized.zip':'8b2a50cefacf4073e8fa4757bec30242a788068c4096a580d94430688c184767'}
P=Path(os.environ.get('SLUG_PRIVATE',Path(__file__).resolve().parents[2]/'slug-private')).resolve();D=Path(os.environ.get('SLUG_MAC_SDK',P/'sdk/mac')).resolve();run=lambda *c:subprocess.run([*map(str,c)],check=True,stdout=subprocess.DEVNULL)
def take(a,b):
    """a library -> b, only the part for this kind of Mac, under the name our programs ask for, signed again for this Mac"""
    have=subprocess.run(['lipo','-archs',str(a)],capture_output=True,text=True).stdout.split();want=os.environ.get('SLUG_ARCH') or platform.machine()
    if want not in have:sys.exit(f'{b.name}: this one is for {" ".join(have)}, not for {want}') # (librashader 0.12.0: the file named x86_64 holds the arm64 library)
    b.parent.mkdir(parents=True,exist_ok=True);b.unlink(missing_ok=True);run('lipo',a,'-thin',want,'-output',b) if len(have)>1 else shutil.copyfile(a,b);b.chmod(0o755);run('install_name_tool','-id','@rpath/'+b.name,b);run('codesign','--force','--sign','-',b);print(b,'for',subprocess.run(['lipo','-archs',str(b)],capture_output=True,text=True).stdout.strip())
for f in map(Path,sys.argv[1:]):
    h=hashlib.sha256(f.read_bytes()).hexdigest()
    if KNOWN.get(f.name,h)!=h:sys.exit(f'{f.name} is not the file it should be: {h}')
    print(f.name,'as its maker published it' if f.name in KNOWN else 'NOT KNOWN HERE, taken as it is: '+h)
    with tempfile.TemporaryDirectory() as t:
        t=Path(t)
        if f.suffix=='.dmg':
            n=f.name[:4];assert n in('SDL2','SDL3'),f.name;run('hdiutil','attach','-nobrowse','-readonly','-mountpoint',t/'dmg',f)
            try:
                all_=[x for x in (t/'dmg').rglob(f'{n}.framework/Versions/A/{n}') if not any(w in str(x) for w in('ios','tvos','xros','watchos'))];assert len(all_)==1,all_
                take(all_[0],D/n/'lib'/{'SDL2':'libSDL2-2.0.0.dylib','SDL3':'libSDL3.0.dylib'}[n])
                shutil.rmtree(D/n/'include',ignore_errors=True);own=P/'sdk'/n/'include'
                if own.exists():shutil.copytree(own,D/n/'include')
                else:
                    shutil.copytree(all_[0].parent/'Headers',D/n/'include'/n)
                    for h in (D/n/'include'/n).glob('*.h') if n=='SDL2' else ():h.write_bytes(re.sub(rb'(#\s*include) <SDL2/(\w+\.h)>',rb'\1 "\2"',h.read_bytes())) # (a framework's name each other through it; ours are looked for in the folder itself)
            finally:run('hdiutil','detach',t/'dmg')
        else:
            with zipfile.ZipFile(f) as z:
                all_=[x for x in z.namelist() if x.endswith('.dylib') and '__MACOSX' not in x];assert len(all_)==1,z.namelist();(t/'one.dylib').write_bytes(z.read(all_[0]))
            take(t/'one.dylib',D/'librashader.dylib')
