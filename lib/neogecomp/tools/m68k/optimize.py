# SPDX-License-Identifier: GPL-3.0-only
"""Guarded straight-line regions for the native 68000 translator."""
from collections import Counter
import re

import m68k

PASSES = ("regions", "flags", "locals", "dbra")
_REGISTER = re.compile(r"\bc\.([ad])\[([0-7])\]")
_COST = re.compile(r"c\.cycles \+= ([1-9][0-9]*);")
# A bare CPU argument would let a bus helper observe intermediate state.
_UNKNOWN = re.compile(r"\bc\b(?!\.(?:[ad]\[[0-7]\]|flag[XNZVC]\b|(?:Logic|Add|Sub)\())")


def fixed(insn):
    """Only register operations with one constant charge and no side exits."""
    if insn.interp or insn.flow != "next" or any(e.kind not in "dai" for e in insn.eas):
        return None
    lines = insn.emit(True)
    charge = _COST.fullmatch(lines[-1]) if lines else None
    if not charge or any(_UNKNOWN.search(s) or "return" in s for s in lines[:-1]):
        return None
    return int(charge[1])


def live_flags(region):
    # All flags (including X) are observable at the last instruction's TIME.
    live = m68k.ALL
    wanted = []
    for insn in reversed(region):
        wanted.append(bool(insn.defs & live))
        live = (live & ~insn.kills) | insn.uses
    return reversed(wanted)


def localize(body):
    """Keep repeatedly used registers local until the region's single exit."""
    uses = Counter(m[0] for line in body for m in _REGISTER.finditer(line))
    names = {reg: "local_" + reg[2] + reg[4] for reg, count in uses.items() if count > 1}
    before = [f"uint32_t {name} = {reg};" for reg, name in names.items()]
    after = [f"{reg} = {name};" for reg, name in names.items()]
    return before + [_REGISTER.sub(lambda m: names.get(m[0], m[0]), s) for s in body] + after


def guarded(region, costs, passes, stats):
    wanted = live_flags(region) if "flags" in passes else [True] * len(region)
    body = []
    for insn, live in zip(region, wanted):
        lines = insn.emit(live)
        if not live and insn.defs and lines != insn.emit(True):
            stats["dead_flags"] += 1
        body.extend(["{", *("    " + s for s in lines[:-1]), "}"])
    if "locals" in passes:
        body = localize(body)
    stats["regions"] += 1
    stats["instructions"] += len(region)
    # Only the last instruction may cross the budget. Rejoin before its exact
    # tail check. The original code still handles short budgets and mid-entry.
    return ["#ifndef NEOGECOMP_CHECK68K",
            f"    if (c.budget - c.cycles > {sum(costs[:-1])}) {{",
            *("        " + s for s in body),
            f"        c.cycles += {sum(costs)};",
            f"        goto DONE_{region[-1].addr:06X};",
            "    }", "#endif"]


def plan(members, blocks, passes, stats):
    """Return insertions keyed by instruction, even across adjacent blocks."""
    starts, ends = {}, set()
    # Overlapping disassemblies can share an instruction suffix.
    addresses = [i.addr for a in members for i in blocks[a].insns]
    if len(set(addresses)) != len(addresses):
        return starts, ends
    region, costs = [], []

    def finish():
        if len(region) >= 3 or (len(region) == 2 and region[0].defs and
                               not (region[0].defs & ~region[1].kills)):
            starts[region[0].addr] = guarded(region, costs, passes, stats)
            ends.add(region[-1].addr)
        region.clear()
        costs.clear()

    for addr in members:
        for i in blocks[addr].insns:
            cost = fixed(i) if "regions" in passes else None
            if region and (not cost or region[-1].addr + region[-1].length != i.addr):
                finish()
            if cost:
                region.append(i)
                costs.append(cost)
            elif "dbra" in passes and i.flow == "dbcc" and i.cond == "false" and i.target == i.addr:
                # DBF Dn,self. Only taken iterations, leaving the terminal
                # decrement (14 cycles) and final budget check to normal code.
                stats["dbra"] += 1
                starts[i.addr] = ["#ifndef NEOGECOMP_CHECK68K",
                    f"    if (c.budget - c.cycles > 10 && (c.d[{i.reg}] & 0xFFFFu)) {{",
                    f"        const auto n = std::min<uint64_t>(c.d[{i.reg}] & 0xFFFFu, (c.budget - c.cycles - 1) / 10);",
                    f"        c.d[{i.reg}] -= n;",
                    "        c.cycles += n * 10;", "    }", "#endif"]
    finish()
    return starts, ends
