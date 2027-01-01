"""Translate synthetic 68000 polls and compare each stopping point with the interpreter."""
from pathlib import Path
import subprocess
import sys
import tempfile

engine = Path(__file__).resolve().parents[2] / "lib/neogecomp"
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    # A0 points two bytes past the first byte. A1 points at the second.
    polls = [
        "08A8 0003 FFFE 67F8",       # BCLR #3,-2(A0) / BEQ
        "0C28 0005 FFFE 65F8",       # CMPI.B #5,-2(A0) / BCS
        "1628 FFFE B629 0000 65F6",  # MOVE.B -2(A0),D3 / CMP.B (0,A1),D3 / BCS
        "1628 FFFE B429 0000 65F6",  # comparing D2 instead must not match
        "4A28 FFFE 6BFA",            # TST.B -2(A0) / BMI
    ]
    program = bytearray(256)
    for i, words in enumerate(polls):
        program.extend(bytes.fromhex(words + " 60FE").ljust(16, b'\0'))
    (work / "program").write_bytes(program)
    (work / "entries").write_text("100\n110\n120\n130\n140\n")
    subprocess.run([sys.executable, "-B", engine / "tools/m68k/recomp.py", "--program", "program",
                    "--entries", "entries", "--out", "gen"], cwd=work, check=True)
    assert (work / "gen/native_000.cpp").read_text().count("const uint32_t poll") == 4
    subprocess.run(["c++", "-std=c++23", "-O2", "-I", engine / "runtime",
                    Path(__file__).resolve().with_suffix(".cpp"), engine / "machine/m68k.cpp",
                    engine / "runtime/recomp68k.cpp", engine / "runtime/no_bios68k.cpp",
                    *sorted((work / "gen").glob("*.cpp")), "-lz", "-o", "test"], cwd=work, check=True)
    subprocess.run([work / "test"], cwd=work, check=True)
