#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The translated game's list of functions as a table (msxx/build.sh, after the translation).

The translator writes it as one function of 46,000 calls, which Apple's compiler needs seven minutes for, optimized or
not. The same list as a table, gone through once, takes a second.
"""
import pathlib
import re
import sys

file = pathlib.Path(sys.argv[1])
text = file.read_text(encoding="utf-8")
rows = re.findall(r"^  registrar->SetFunction\((0x[0-9A-F]{8}), (\w+)\);\n", text, re.M)
if len(rows) > 1:
    if text.count("SetFunction(") != len(rows):
        sys.exit(f"{file.name}: not every line is as expected")
    table = "".join(f"    {{{at}, {name}}},\n" for at, name in rows)
    new, times = re.subn(
        r"^(?:  registrar->SetFunction\(0x[0-9A-F]{8}, \w+\);\n)+",
        lambda _: "  static const struct { uint32_t at; PPCFunc* is; } all[] = {\n" + table + "  };\n"
                  "  for (const auto& one : all) registrar->SetFunction(one.at, one.is);\n",
        text, flags=re.M)
    if times != 1:
        sys.exit(f"{file.name}: {times} lists instead of one")
    file.write_text(new, encoding="utf-8")
