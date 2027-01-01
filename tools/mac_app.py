"""mac_app.py [--out FOLDER] [--six FOLDER] [--xx FOLDER]: puts GunRun.app together on a Mac, from what SLUG_TARGET=mac build_all.py made (SLUG_ARCH: which) and from slug-private/parts.
--six, --xx: folders with Metal Slug 6's and XX's programs and libraries for the Mac; all of each goes into engine/. FOLDER: without it slug-private/out/mac.
In the app: Contents/MacOS/GunRun, and in Contents/Resources all that lies beside the launcher elsewhere (engine/, the games' starters, intro/, licenses/), because only programs may lie in MacOS.
Each game but XX is an app of its own there, engine/NAME.app: macOS turns Game Mode on (in full screen, by itself) for apps in the games category, not for a plain program.
Beside the app: portable.txt, so settings and saves go to user/ there and the app itself is never written to. An app that is there already is replaced, user/ is left alone.
Signed for this Mac only (ad hoc). The first start on another Mac: right click, Open."""
import argparse,os,plistlib,shutil,subprocess,sys
from pathlib import Path
a=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter);a.add_argument('--out');a.add_argument('--six');a.add_argument('--xx');a=a.parse_args()
os.environ['SLUG_TARGET']='mac';sys.path.insert(0,str(Path(__file__).resolve().parent));import slugbuild as B
S,M=B.S,B.P/'parts';OUT=Path(a.out).resolve() if a.out else B.P/'out/mac';APP=OUT/'GunRun.app';C=APP/'Contents';R=C/'Resources';E=R/'engine'
if APP.exists():shutil.rmtree(APP)
(C/'MacOS').mkdir(parents=True);E.mkdir(parents=True);code=[]
def put(f,t,program=False):
    t.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(f,t)
    if program or t.suffix=='.dylib':t.chmod(0o755);code.append(t)
def program(f,t):put(f,t,True);subprocess.run(['strip','-x',str(t)],check=True)
NAMES={'mslug':'Metal Slug','mslug2':'Metal Slug 2','mslug2t':'Metal Slug 2 Turbo','mslugx':'Metal Slug X','mslug3':'Metal Slug 3','mslug4':'Metal Slug 4','mslug5':'Metal Slug 5','ms6play':'Metal Slug 6'} # (XX's program looks for its files beside itself, so it stays a plain one)
apps={}
def game(g,put):
    """engine/g.app, with put() for the program. Its libraries stay in engine/, and the program looks for them there too. Info.plist and the icon: below"""
    apps[g]=E/(g+'.app');t=apps[g]/'Contents/MacOS'/g;put(t)
    subprocess.run(['install_name_tool','-add_rpath','@loader_path/../../..',str(t)],check=True,stderr=subprocess.DEVNULL) # (it warns that the signature is gone; signed below)
there=[g for g in('mslug','mslug2','mslug2t','mslugx','mslug3','mslug4','mslug5') if (B.OUT/g).exists()];go=B.OUT/'slug-go'
program(B.OUT/'GunRun',C/'MacOS/GunRun')
for g in there:
    game(g,lambda t:program(B.OUT/g,t))
    if g!='mslug2t':program(go,R/g)
SDK=B.X.SDK or B.P/'sdk/mac';put(SDK/'SDL3/lib/libSDL3.0.dylib',E/'libSDL3.0.dylib');put(SDK/'SDL2/lib/libSDL2-2.0.0.dylib',E/'libSDL2-2.0.0.dylib')
if (SDK/'librashader.dylib').exists():put(SDK/'librashader.dylib',E/'librashader.dylib')
else:print('no librashader.dylib: the games have no shaders')
MACHO={b'\xcf\xfa\xed\xfe',b'\xca\xfe\xba\xbe'}
for folder,g in((a.six,'mslug6'),(a.xx,'mslugxx')):
    if not folder:continue
    for f in sorted(Path(folder).rglob('*')):
        if f.is_file() and f.name!='.DS_Store':
            t=E/f.relative_to(folder)
            if t.name in NAMES and t.parent==E:game(t.name,lambda t:put(f,t,True))
            elif not t.exists():put(f,t,f.open('rb').read(4) in MACHO)
    program(go,R/g);there.append(g)
if a.xx and (M/'engine/xx').exists():shutil.copytree(M/'engine/xx',E/'xx',dirs_exist_ok=True)
for x in('shaders','borders','cheats'):
    if (M/'engine'/x).exists():shutil.copytree(M/'engine'/x,E/x,dirs_exist_ok=True)
for x in('intro','licenses'):shutil.copytree(M/x,R/x)
for x in[*M.glob('*.txt'),*M.glob('*.md')]:put(x,R/x.name)
put(S/'launcher/assets/icon/icon.icns',R/'icon.icns')
version=(S/'launcher/VERSION').read_text().split('\n')[0].strip()
(C/'Info.plist').write_bytes(plistlib.dumps({'CFBundleName':'GunRun','CFBundleDisplayName':'GunRun','CFBundleIdentifier':'local.gunrun','CFBundleExecutable':'GunRun','CFBundleIconFile':'icon','CFBundlePackageType':'APPL',
 'CFBundleInfoDictionaryVersion':'6.0','CFBundleShortVersionString':version.split('-')[0],'CFBundleVersion':version.split('-')[0],'LSMinimumSystemVersion':B.X.OLDEST,'LSApplicationCategoryType':'public.app-category.games','NSHighResolutionCapable':True,
 **{f'NS{x}UsageDescription':'GunRun looks for your ROM sets here and keeps your settings and saves beside the app.' for x in('DocumentsFolder','DownloadsFolder','DesktopFolder','RemovableVolumes')}})) # (macOS asks the player before an app may read there, and shows this)
(OUT/'portable.txt').touch()
for f in APP.rglob('.DS_Store'):f.unlink()
for g,x in apps.items(): # (as the app itself. 'parent': SDL gives the program engine/ as its own folder, where the shaders and borders are)
    put(R/'icon.icns',x/'Contents/Resources/icon.icns')
    (x/'Contents/Info.plist').write_bytes(plistlib.dumps({**plistlib.loads((C/'Info.plist').read_bytes()),'CFBundleName':NAMES[g],'CFBundleDisplayName':NAMES[g],'CFBundleIdentifier':'local.gunrun.'+g,'CFBundleExecutable':g,'LSSupportsGameMode':True,'SDL_FILESYSTEM_BASE_DIR_TYPE':'parent'}))
subprocess.run(['xattr','-cr',str(APP)],check=True)
for f in[*code,*apps.values()]:subprocess.run(['codesign','--force','--sign','-',str(f)],check=True)
subprocess.run(['codesign','--force','--sign','-',str(APP)],check=True);subprocess.run(['codesign','--verify','--deep','--strict',str(APP)],check=True)
bad=[]
for f in code: # (every library a program asks for is the system's or in engine/)
    for l in subprocess.run(['otool','-L',str(f)],capture_output=True,text=True,check=True).stdout.splitlines()[1:]:
        n=l.split()[0] if l.split() else ''
        if n.startswith(('/usr/lib/','/System/')) or n.startswith('@') and ((E/Path(n).name).exists() or (f.parent/Path(n).name).exists()) or not l.startswith('\t'):continue
        bad.append((f.name,n))
print(APP,sum(f.stat().st_size for f in APP.rglob('*') if f.is_file())>>20,'MB; games:',*there);sys.exit(f'libraries that are not there: {bad}' if bad else 0)
