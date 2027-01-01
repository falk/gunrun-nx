"""Checks the settings, missions, saves and scores of the Android app's first screen, on a PC with a JDK."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parents[1] / 'android'
SOURCE = APP / 'src/local/gunrun'
FILES = ('Rows', 'Choices', 'Setup', 'Saves', 'SaveFiles', 'Games', 'Scores')

failed = False
texts = [dict(re.findall(r'<string name="(\w+)">(.*)</string>', (APP / 'res' / folder / 'strings.xml').read_text('utf8')))
         for folder in ('values', 'values-fr')]
if texts[0].keys() != texts[1].keys():
    print('FAIL not in both languages:', *sorted(texts[0].keys() ^ texts[1].keys()))
    failed = True
for name in texts[0].keys() & texts[1].keys():
    if sorted(re.findall(r'%\d\$\w', texts[0][name])) != sorted(re.findall(r'%\d\$\w', texts[1][name])):
        print('FAIL what is filled in:', name)
        failed = True
with tempfile.TemporaryDirectory() as folder:
    subprocess.run(['javac', '-encoding', 'UTF-8', '-d', folder, *(SOURCE / f'{name}.java' for name in FILES),
                    HERE / 'RowsTest.java'], check=True)
    failed |= subprocess.run(['java', '-cp', folder, 'local.gunrun.RowsTest', APP / 'assets/rows.txt']).returncode != 0
print('Rows test:', 'FAIL' if failed else 'PASS')
sys.exit(failed)
