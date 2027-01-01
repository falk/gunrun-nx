"""Recover GCC feedback from a GunRun training run captured by nxlink."""
import argparse
from pathlib import Path
import re


def profiles(log):
    files = {}
    current = None
    for line in log:
        if not line.startswith("[PGO] "):
            continue
        payload = line[6:].strip()
        match = re.fullmatch(r"file pgo/([^/\\\0]+\.gcda)", payload)
        if match:
            name = match[1]
            if current is not None:
                raise ValueError("incomplete profile")
            if name in files:
                raise ValueError(f"duplicate profile {name}")
            current = files[name] = bytearray()
        elif payload.startswith("end "):
            if current is None or len(current) != int(payload[4:]):
                raise ValueError("profile size mismatch")
            current = None
        elif payload.startswith("done "):
            if current is not None or len(files) != int(payload[5:]) or not files:
                raise ValueError("profile count mismatch")
            for name, data in files.items():
                if not data.startswith(b"adcg") or not data.endswith(bytes(4)) or len(data) % 4:
                    raise ValueError(f"bad GCC profile {name}")
            return files
        elif current is not None:
            current.extend(bytes.fromhex(payload))
        else:
            raise ValueError(f"unexpected training output {payload}")
    raise ValueError("incomplete training log")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="CMake build directory used to train")
    parser.add_argument("log", type=Path, help="nxlink output from a single training run")
    args = parser.parse_args()
    with args.log.open(errors="replace") as log:
        files = profiles(log)
    dest = args.build / "pgo"
    dest.mkdir(exist_ok=True)
    (dest / "complete").unlink(missing_ok=True)
    for name, data in files.items():
        (dest / name).write_bytes(data)
    (dest / "complete").write_text("\n".join(sorted(files)) + "\n")
    print(f"Imported {len(files)} profiles into {dest}")
