#!/usr/bin/env python3
"""Profile scripted 1x gameplay locally. Raw program windows stay in the output directory."""
import argparse
import csv
import re
import subprocess
import sys
from collections import defaultdict, Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "lib/neogecomp/tools/m68k"))
import m68k

# jsr (a0), frame-sync task entry, poll start, first PC after poll, entry signature
MARKERS = {
    'mslug':  (0x6c8, 0x1fe2, 0x1fe2, 0x200c, '527900106ee04239'),
    'mslug2': (0x2470, 0x15ba, 0x1650, 0x1658, '4eb90008246233fc'),
    'mslug2t':(0x2470, 0x15ba, 0xd8000, 0xd8008, '4eb90008246233fc'),
    'mslugx': (0x4248, 0x3918, 0x39b0, 0x3a42, '33fc0000003c0004'),
    'mslug3': (0x5a26, 0x5c5e, 0x5cdc, 0x5ce4, '33fc0000003c0004'),
    'mslug4': (0x2386, 0x1da8, 0x1e26, 0x1e30, '33fc0000003c0004'),
    'mslug5': (0x2ac0, 0xe74, 0xef2, 0xefc, '33fc0000003c0004'),
}


def collect(args, game):
    dispatcher, sync, _, release, _ = MARKERS[game]
    prefix = args.out / game
    with prefix.with_suffix('.csv').open('w') as out, prefix.with_suffix('.stats').open('w') as err:
        subprocess.run([args.tool, args.roms, game, '--cross', prefix,
                        *(f'{pc:x}' for pc in (dispatcher, sync, release))],
                       stdout=out, stderr=err, check=True)


def normalized(text):
    # Keep operand modes, sizes, immediates and stack accesses. Ignore relocated
    # targets, field offsets, and physical register choices within each class.
    text = re.sub(r'(?<!#)\$[0-9A-F]+', '@', text)
    text = re.sub(r'-?0x[0-9A-F]+(?=\()', 'off', text)
    return re.sub(r'\b([ad])[0-7]\b', lambda m: 'a7' if m[0] == 'a7' else m[1], text)


def regions(code):
    # Recover local control flow, never following calls into their callees.
    links = defaultdict(set)
    for pc, op in code.items():
        dest = []
        if op.flow not in ('branch', 'jump', 'return', 'stop'):
            dest.append(pc + op.length)
        if op.flow in ('branch', 'cond', 'dbcc') and op.target is not None and abs(op.target - pc) <= 1024:
            dest.append(op.target)
        for target in dest:
            if target in code:
                links[pc].add(target)
                links[target].add(pc)
    seen = set()
    for pc in code:
        if pc in seen:
            continue
        pending, group = [pc], []
        while pending:
            x = pending.pop()
            if x not in seen:
                seen.add(x)
                group.append(x)
                pending.extend(links[x])
        yield sorted(group)


def summarize(out, game, summary):
    dispatcher, sync, wait, release, signature = MARKERS[game]
    mem = (out / (game + '.bin')).read_bytes()
    branch = m68k.decode(mem, release - (4 if game == 'mslugx' else 2))
    if branch.flow != 'cond' or branch.target != wait:
        raise ValueError(f'{game}: unknown wait loop')
    if mem[dispatcher:dispatcher+2] != bytes.fromhex('4e90') or mem[sync:sync+8].hex() != signature:
        raise ValueError(f'{game}: unknown dispatcher or task revision')
    with (out / (game + '.frames.csv')).open() as f:
        frames = list(csv.DictReader(f))
    passes = sum(int(r['passes']) for r in frames)
    exits = [int(r['frame']) for r in frames for _ in range(int(r['exits']))]
    gaps = Counter(b-a for a, b in zip(exits, exits[1:]))
    n = len(frames)
    if n != 2700 or not passes or abs(len(exits)-passes) > 1 or gaps.most_common(1)[0][0] != 2:
        raise ValueError(f'{game}: incomplete run or inconsistent task markers')
    if ' resets=0\n' not in (out / (game + '.stats')).read_text():
        raise ValueError(f'{game}: watchdog or incomplete run')
    code, costs = {}, {}
    slow = sum(count for gap, count in gaps.items() if gap > 2)
    if not slow:
        raise ValueError(f'{game}: no long intervals to compare')
    polls = [0, 0, 0]
    with (out / (game + '.csv')).open() as f:
        for row in csv.DictReader(f):
            pc = int(row['pc'], 16)
            values = int(row['delayed_cycles']), int(row['late_cycles']), int(row['regular_cycles'])
            if wait <= pc < release:
                for i, v in enumerate(values):
                    polls[i] += v
                continue
            try:
                code[pc] = m68k.decode(mem, pc)
            except m68k.NotCode:
                continue
            costs[pc] = (*values, values[0] - values[2] * slow / gaps[2])
    summary.writerow([game, passes, len(exits), n, f'{passes*60/n:.4f}', f'{passes*12000000/(n*202752):.4f}',
                      gaps[1], gaps[2], slow, sum(int(r['late']) for r in frames), *polls])
    print(f'{game:8} {passes:4} updates {passes*60/n:5.2f}/s @60 {passes*12000000/(n*202752):5.2f}/s @12MHz '
          f'{len(exits)} exits {slow} long gaps {sum(int(r["late"]) for r in frames)} late frames '
          f'poll cycles {polls} gaps {dict(sorted(gaps.items()))}')
    return code, costs


def rank(data, out):
    # Index six-instruction sequences in executed address order per region.
    # Require reciprocal unique matches to avoid assigning common boilerplate.
    width = 6
    index = defaultdict(lambda: defaultdict(list))
    groups = {}
    for game, (code, costs) in data.items():
        for pcs in regions(code):
            key = game, pcs[0]
            groups[key] = pcs
            tokens = [normalized(code[p].text) for p in pcs]
            for i in range(len(pcs)-width+1):
                index[tuple(tokens[i:i+width])][game].append((key, i))
    pairs = defaultdict(lambda: (set(), set()))
    for by_game in index.values():
        hits = [v[0] for v in by_game.values() if len(v) == 1]
        for j, (a, i) in enumerate(hits):
            for b, k in hits[j+1:]:
                left, right = pairs[a, b]
                left.update(groups[a][i:i+width])
                right.update(groups[b][k:k+width])
    siblings = defaultdict(dict)
    for (a, b), (left, right) in pairs.items():
        if min(len(left)/len(groups[a]), len(right)/len(groups[b])) >= .4:
            siblings[a][b] = left
            siblings[b][a] = right
    # Greedy complete-link families. Never charge the same PC twice.
    used, rows = set(), []
    for key in sorted(siblings, key=lambda a: -len(siblings[a])):
        if key in used:
            continue
        family = [key]
        for b in sorted(siblings[key], key=lambda b: -len(siblings[key][b])):
            if b not in used and all(b in siblings[a] for a in family):
                family.append(b)
        if len(family) < 2:
            continue
        used.update(family)
        entries = []
        for a in family:
            pcs = sorted(set.union(*(siblings[a][b] for b in family if b != a)))
            costs = data[a[0]][1]
            entries.append((a[0], a[1], pcs, *(sum(costs[p][i] for p in pcs) for i in range(4))))
        rows.append((sum(e[3] for e in entries), sum(e[4] for e in entries), entries))
    with (out / 'regions.csv').open('w') as f:
        writer = csv.writer(f)
        writer.writerow(['game', 'region', 'delayed_cycles', 'late_cycles', 'regular_cycles', 'excess_cycles'])
        for (game, start), pcs in groups.items():
            costs = data[game][1]
            writer.writerow([game, f'{start:06x}', *(round(sum(costs[p][i] for p in pcs)) for i in range(4))])
    with (out / 'shared.csv').open('w') as f:
        writer = csv.writer(f)
        writer.writerow(['rank', 'game', 'region', 'delayed_cycles', 'late_cycles', 'regular_cycles', 'excess_cycles', 'matched_pcs'])
        for rank, (slow, late, entries) in enumerate(sorted(rows, reverse=True), 1):
            if rank <= 20:
                excess = sum(e[6] for e in entries)
                print(f'{rank:2} {slow/1e6:6.2f} {late/1e6:6.2f} {excess/1e6:6.2f}', ' '.join(
                    f'{g}:{start:06x}' for g, start, *_ in entries))
            for g, start, pcs, d, l, normal, excess in entries:
                writer.writerow([rank, g, f'{start:06x}', d, l, normal, round(excess), ' '.join(f'{pc:06x}' for pc in pcs)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--tool', type=Path)
    parser.add_argument('--roms', type=Path)
    parser.add_argument('-j', type=int, default=2)
    args = parser.parse_args()
    if args.tool or args.roms:
        if not (args.tool and args.roms):
            parser.error('specify --tool and --roms together')
        args.out.mkdir(parents=True, exist_ok=True)
        with ThreadPoolExecutor(args.j) as pool:
            list(pool.map(lambda game: collect(args, game), MARKERS))
    with (args.out / 'updates.csv').open('w') as f:
        summary = csv.writer(f)
        summary.writerow(['game', 'passes', 'exits', 'frames', 'ups_60hz', 'ups_12mhz', 'one_frame',
                          'two_frames', 'longer', 'late_frames', 'poll_long', 'poll_late', 'poll_regular'])
        data = {g: summarize(args.out, g, summary) for g in MARKERS}
    print('Rank, Mcycles in long intervals, Mcycles on flagged frames, excess Mcycles, region starts')
    rank(data, args.out)


if __name__ == '__main__':
    main()
