# SPDX-License-Identifier: GPL-3.0-only
"""Recognize the two empty-slot paths by instructions, independent of game and PC."""

# Entry, offset of BCLR, address increments, backward BNE. Both BEQs skip
# directly to the increments. The occupied path stays entirely in guest code.
_PATTERNS = (
    (bytes.fromhex("13c0 0030 0001 08aa 0000 000c 6700 0028"), 6,
     bytes.fromhex("d8fc 0020 d4fc 0010 b9fc"), 0x66ba),
    (bytes.fromhex("08aa 0007 000f 6700 0042"), 0,
     bytes.fromhex("49ec 0020 45ea 0010 b9fc"), 0x66a6),
)


def plan(mem, members):
    scans = {}
    for head in members:
        for entry, offset, steps, branch in _PATTERNS:
            if mem[head:head + len(entry)] != entry:
                continue
            tail = head + len(entry) - 2 + int.from_bytes(entry[-2:], "big")
            if mem[tail:tail + 10] != steps or mem[tail + 14:tail + 16] != branch.to_bytes(2, "big"):
                continue
            limit = int.from_bytes(mem[tail + 10:tail + 14], "big")
            if not 0x100000 <= limit <= 0x110000 or head + offset not in members:
                continue
            # The watchdog write (where present) has already run. Return to it
            # once per group. BLOCK supplies the taken branch's interrupt tail.
            kind = "Bit0" if offset else "Bit7"
            scans[head + offset] = [
                "#ifndef NEOGECOMP_CHECK68K",
                f"    if (ScanEmptySlots(c, 0x{limit:X}u, SlotFlag::{kind})) goto L_{head:06X};",
                "#endif",
            ]
            scans[tail + 14] = [
                "#ifndef NEOGECOMP_CHECK68K",
                "    if (c.flagZ) ++c.slotScans.completed;",
                "#endif",
            ]
    # Both 2 and Turbo dispatch tasks through A0 and resume at 1658 after
    # their different sync loops. Recognize the null and self paths only.
    if (mem[0x2468:0x2478] == bytes.fromhex("4bf90010800020564e902c6e000860f0")
            and mem[0x15ba:0x15c2] == bytes.fromhex("4eb90008246233fc")
            and mem[0x1658:0x165e] == bytes.fromhex("1b6d808a808b")):
        scans[0x2470] = ["    c.objectSearch.dispatch(c.a[0]);"]
        scans[0x1658] = ["    ++c.objectSearch.exits;"]
    if (0x98ad4 in members and 0x98bb2 in members
            and mem[0x98ad4:0x98aee] == bytes.fromhex("7e00 1e2e0068 be6d4516 670000c0 24690026 b4fc0000 670000b4")
            and mem[0x98ba0:0x98bb2] == bytes.fromhex("526d4516 d2fc002c b3fc0010c516 6500ff24")):
        scans[0x98ad4] = [
            "#ifndef NEOGECOMP_CHECK68K",
            "    if (SkipEmptyObjects(c)) {",
            "        if (c.flagC) goto L_098AD4;",
            "        goto L_098BB2;",
            "    }",
            "#endif",
        ]
    return scans
