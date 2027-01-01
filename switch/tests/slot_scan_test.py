"""Generate two synthetic scans and compare them against the 68000 interpreter."""
from pathlib import Path
import subprocess
import sys
import tempfile

engine = Path(__file__).resolve().parents[2] / "lib/neogecomp"
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    program = bytearray(0x400)
    # Both scans have 32 slots. The occupied path increments D1, then falls
    # through to the stride. The program spins after the last slot.
    for pc, entry, skip, steps, back in [
        (0x100, "13c0 0030 0001 08aa 0000 000c", 40, "d8fc 0020 d4fc 0010", "66ba"),
        (0x200, "08aa 0007 000f", 66, "49ec 0020 45ea 0010", "66a6"),
    ]:
        body = "5281" + "4e71" * (skip // 2 - 2)
        code = bytes.fromhex(f"{entry} 6700 {skip:04x} {body} {steps} b9fc 0010 2400 {back} 60fe")
        program[pc:pc + len(code)] = code
    # A different branch destination must prevent the rewrite.
    program[0x300:0x360] = program[0x200:0x260]
    program[0x309] -= 2
    (work / "program").write_bytes(program)
    (work / "entries").write_text("100\n106\n200\n300\n")

    def generate(*args):
        subprocess.run([sys.executable, "-B", engine / "tools/m68k/recomp.py", "--program", "program",
                        "--entries", "entries", "--out", "gen", *args], cwd=work, check=True)
        return (work / "gen/native_000.cpp").read_text()

    assert "ScanEmptySlots" not in generate()
    for opts in (["--access-times"], ["--watches", "entries"], ["--hooks", "entries"]):
        assert "ScanEmptySlots" not in generate("--slot-scans", *opts)
    assert generate("--slot-scans").count("ScanEmptySlots") == 2
    subprocess.run(["c++", "-std=c++23", "-O2", "-I", engine / "runtime",
                    Path(__file__).with_suffix(".cpp").resolve(), engine / "machine/m68k.cpp",
                    engine / "runtime/recomp68k.cpp", engine / "runtime/slot_scan.cpp",
                    engine / "runtime/no_bios68k.cpp", *sorted((work / "gen").glob("*.cpp")),
                    "-lz", "-o", "test"], cwd=work, check=True)
    subprocess.run([work / "test"], cwd=work, check=True)
