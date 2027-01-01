"""things.py 1|2|x PROGRAM [HEADER]: every thing the mission scripts place, and what the wide picture may do with it.

Each kind has one class: a = scenery that never reacts, so it may be made earlier and stays until it is out of the wide
picture. b = can be hit, brings something along, carries somebody or holds the camera. c = enemies, prisoners, items and
what can't be seen. b and c keep the original moment (but see TRIAL_8 for 1). A placement whose kind has no class is an error. With HEADER the tables for Extended are written."""
import collections, pathlib, re, sys

sys.path.append(str(pathlib.Path(__file__).resolve().parents[1] / 'launcher/tools/m68k'))
import m68k


def kinds(text):
    return {int(x, 16) for x in text.split()}


CLASSES = {
    '1': dict(
        a='99 9d 9e a1 a2 a3 a7 b6 b7 b8 ba bb e6 e7 e8 eb ec ef f0 f1 f3 fe ff 100 101 109 10f',
        b='3e 80 91 93 96 102 103 104 105 106 10b 10c 10e 113 124 125 fd 108 143 144',
        c='''38 39 3a 54 55 71 79 8f 98 ac ad c0 cf e5 f7 f8 fa 107 10a 11c 11d 122 123 126 127 12b 12c 12d 12e 12f 130
            131 132 133 134 135 136 137 138 139 13a 13b 13c 140 141 142 145 147'''),
    '2': dict(
        a='''130 244 258 308 314 318 320 334 33c 340 354 358 41c 424 428 430 434 438 450 454 458
            4fc''',
        b='10c 188 18c 248 27c 284 290 2b0 2bc 2e0 2e8 2f8 2fc 310 3a8 3b4 3b8 3bc 3c0 3f8 408 410 448 45c 534 53c',
        c='''ac b8 dc 16c 178 17c 288 2c4 2c8 2cc 2ec 2f0 2f4 394 398 39c 3a0 3a4 3ac 3b0 3c8 420 42c 43c 504 508 530 554 558'''),
    'x': dict(
        a='''170 1f8 1fc 204 290 294 29c 2ac 2b4 2b8 2bc 2c0 34c 354 358 360 364 368 37c 380 384 38c
            5a0 5a4 130 134''',
        b='''28 164 178 17c 180 184 188 18c 190 198 1c0 1c4 214 218 220 224 240 24c 268 26c 270 280 284 28c 2e0 2ec 2f0 2f4
            2f8 2fc 338 344 378 480 4d0 4e0 4e4 4f4 4f8 4fc 500 504 508 50c 530 5a8 5ac 5b0 5b8 5cc 56c 570''',
        c='''94 a0 ac 1a4 1b0 1b4 1e4 21c 254 258 25c 274 278 27c 2c8 2cc 2d0 2d4 2dc 2e4 2e8 320 324 350 35c 36c 454 45c 498 4b8 4bc
            4c4 4c8 4d4 4d8 4dc 524 54c 550 588 590 594 59c'''),
}
# What trial 8 made earlier. A game saved then may stand in the middle of one of those lists, so they are still built, at
# the same addresses. Only new games go through the lists made since. 1 has no room for copies: its entries change places
# in the list itself. So there these kinds, items among them, keep the places trial 8 gave them, and the others of a come
# earlier only as far as no other entry stands in the way.
TRIAL_8 = {
    '1': '''3e 91 93 96 a1 a2 a3 ac ad b6 b7 ba bb c0 cf e5 e6 103 104 105 106 109 10e 11c 11d 122 123 124 125 126 127 12b 12c
            12d 12e 12f 130 131 132 133 134 135 136 137 138 139 13a 13b''',
    '2': '130 178 17c 248 288 2e8 314 358 3bc 448 4fc',
    'x': '''170 198 1b0 1b4 21c 224 254 26c 284 28c 290 294 29c 2c0 2ec 2f0 2f4 2f8 344 378''',
}
# They draw random numbers. Made earlier, they would change those the enemies get, so they keep their moment.
RANDOM = {'2': '130 244 434', 'x': '170 1f8 1fc 364'}
# They stamp their own floor into the collision map, which ends 128 to the right of the 4:3 picture. They are made just
# outside the wide picture, so they needn't be earlier.
OWN_FLOOR = {'1': '', '2': '424 428', 'x': '354 358'}


class Lists:
    """The mission scripts of 2 and X: a table of lists, each a row of commands. 0 waits for the camera (and may set a
    limit), 1 for a time, 2 for the fight, 3 ends, 7 makes something, 8, 11 and 17 put a condition on the next command,
    9 ... 5 is a group, 10 ... 4 one of several, 12 lifts the limit."""

    def __init__(self, game, rom):
        self.game, self.b = game, rom
        self.table, self.n, self.handlers = (0xE0000, 25, 0x900D4) if game == '2' else (0x800, 29, 0x197DC)
        self.from_screen = 8 if game == '2' else 0x80
        self.up_screen = 4 if game == '2' else 0x40
        self.a = kinds(CLASSES[game]['a'])
        self.early = self.a - kinds(OWN_FLOOR[game]) - kinds(RANDOM[game])
        self.lists = 11 if game == '2' else self.n  # Those trial 8 rebuilt
        self.starts = [self.long(self.table + 4 * i) for i in range(self.n)]

    def word(self, a):
        return self.b[a] << 8 | self.b[a + 1]

    def signed(self, a):
        v = self.word(a)
        return v - 65536 if v > 32767 else v

    def long(self, a):
        return self.word(a) << 16 | self.word(a + 2)

    def end(self, a):
        op, size = self.b[a], self.b[a + 1]
        if op in (8, 11, 17):
            return self.end(a + size)
        if op in (9, 10):
            a, stop = a + size, 5 if op == 9 else 4
            while self.b[a] != stop:
                a = self.end(a)
            return a + self.b[a + 1]
        return a + size

    def commands(self, a):
        out, start = [], a
        while self.b[a] != 3 and (a == start or a not in self.starts):
            out.append((a, self.end(a), self.b[a]))
            a = out[-1][1]
        return out, a + 2 if self.b[a] == 3 else a

    def things(self, a):
        """All that one command may make."""
        op, size = self.b[a], self.b[a + 1]
        if op == 7:
            return [a]
        if op in (8, 11, 17):
            return self.things(a + size)
        out = []
        if op in (9, 10):
            a, stop = a + size, 5 if op == 9 else 4
            while self.b[a] != stop:
                out += self.things(a)
                a = self.end(a)
        return out

    def plain(self, a, ops=(6, 7)):
        """Makes things and does nothing else: one, a group, or one of several (op 6 is none)."""
        op, size = self.b[a], self.b[a + 1]
        if op in ops:
            return True
        if op not in (9, 10) or op == 9 and ops == (7,):
            return False
        a, stop = a + size, 5 if op == 9 else 4
        while self.b[a] != stop:
            if not self.plain(a, ops):
                return False
            a = self.end(a)
        return True

    def movable(self, a, wait, kinds_):
        for m in self.things(a):
            kind, flags = self.word(m + 4), self.b[m + 3]
            x = self.signed(m + 6) - (0 if flags & self.from_screen else wait)
            if self.b[m + 2] < 9 or kind not in kinds_ or flags & self.up_screen or not 300 <= x <= 420:
                return False
        return bool(self.things(a))

    def plan(self, t, pad, trial_8=False):
        """Which commands go where: a thing may go in front of earlier waits for the camera and what they plainly make,
        never past a limit, a time, a fight or a condition."""
        start, early, ops = self.starts[t], self.early, (6, 7)
        if trial_8:
            early, ops = kinds(TRIAL_8[self.game]) if t < self.lists else set(), (7,)
        T, stop_at = self.commands(start)
        Z = [i for i, c in enumerate(T) if c[2] == 0]
        wait = [self.word(T[i][0] + 2) for i in Z]
        before = [max(wait[:g], default=0) for g in range(len(Z))]

        def stops(g):
            return self.b[T[Z[g]][0] + 1] > 6 and self.word(T[Z[g]][0] + 4) == wait[g]

        def free(g):  # Nothing but the camera decides when wait g is over.
            return (g > 0 and stops(g - 1)) or all(T[j][2] not in (1, 2) for j in range(Z[g - 1] + 1 if g else 0, Z[g]))

        def passable(g):
            return self.b[T[Z[g]][0] + 1] == 6 and free(g) and all(
                self.plain(T[j][0], ops) for j in range(Z[g] + 1, Z[g + 1]))

        limit, g, put, gone = 0x8000, -1, collections.defaultdict(list), {}
        for a, e, op in T:
            if op == 12:
                limit = 0x8000
            if op == 0:
                g += 1
                held = limit != 0x8000 and wait[g] > limit
                if self.b[a + 1] > 6 and self.word(a + 4) != 65535:
                    limit = self.word(a + 4)
            # Picking one of several draws a random number too.
            elif op > 5 and g >= 0 and (op != 10 or trial_8) and self.plain(a, ops) and not held and self.movable(a, wait[g], early):
                want, k = max(wait[g] - pad, 0), g
                if not free(g) and (trial_8 or any(self.b[m + 3] & self.from_screen for m in self.things(a))):
                    continue
                while free(g) and k > 0 and before[k] > want and passable(k - 1):
                    k -= 1
                new = max(want, before[k])
                if new < wait[g] and (k == g or free(k)):
                    put[T[Z[k]][0]].append((new, a, e - a, wait[g] - new))
                    gone[a] = e - a
        if not put:
            return None
        pieces, at = [], start
        for p in sorted(set(put) | set(gone)):
            if p > at:
                pieces.append((0, at, p - at, 0))
                at = p
            last = None
            for new, a, size, shift in sorted(put.get(p, [])):
                if new != last:
                    pieces.append((1, new, 0, 0))
                last = new
                pieces.append((2, a, size, shift))
            if p in gone:
                at = p + gone[p]
        if stop_at > at:
            pieces.append((0, at, stop_at - at, 0))
        return stop_at, sum(6 if k == 1 else s for k, _, s, _ in pieces), pieces

    def placed(self):
        """(address, list, wait, kind, counted) of every placement."""
        for t, s in enumerate(self.starts):
            wait = 0
            for a, _, op in self.commands(s)[0]:
                if op == 0:
                    wait = self.word(a + 2)
                elif op > 5:
                    for m in self.things(a):
                        yield m, t, wait, self.word(m + 4), self.b[m + 2] < 9


class Lists1:
    """The mission scripts of 1 (ms1game.c moves its entries as the game starts)."""

    def __init__(self, rom):
        self.b, self.handlers = rom, 0xE8000
        self.a = kinds(CLASSES['1']['a'])

    word, signed, long = Lists.word, Lists.signed, Lists.long

    def end(self, p):
        op = self.b[p]
        if op == 0:
            return p + 18
        if op == 1:
            return self.end(p + 10)
        if op in (2, 3):
            p += 4
            while self.b[p] != op + 11:
                p = self.end(p)
            return p + 2
        if op in (4, 10, 11):
            p += 6
            for _ in range(3 if op == 11 else 2):
                p = self.end(p)
            return p
        return p + 4

    def placed(self):
        for t in range(6):
            p, stop = self.long(0x44266 + 4 * t), self.long(0x4426A + 4 * t)
            while p < stop and self.b[p] < 12 and self.word(p + 2) != 65535:
                wait, stack = self.word(p + 2), [p]
                while stack:
                    q = stack.pop()
                    op = self.b[q]
                    if op == 0:
                        yield q, t, wait, self.word(q + 4), not self.b[q + 1] & 16
                    elif op == 1:
                        stack.append(q + 10)
                    elif op in (2, 3, 4, 10, 11):
                        e, q = self.end(q), q + (4 if op < 4 else 6)
                        while q < e and self.b[q] < 12:
                            stack.append(q)
                            q = self.end(q)
                p = self.end(p)

    def pieces(self):
        """The handlers of the stage lists' pieces."""
        for i in range(8):
            a = self.long(0x96B9C + 4 * i)
            while a < 0x97720 and self.word(a) != 65535:
                yield self.long(a + 6)
                a += 20


# Splashes and puffs of gas: they are over in a moment, so they still fade.
BRIEF = {'1': 'a7', '2': '', 'x': '5a0 5a4'}
# Steps set through a table, as seen in the game.
STEPS = {'1': '', '2': '599e0', 'x': 'da4a8 21fc8 31fbe bd50e bd95e'}


def steps(rom, first):
    """The addresses the thing with this first handler goes on from: all that its own code writes to (A6)."""
    seen, todo, out = set(), [first], {first}
    while todo:
        a = todo.pop()
        while a not in seen and len(seen) < 1500 and 0 < a < len(rom) - 10:
            seen.add(a)
            try:
                i = m68k.decode(rom, a)
            except Exception:
                break
            text = i.text.lower()
            op, size = text.split()[0], max(2, i.length)
            to = re.match(r'move\.l\s+(?:#\$([0-9a-f]+)|a\d), ?\(a6\)$', text)
            if to:
                out.add(int(to[1], 16) if to[1] else a + size)
                if to[1]:
                    todo.append(int(to[1], 16))
            to = re.search(r'\$([0-9a-f]{3,6})(?:\.l)?$', text)
            if to and (op[0] == 'b' and op[:3] not in ('bse', 'bcl', 'bts', 'bch') or op[:2] == 'db' or op in ('jmp', 'jsr')):
                to = int(to[1], 16)
                if not to & 1 and abs(to - first) < 0x1000:
                    todo.append(to)
            if op in ('rts', 'rte', 'bra', 'jmp'):
                break
            a += size
    return out


# 1 has a second list: the pieces of each stage. a and b as above. wait = b too, but never earlier: they can hold the
# camera or bring something along.
PIECES = dict(
    a="""4d6ec 4d70c 4f46a 52e8c 52f3a 5504a 774ec 77500 77514 77528 7753e 77554 7756a 83596 86f1c 86f40
        88f74 88f8e 89e2c""",
    b="""4d74a 4d8f2 4dad2 4de40 4df98 4e248 4e38a 52902 52a26 52b8a 52cea 52e20 52e44 52e68 52f16 530cc
        530f6 53120 5314a 53174 5319e 531c8 531f2 5321c 53246 53964 54160 546f4 5481c 5495a 54a1a 54b1c
        835f2 8396a 83fa8 8414c 842d0 84ca4 865dc 86624 86666 866ae 866f0 8716a 871fa 87280 872fa 87366
        87b1c 87fbc 88114 890cc 89c44 89c58""",
    wait="""4e512 53306 53f96 54282 5447e 54c0e 54cf2 54d12 54d32 54d52 54d72 834a4 84396 877d4 893ac 89e8e
        8a006 8a10c 8a74e""",
)


def rows(items):
    out, line = [], '   '
    for i in items:
        if len(line) + len(i) > 118:
            out.append(line)
            line = '   '
        line += ' ' + i
    return '\n'.join(out + [line])


def main(game, rom, header=None):
    L = Lists1(rom) if game == '1' else Lists(game, rom)
    A = list(L.placed())
    known = set().union(*map(kinds, CLASSES[game].values()))
    lost = sorted({(k, t, w) for _, t, w, k, counted in A if not counted and k not in known})
    if lost:
        sys.exit('no class: ' + ', '.join('kind %x (list %d at %d)' % x for x in lost))
    if game == '1':
        lost = set(L.pieces()) - set().union(*map(kinds, PIECES.values()))
        if lost:
            sys.exit('no class: stage pieces ' + ', '.join('%x' % h for h in sorted(lost)))
        pieces = collections.Counter(c for h in L.pieces() for c, v in PIECES.items() if h in kinds(v))
        print('1 stage pieces:', dict(sorted(pieces.items())))
    count = collections.Counter(
        'c, counted' if counted else c
        for _, _, _, k, counted in A for c, v in CLASSES[game].items() if k in kinds(v) or (counted and c == 'c' and k not in known))
    print(game, len(A), 'placements, all with a class:', dict(sorted(count.items())))
    if not header:
        return
    first = lambda some: {L.long(L.handlers + (4 * k if game == '1' else k)) & 0xFFFFFF for k in some}
    stay, react = first(L.a - kinds(BRIEF[game])), first({k for _, _, _, k, _ in A} - L.a | kinds(BRIEF[game]))
    if game == '1':
        stay |= kinds(PIECES['a'])
        react |= kinds(PIECES['b']) | kinds(PIECES['wait'])
    stays = set().union(kinds(STEPS[game]), *(steps(rom, h) for h in stay)) - set().union(*(steps(rom, h) for h in react))
    out = ['// Written by things.py from the mission scripts. Do not edit.', '// clang-format off']
    if game == '1':
        passing = kinds(TRIAL_8['1'])
        out += ['// Kinds that may be made earlier. The first ones may go in front of other entries.',
            'enum { EARLY_PASSING = %d };' % len(passing), 'static const uint16_t early_kinds[] = {',
            rows('0x%x,' % k for k in sorted(passing) + sorted(L.a - passing)), '};', '// Pieces of the stage lists that are not.',
            'static const uint32_t stage_waits[] = {', rows('0x%x,' % h for h in sorted(kinds(PIECES['wait']))), '};']
    else:
        out += ['// The pieces each list is rebuilt from: {0,from,size} copied, {1,wait} a camera wait, {2,at,size,shift} an entry',
            '// made shift earlier. First the lists of trial 8, for margin 20 (360) and 40 (400), then those in use (0).']
        threads, pieces, moved = [], [], 0
        for pad, trial_8 in (20, True), (40, True), (0, False):
            for t in range(len(L.starts)):
                p = L.plan(t, pad or 40, trial_8)
                if p:
                    threads.append('{%d,%d,%d,%d,%d},' % (pad, t, p[1], len(pieces), len(p[2])))
                    pieces += p[2]
                    if not pad:
                        moved += sum(q[0] == 2 for q in p[2])
                        lost = [m for q in p[2] if q[0] == 2 for m in L.things(q[1]) if L.word(m + 4) not in L.a or L.b[m + 2] < 9]
                        if lost:
                            sys.exit('not scenery, but moved: ' + ', '.join('%x' % m for m in lost))
        print('commands made earlier:', moved)
        out += ['static const struct {int pad,slot,size,first,count;} early_thread[]={', rows(threads),
            '};', 'static const struct {int kind,at,size,shift;} early_piece[]={',
            rows('{%d,0x%x,%d,%d},' % p for p in pieces), '};']
    out += ['// Scenery that never reacts: every step of its code, sorted.', 'static const uint32_t leave_stays[] = {',
        rows('0x%x,' % h for h in sorted(stays)), '};', '// clang-format on']
    open(header, 'w', newline='\n').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main(sys.argv[1], open(sys.argv[2], 'rb').read(), *sys.argv[3:])
