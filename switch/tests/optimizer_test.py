"""Generate small 68K programs and check optimized execution at every cycle budget."""
from collections import defaultdict
from pathlib import Path
import random
import subprocess
import sys
import tempfile

engine = Path(__file__).resolve().parents[2] / "lib/neogecomp"
sys.path.insert(0, str(engine / "tools/m68k"))
import m68k
import optimize


def register_samples():
    # Cover every eligible mnemonic/size with a deterministic mix of operands.
    rng = random.Random(68000)
    samples = defaultdict(list)
    for opcode in range(1, 65536):
        data = opcode.to_bytes(2, "big") + rng.randbytes(12)
        insn = m68k.decode(data, 0)
        if optimize.fixed(insn):
            samples[insn.text.split()[0]].append(data[:insn.length].hex())
    sequence = [rng.choice(group) for group in samples.values() for _ in range(4)]
    rng.shuffle(sequence)
    return [sequence[n:n + 6] for n in range(0, len(sequence), 6)]


# Memory reads/writes, variable timing and control flow break a region.
for words in ("1010", "1080", "C0C1", "4E75", "6602", "46FC 2700"):
    assert optimize.fixed(m68k.decode(bytes.fromhex(words), 0)) is None

# Each list element is one instruction. Include interior dispatch entries,
# partial register updates, X/Z dependencies and a branch into a stride loop.
programs = [
    ["D8FC 0020", "D4FC 0010", "B9FC 0010 C21A", "66F0"],
    ["7000", "5280", "1001", "4640", "4A80"],
    ["5280", "D181", "4081", "D380", "7201"],
    ["7002", "7203", "D081", "9081", "0C40 0001", "6702", "7401"],
    ["51CB FFFE"],  # DBRA D3,self
    ["56CB FFFE"],  # DBNE must never be treated like DBRA
    ["0800 0000", "0880 0003", "4A41", "C141", "E348"],
]

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    program = bytearray(256)
    entries, pcs = [], []
    for instructions in programs + register_samples():
        entries.append(len(program))
        for word in instructions + ["60FE"]:
            pcs.append(len(program))
            program.extend(bytes.fromhex(word))
    (work / "program").write_bytes(program)
    (work / "entries").write_text("".join(f"{pc:X}\n" for pc in entries))
    (work / "pcs").write_text(" ".join(map(str, pcs)))

    def translate(options, *extra):
        subprocess.run([sys.executable, "-B", engine / "tools/m68k/recomp.py", "--program", "program",
                        "--entries", "entries", "--out", "gen", "--optimize", options, *extra],
                       cwd=work, check=True)
        return (work / "gen/native_000.cpp").read_text()

    plain = translate("none")
    assert "goto DONE_" not in plain
    assert translate("all", "--access-times") == plain
    for option in ("--hooks", "--watches"):
        assert "goto DONE_" not in translate("all", option, "entries")
    assert "local_a4" not in translate("regions,flags")
    fast = translate("all")
    assert "local_a4" in fast and fast.count("const auto n = std::min") == 1
    assert "goto DONE_000108" in fast
    subprocess.run(["c++", "-std=c++23", "-O2", "-I", engine / "runtime",
                    Path(__file__).with_suffix(".cpp").resolve(), engine / "machine/m68k.cpp",
                    engine / "runtime/recomp68k.cpp", engine / "runtime/no_bios68k.cpp",
                    *sorted((work / "gen").glob("*.cpp")), "-lz", "-o", "test"], cwd=work, check=True)
    subprocess.run([work / "test"], cwd=work, check=True)
