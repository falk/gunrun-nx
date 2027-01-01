"""Checks how the Android app keeps shader presets as files, on a PC with a JDK."""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / 'android/src/local/gunrun'

with tempfile.TemporaryDirectory() as folder:
    subprocess.run(['javac', '-d', folder, SOURCE / 'Shaders.java', SOURCE / 'Setup.java', HERE / 'ShadersTest.java'], check=True)
    sys.exit(subprocess.run(['java', '-cp', folder, 'local.gunrun.ShadersTest', folder + '/t']).returncode)
