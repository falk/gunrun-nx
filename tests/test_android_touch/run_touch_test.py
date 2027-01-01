"""Checks the Android app's touch controls on a PC with a JDK. TouchLayout.java and TouchStick.java have no Android in
them."""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / 'android/src/local/gunrun'

with tempfile.TemporaryDirectory() as folder:
    files = [SOURCE / 'TouchLayout.java', SOURCE / 'TouchStick.java', HERE / 'TouchLayoutTest.java']
    subprocess.run(['javac', '-d', folder, *files], check=True)
    result = subprocess.run(['java', '-cp', folder, 'local.gunrun.TouchLayoutTest']).returncode
print('Touch layout test:', 'FAIL' if result else 'PASS')
sys.exit(result)
