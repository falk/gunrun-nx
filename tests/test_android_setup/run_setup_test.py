"""Checks what the Android app tells the games about their settings, on a PC with a JDK. Setup.java has no Android in
it."""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / 'android/src/local/gunrun'

with tempfile.TemporaryDirectory() as folder:
    subprocess.run(['javac', '-d', folder, SOURCE / 'Setup.java', HERE / 'SetupTest.java'], check=True)
    result = subprocess.run(['java', '-cp', folder, 'local.gunrun.SetupTest']).returncode
print('Setup test:', 'FAIL' if result else 'PASS')
sys.exit(result)
