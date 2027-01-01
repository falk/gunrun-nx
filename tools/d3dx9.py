"""d3dx9.py OUT: D3DX9_43.dll (shared/shaders/d3dx9), the small stand-in librashader.dll needs beside it on Windows"""
import os,subprocess,sys
from pathlib import Path
S=Path(__file__).resolve().parents[1];L=Path(os.environ.get('SLUG_LLVM') or S.parent/'llvm-mingw-20250613-ucrt-x86_64/bin')
subprocess.run([str(L/'x86_64-w64-mingw32-clang'),'-Os','-s','-shared','-nostdlib','-Wl,-e,DllMainCRTStartup','-Wl,--no-insert-timestamp','-o',sys.argv[1],str(S/'shared/shaders/d3dx9/d3dx9_43.c')],check=True)
