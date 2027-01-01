"""Translate a synthetic eight-record search with sentinel loops for hit and miss."""
from pathlib import Path
import subprocess
import sys
import tempfile

engine = Path(__file__).resolve().parents[2] / "lib/neogecomp"
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    program = bytearray(0xa0000)
    program[0x98ad4:0x98af0] = bytes.fromhex("7e00 1e2e0068 be6d4516 670000c0 24690026 b4fc0000 670000b4 60fe")
    program[0x98ba0:0x98bb4] = bytes.fromhex("526d4516 d2fc002c b3fc0010c516 6500ff24 60fe")
    (work / "entries").write_text("098AD4\n")

    def generate(*args):
        (work / "program").write_bytes(program)
        subprocess.run([sys.executable, "-B", engine / "tools/m68k/recomp.py", "--program", "program",
                        "--entries", "entries", "--out", "gen", *args], cwd=work, check=True)
        return (work / "gen/native_000.cpp").read_text()

    assert "SkipEmptyObjects" not in generate()
    program[0x98ba7] ^= 2
    assert "SkipEmptyObjects" not in generate("--slot-scans")
    program[0x98ba7] ^= 2
    assert generate("--slot-scans").count("SkipEmptyObjects") == 1
    subprocess.run(["c++", "-std=c++23", "-O2", "-I", engine / "runtime",
                    Path(__file__).with_suffix(".cpp").resolve(), engine / "machine/m68k.cpp",
                    engine / "runtime/recomp68k.cpp", engine / "runtime/slot_scan.cpp",
                    engine / "runtime/no_bios68k.cpp", *sorted((work / "gen").glob("*.cpp")),
                    "-lz", "-o", "test"], cwd=work, check=True)
    subprocess.run([work / "test"], cwd=work, check=True)
