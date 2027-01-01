// For 1, 2, 2 Turbo and X. When the game deletes something because it has gone past the edge of the 4:3 picture, it
// moves on here in the added strip at the side. Only for the play area Full width, and only drawing: nothing here
// writes to the game's memory. The game has shared tests for things off the screen (30b2/3170, X: 1945c/19504). They
// are worked out again here from their own operands as they are entered. If one of them turns a thing down at the left
// or right, and the thing (or its parent) is deleted in the same or one of the next two steps, its last columns are
// kept. They are added to the game's next lists as columns the game left out, each with its old sort key. They move
// with the layer the thing stood on and with its own last speed. Things that are killed, picked up or finished don't
// pass such a test on their way. Shots are left out by their kind. When nothing gets further away for six pictures (the
// camera stands still), or after 60 steps, they fade over ten pictures. At the right only what has been in the 4:3
// picture is kept, never what is still to come in. If the game makes the same kind there again, it goes at once. 3, 4
// and 5 have the same rules.
// Scenery that never reacts (leave_stays, written by things.py) doesn't fade and has no such time: it stays in its
// place on its layer, at either side, until it is out of the wide picture. When the scene gets darker, so does it.
#include <stdarg.h>

enum {
    LEAVE_COLS = 40,
    LEAVE_KEPT = 24,
    LEAVE_TAKEN = 192,
    LEAVE_FIRST = 384,
    LEAVE_ROOM = 2 * LEAVE_COLS * 6,
    LEAVE_STILL = 6,
    LEAVE_FADE = 10,
    LEAVE_LIFE = 60
};

typedef struct {
    uint32_t start;
    uint16_t layer, parent;
    int32_t x[8], y[8];
    uint32_t at[8];
    uint8_t n;
    uint32_t life, first, seen, wide[2], refused, struck;
    int8_t side;
    uint8_t been, tag;
} LeaveObj;

typedef struct {
    SideColumn c;
    short obj;
    uint32_t life;
} LeaveTaken;

typedef struct {
    short obj;
    uint32_t life;
} LeaveNext;

typedef struct {
    int used, side, n, pals, stays;
    uint32_t born, since, ended;
    uint16_t layer;
    int32_t lx, ly, vx, vy;
    int best, dx, dy, slot;
    LeaveNext next[8];
    int64_t moved, going;
    uint32_t start;
    uint8_t pal[8];
    uint32_t rgb[8][16];
    SideColumn c[LEAVE_COLS];
} LeaveKept;

typedef struct {
    short kept;
    uint32_t born;
    int dx, dy, hx, hy, light;
    int64_t going;
    short at[2][LEAVE_COLS];
} LeaveShown;

typedef struct {
    short obj, x;
    uint32_t life;
} LeaveMade;

typedef struct {
    uint32_t seq;
    int stepped, n, taken, layers;
    uint16_t layer[12];
    int32_t lx[12], ly[12];
    LeaveShown s[LEAVE_KEPT];
    LeaveTaken t[LEAVE_TAKEN];
#ifdef LEAVE_X
    int low;
    LeaveMade made[256];
#endif
#ifdef LEAVE_1
    LeaveNext own[381];
#endif
} LeaveList;

typedef struct {
    short obj;
    int8_t side;
    uint8_t been, stays;
    uint32_t life, wide[2];
    uint16_t layer;
    int32_t vx, vy;
    uint32_t start;
    int pals;
    uint8_t pal[8];
    uint32_t rgb[8][16];
} LeaveGone;

static struct {
    int64_t last;
    int live;
    uint32_t seq, light;
    uint32_t scene;
    int gone;
    LeaveGone g[24];
    LeaveObj o[LEAVE_OBJECTS];
    LeaveKept k[LEAVE_KEPT];
    LeaveList l[LEAVE_LISTS];
} lv;

// The wide limits are the ones of the play area Full width. With Widescreen the original's edge stays.
static int leave_on(void) {
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("MSLUG_EXTENDED");
        on = e && !strcmp(e, "1");
        e = getenv("MSLUG_LEAVE");
        if (e && *e == '0') on = 0;
    }
    // Somebody plays, so it isn't a demo.
    return on && LEAVE_GAME && !ng_raw_wide && ng_screen_w > 320 && bus_wram()[0xfdaf] == 2;
}
#ifdef SLUG_TEST
// For tests: LEAVE_LOG=file.
static void leave_log(const char *f, ...) {
    static FILE *h;
    static int once;
    if (!once) {
        once = 1;
        const char *e = getenv("LEAVE_LOG");
        if (e) h = fopen(e, "w");
    }
    if (!h) return;
    va_list a;
    va_start(a, f);
    vfprintf(h, f, a);
    va_end(a);
    fflush(h);
}

#define LEAVE_LOG(...) leave_log(__VA_ARGS__)
#else
#define LEAVE_LOG(...) ((void)0)
#endif
unsigned leave_a6(void);
static short leave_of[LEAVE_ROOM]; // What each value is: list, thing, column
#define LEAVE_STAYS STAYS60
// pre60.inc is included, so 60fps is part of this program.
#ifdef lspc_vram
static int leave_half(void) { return in60 && k60.half; }

static int leave_again(void) { return in60; }
#else
static int leave_half(void) { return 0; }

static int leave_again(void) { return 0; }
#endif
static void leave_forget(void) {
    uint32_t s = lv.seq;
    memset(&lv, 0, sizeof lv);
    lv.seq = s + 4;
    LEAVE_LOG("F\n");
}

static uint32_t leave32(unsigned a) {
    return (uint32_t)bus_peek16(0x100000 | (a & 0xffff)) << 16 | bus_peek16(0x100000 | ((a + 2) & 0xffff));
}

static int leave_index(unsigned a) {
    a &= 0xffff;
    if (a < LEAVE_BASE || (a - LEAVE_BASE) % LEAVE_SIZE) return -1;
    a = (a - LEAVE_BASE) / LEAVE_SIZE;
    return a < LEAVE_OBJECTS ? (int)a : -1;
}

static int leave_inside(unsigned p) {
    p &= 0xffff;
    return p >= LEAVE_BASE && p < LEAVE_BASE + LEAVE_SIZE * LEAVE_OBJECTS;
}

static int leave_inert(uint32_t start) {
    int a = 0, b = (int)(sizeof leave_stays / sizeof *leave_stays);
    while (a < b) {
        int m = (a + b) / 2;
        if (leave_stays[m] < start)
            a = m + 1;
        else
            b = m;
    }
    return a < (int)(sizeof leave_stays / sizeof *leave_stays) && leave_stays[a] == start;
}

static void leave_targets(void);

static void leave_begin(int b) {
    if (!leave_on()) return;
    leave_targets();
    LeaveList *l = lv.l + b;
    l->seq = ++lv.seq;
    l->stepped = l->n = l->taken = l->layers = 0;
}

// Where a layer stands as this list is made.
static void leave_layer(LeaveList *l, unsigned p) {
// 1 has no such layers: everything goes with the camera.
#ifdef LEAVE_1
    (void)p;
    l->lx[0] = -(int32_t)leave32(0x6f50);
    l->ly[0] = leave32(0x6f54);
    return;
#endif
    int k = 0;
    if (!p) return;
    while (k < l->layers && l->layer[k] != p) k++;
    if (k == l->layers) {
        if (k == 12) return;
        l->layer[l->layers++] = p;
    }
    l->lx[k] = leave32(p + 0x14);
    l->ly[k] = leave32(p + 0x18);
}

static int leave_where(const LeaveList *l, unsigned p, int32_t *x, int32_t *y) {
#ifdef LEAVE_1
    *x = l->lx[0];
    *y = l->ly[0];
    return 1;
#endif
    if (!p) {
        *x = *y = 0;
        return 1;
    }
    for (int k = 0; k < l->layers; k++)
        if (l->layer[k] == p) {
            *x = l->lx[k];
            *y = l->ly[k];
            return 1;
        }
    return 0;
}

// A thing is drawn into list b. Notes where it stands on its layer.
static int leave_drawn(int b, unsigned at) {
    int i = leave_index(at);
    if (i < 0 || !leave_on()) return -1;
    LeaveObj *o = lv.o + i;
    LeaveList *l = lv.l + b;
    if (o->seen != l->seq) {
        unsigned self = at & 0xffff;
#ifdef LEAVE_1
        unsigned p = 0;
        leave_layer(l, 0);
        int32_t x = (int32_t)((uint32_t)bus_peek16(0x100000 | (self + 0x22)) << 16) - l->lx[0],
                y = (int32_t)((uint32_t)bus_peek16(0x100000 | (self + 0x24)) << 16) - l->ly[0];
#else
        unsigned p = leave32(self + 0x38) & 0xffff;
        int32_t x = leave32(self + 0x28), y = leave32(self + 0x2c);
        for (int n = 0; n < 6 && leave_inside(p); n++) {
            x += leave32(p);
            y += leave32(p + 4);
            p = leave32(p + 16) & 0xffff;
        }
#endif
        if (o->seen + 16 < l->seq) {
            o->n = 0;
            o->start = 0;
        }
        if (!o->start) {
            o->start = leave32(self);
            o->first = l->seq;
        }
        if (p != o->layer) o->n = 0;
        o->layer = p;
        o->parent = leave32(self + 12);
        o->seen = l->seq;
        o->x[o->n & 7] = x;
        o->y[o->n & 7] = y;
        o->at[o->n & 7] = l->seq;
        if (++o->n == 16) o->n = 8;
        leave_layer(l, p);
        for (int k = 0; k < LEAVE_KEPT; k++)
            if (lv.k[k].used && !lv.k[k].ended) leave_layer(l, lv.k[k].layer);
        for (int k = 0; k < lv.gone; k++) leave_layer(l, lv.g[k].layer);
    }
    return i;
}

// Scenery of X that waits until the camera has reached the place in its word 6e. That is a test at the left too, but up
// to 16 of its pixels are still in the picture then.
#ifdef LEAVE_X
#define LEAVE_WAITS(start) ((start) == 0xbd50e || (start) == 0xbd95e)
#else
#define LEAVE_WAITS(start) 0
#endif
// One of its columns. x = -8 is the 4:3 picture's first.
static LeaveTaken *leave_take(int b, int i, uint32_t life, int x, int y, int rows, int h) {
    LeaveList *l = lv.l + b;
    int pad = (ng_screen_w - 320) / 2;
    if (i < 0 || !rows || rows > 32 || !h || h > 32 || (y >= 240 && y + rows * 16 < 528)) return NULL;
    if (x < -pad - 15 || x >= 320 + pad) return NULL;
    uint32_t *wide = lv.o[i].wide;
    // The first reaches in from the left, the second from the right.
    uint8_t *been = &lv.o[i].been;
    uint32_t start = lv.o[i].start;
    if (lv.o[i].life != life) {
        int k = 0;
        while (k < lv.gone && (lv.g[k].obj != i || lv.g[k].life != life)) k++;
        if (k == lv.gone) return NULL;
        wide = lv.g[k].wide;
        been = &lv.g[k].been;
        start = lv.g[k].start;
    }
    if (x > -8) wide[0] = l->seq;
    if (x < 312) wide[1] = l->seq;
    if (x > -8 && x < 312) {
        *been = 1;
        if (x > 8 || !LEAVE_WAITS(start)) return NULL;
    }
    if (l->taken == LEAVE_TAKEN) return NULL;
    LeaveTaken *t = l->t + l->taken++;
    t->obj = i;
    t->life = life;
    t->c = (SideColumn){0};
    t->c.x = x;
    t->c.y = y;
    t->c.rows = rows;
    t->c.height = h;
    return t;
}

// What it is: 1 it can be hit, 2 it hurts players, 4 it hurts the others (a player's shot).
static void leave_attack(LeaveObj *o, unsigned at) {
#ifdef LEAVE_1
    if (at & 0xff000000 || !at) return;
    for (int n = 0; n < 16; at += 0x50, n++) {
        int k = bus_peek16(at) >> 8;
        if (k >= 5) return;
        o->tag |= k >= 3 ? 4 : 2;
    }
    return;
#endif
    at += 10;
    for (int n = 0; n < 8 && (int16_t)bus_peek16(at) >= 0; at += 4, n++) o->tag |= bus_peek16(at) == 0 ? 2 : 4;
}

// A shot: it tries to hit and can't be hit itself, or did so in its last three steps, or is a part of the first kind.
// The rule is the same in 3, 4 and 5.
static int leave_shot(const LeaveObj *o) {
    int up = leave_index(o->parent);
    return ((o->tag & 6) && (!(o->tag & 1) || o->struck + 3 >= lv.seq + 1)) ||
        (up > 0 && (lv.o[up].tag & 6) && !(lv.o[up].tag & 1));
}
#ifdef LEAVE_1
// Does the test entered at pc turn it down at the left (-1) or at the right (1)?
static int leave_side(unsigned pc, unsigned box, unsigned self) {
    int x = (int16_t)bus_peek16(0x100000 | ((self + 0x22) & 0xffff));
    if (pc == 0x4fa70) return x < -(int16_t)bus_peek16(0x100000 | ((self + 0x70) & 0xffff)) ? -1 : 0;
    // It has not been in the picture yet.
    if (pc == LEAVE_ANY && !(bus_peek16(0x100000 | ((self + 0x12) & 0xffff)) & 0x80)) return 0;
    if (box == 0xffffffff) box = 0x5dd4c;
    return (int16_t)bus_peek16(box) > x ? -1 : (int16_t)(0x140 + bus_peek16(box + 2)) < x ? 1 : 0;
}
#elif defined LEAVE_X
// Does the test entered at pc turn it down at the left (-1) or at the right (1)?
static int leave_side(unsigned pc, unsigned box, unsigned self) {
    // A table in the program: the layer, left, top, right, bottom.
    unsigned at = leave32(0xc2f0) & 0xffffff, p = bus_peek16(at + 2);
    int bx = (int16_t)bus_peek16(box), w = (int16_t)bus_peek16(box + 4);
    int32_t now = leave32(self + 0x3c), was = leave32(self + 0x44);
    if (p) {
        now -= leave32(p + 0x14);
        was -= leave32(p + 0x1c);
    }
    was = (int32_t)((uint32_t)was - (uint32_t)now); // > 0: on its way to the left
    int flip = bus_peek16(0x100000 | ((self + 0x14) & 0xffff)) & 1, any = pc == LEAVE_ANY, x = now >> 16;
    int l = (int16_t)(flip ? x - bx : x + bx + w), r = (int16_t)(flip ? x - bx - w : x + bx);
    return l < (int16_t)bus_peek16(at + 4) && (any || was > 0) ? -1
        : r >= (int16_t)bus_peek16(at + 8) && (any || was < 0) ? 1
                                                               : 0;
}
#else
// Does the test entered at pc turn it down at the left (-1) or at the right (1)?
static int leave_side(unsigned pc, unsigned box, unsigned self) {
    int bx = (int16_t)bus_peek16(box), w = (int16_t)bus_peek16(box + 4),
        x = (int16_t)bus_peek16(0x100000 | ((self + 0x3c) & 0xffff));
    int32_t was = (int32_t)(leave32(self + 0x44) - leave32(self + 0x3c)); // > 0: on its way to the left
    int flip = bus_peek16(0x100000 | ((self + 0x12) & 0xffff)) & 1, any = pc == LEAVE_ANY;
    int l = (int16_t)(flip ? x - bx : x + bx + w), r = (int16_t)(flip ? x - bx - w : x + bx);
    return l < LEAVE_LEFT && (any || was > 0) ? -1 : r >= LEAVE_RIGHT && (any || was < 0) ? 1 : 0;
}
#endif
// Called from exec.c when one of the tests, or the deletion of the thing in a6, is entered.
void leave_exec(unsigned pc, unsigned a0, unsigned a6) {
    int i = leave_index(a6);
    if (i < 0 || !leave_on()) return;
    LeaveObj *o = lv.o + i;
    if (pc == LEAVE_ATTACK) {
#ifdef LEAVE_1
        a0 = leave32((a6 & 0xffff) + 0x4c);
#endif
        leave_attack(o, a0);
        o->struck = lv.seq + 1;
        return;
    }
    if (pc != LEAVE_DELETE) {
        int d = leave_side(pc, a0, a6 & 0xffff);
        if (d) {
            o->refused = lv.seq + 1;
            o->side = d;
        }
        return;
    }
    int up = leave_index(o->parent);
    int own = o->refused && o->refused + 2 >= lv.seq + 1,
        with = up >= 0 && lv.o[up].refused && lv.o[up].refused + 2 >= lv.seq + 1,
        stays = leave_inert(o->start) || (up >= 0 && leave_inert(lv.o[up].start));
    LEAVE_LOG("K %u obj %d start %x tag %d own %d with %d seen %u wide %u\n", lv.seq, i, o->start, o->tag, own, with,
        o->seen, o->wide[0]);
    if ((own || with || stays) && o->seen && o->seen + 3 >= lv.seq && lv.gone < 24) {
        LeaveGone *g = lv.g + lv.gone;
        *g = (LeaveGone){0};
        g->obj = i;
        g->life = o->life;
        g->wide[0] = o->wide[0];
        g->wide[1] = o->wide[1];
        g->been = o->been;
        g->side = own ? o->side : with ? lv.o[up].side : 0; // 0: scenery that goes by a test of its own
        if (!g->side && LEAVE_WAITS(o->start) &&
            bus_peek16(0x10e99e) >= bus_peek16(0x100000 | ((a6 + 0x6e) & 0xffff)))
            g->side = -1;
        g->layer = o->layer;
        g->start = o->start;
        g->stays = stays;
        if (o->n >= 2) {
            int last = (o->n - 1) & 7, first = o->n <= 8 ? 0 : o->n & 7, t = (int)(o->at[last] - o->at[first]);
            if (t > 0 && t < 16) {
                g->vx = (o->x[last] - o->x[first]) / t;
                g->vy = (o->y[last] - o->y[first]) / t;
            }
            // Never towards the picture.
            if ((g->vx > 0) == (g->side < 0)) g->vx = 0;
        }
        // The colours it had.
        for (int b = 0; b < LEAVE_LISTS; b++)
            for (int k = 0; k < lv.l[b].taken; k++) {
                const LeaveTaken *t = lv.l[b].t + k;
                if (t->obj != i || t->life != o->life) continue;
                int p = t->c.attr >> 8, q = 0;
                while (q < g->pals && g->pal[q] != p) q++;
                if (q == g->pals && q < 8) {
                    g->pal[q] = p;
                    memcpy(g->rgb[q], s_pens[s_pal_bank] + 16 * p, 64);
                    g->pals++;
                }
            }
        if (!leave_shot(o))
            lv.gone++;
        else
            LEAVE_LOG("B %u start %x tag %d\n", lv.seq, o->start, o->tag);
    }
    uint32_t life = o->life + 1, no = o->refused;
    int side = o->side;
    *o = (LeaveObj){0};
    o->life = life;
    o->refused = no;
    o->side = side;
}
#ifdef LEAVE_X
static int leave_has(const LeaveList *l, int obj, uint32_t life) {
    for (int m = 255; m >= l->low; m--)
        if (l->made[m].obj == obj && l->made[m].life == life) return 1;
    return 0;
}
#else
static int leave_has(const LeaveList *l, int obj, uint32_t life) {
    for (int k = 0; k < l->taken; k++)
        if (l->t[k].obj == obj && l->t[k].life == life) return 1;
    return 0;
}
#endif
// List b is complete: what is kept takes its next step in it.
static void leave_step(int b) {
    LeaveList *l = lv.l + b, *was = lv.l + (b + LEAVE_LISTS - 1) % LEAVE_LISTS;
    if (l->stepped || !leave_on()) return;
    l->stepped = 1;
    l->n = 0;
    const uint8_t *r = bus_wram();
    uint32_t scene =
        (uint32_t)r[LEAVE_MISSION] << 24 | r[LEAVE_MISSION + 1] << 16 | r[LEAVE_PART] << 8 | r[LEAVE_PART + 1];
    int any = lv.gone;
    for (int k = 0; k < LEAVE_KEPT; k++) {
        LeaveKept *s = lv.k + k;
        if (s->used && s->ended && s->ended + 3 < l->seq) s->used = 0;
        any |= s->used && !s->ended;
    }
    if (scene != lv.scene) {
        lv.scene = scene;
        lv.light = 0;
        lv.gone = 0;
        for (int k = 0; k < LEAVE_KEPT; k++)
            if (lv.k[k].used && !lv.k[k].ended) lv.k[k].ended = l->seq;
        return;
    }
    if (!any) {
        lv.light = 0;
        return;
    }
    uint32_t light = 1;
    for (int i = 0; i < 4096; i += 3) {
        uint32_t c = s_pens[s_pal_bank][i];
        light += (c >> 16 & 255) + (c >> 8 & 255) + (c & 255);
    }
    if (!lv.light) lv.light = light;
    int fade = light * 4ull < lv.light * 3ull || light * 3ull > lv.light * 4ull,
        dark = light < lv.light ? (int)(light * 255ull / lv.light) : 255;
    // Deleted since the last list.
    int left = 0;
    for (int k = 0; k < lv.gone; k++) {
        LeaveGone *g = lv.g + k;
        // This list was made before the deletion, so it still has it.
        if (leave_has(l, g->obj, g->life)) {
            lv.g[left++] = *g;
            continue;
        }
        int n = 0, j = 0, edge = 0, sides = 0;
        for (int q = 0; q < was->taken; q++)
            if (was->t[q].obj == g->obj && was->t[q].life == g->life) {
                n++;
                edge = was->t[q].c.x;
                sides |= edge < 8 ? 1 : 2;
            }
        const char *no = fade ? "fade" : !n ? "no columns" : NULL;
        // Scenery that failed the test may still reach in with a few pixels. They go at once, as in the 4:3 picture.
        int may = g->stays && g->side;
        if (!g->side) g->side = sides == 1 ? -1 : 1;
        if (!no && !may && g->wide[g->side > 0] == was->seq) no = "reaches in";
        if (!no && g->side > 0 && !g->been && !g->stays) no = "never in";
        while (j < LEAVE_KEPT && lv.k[j].used) j++;
        if (!no && j == LEAVE_KEPT) no = "full";
        int32_t x, y;
        if (!no && !leave_where(was, g->layer, &x, &y)) no = "no layer";
        LEAVE_LOG("%c %u %d start %x side %d cols %d x %d v %d %d %s\n", no ? '-' : 'G', l->seq,
            (int)(ng_frame_start / NG_CLOCKS_PER_FRAME), g->start, g->side, n, edge, g->vx >> 8, g->vy >> 8,
            no ? no : "");
        if (no) continue;
        LeaveKept *s = lv.k + j;
        *s = (LeaveKept){0};
        s->used = 1;
        s->side = g->side;
        s->born = s->since = was->seq;
        s->layer = g->layer;
        s->lx = x;
        s->ly = y;
        s->vx = g->vx;
        s->vy = g->vy;
        s->start = g->start;
        s->stays = g->stays;
        s->moved = ng_frame_start;
        s->pals = g->pals;
        memcpy(s->pal, g->pal, sizeof s->pal);
        memcpy(s->rgb, g->rgb, sizeof s->rgb);
        for (int q = 0; q < was->taken && s->n < LEAVE_COLS; q++)
            if (was->t[q].obj == g->obj && was->t[q].life == g->life) s->c[s->n++] = was->t[q].c;
#ifdef LEAVE_X
        int m = was->low, e = 0;
        while (m < 256 && (was->made[m].obj != g->obj || was->made[m].life != g->life)) m++;
        for (int q = 0; q < 8; q++) s->next[q].obj = -1;
        while (m < 256 && --m >= was->low && e < 8) {
            const LeaveMade *q = was->made + m;
            if (q->obj >= 0 && (!e || s->next[e - 1].obj != q->obj)) {
                s->next[e].obj = q->obj;
                s->next[e++].life = q->life;
            }
        }
#endif
#ifdef LEAVE_1
        int m = 380, e = 0;
        while (m > 0 && (was->own[m].obj != g->obj || was->own[m].life != g->life)) m--;
        for (int q = 0; q < 8; q++) s->next[q].obj = -1;
        s->slot = m;
        while (m > 0 && ++m < 381 && e < 8) {
            const LeaveNext *q = was->own + m;
            if (q->obj >= 0 && (!e || s->next[e - 1].obj != q->obj)) s->next[e++] = *q;
        }
#endif
    }
    lv.gone = left;
    int pad = (ng_screen_w - 320) / 2;
    for (int k = 0; k < LEAVE_KEPT; k++) {
        LeaveKept *s = lv.k + k;
        if (!s->used || s->ended) continue;
        int32_t x, y;
        const char *no = fade && !s->stays      ? "fade"
            : !leave_where(l, s->layer, &x, &y) ? NULL
            : abs(x - s->lx) > 160 << 16        ? "jump"
                                                : NULL;
        if (!no && leave_where(l, s->layer, &x, &y)) {
            int64_t t = l->seq - s->born;
            int dx = (int)((x - s->lx + s->vx * t) >> 16), dy = (int)((y - s->ly + s->vy * t) >> 16), in = 0;
            LeaveShown *v = l->s + l->n;
            v->hx = abs(dx - s->dx) > 48 ? 0 : (dx - s->dx) / 2;
            v->hy = abs(dy - s->dy) > 48 ? 0 : (dy - s->dy) / 2;
            s->dx = dx;
            s->dy = dy;
            for (int q = 0; q < s->n; q++)
                in |= s->side < 0 ? s->c[q].x + dx + 16 > -pad && s->c[q].x + dx < 8
                                  : s->c[q].x + dx + 16 > 312 && s->c[q].x + dx < 320 + pad;
            if (dx * s->side > s->best || abs(s->vy) > 0x6000) {
                if (dx * s->side > s->best) s->best = dx * s->side;
                s->moved = ng_frame_start;
            }
            // Out of sight behind the 4:3 picture, but it may come back.
            if (s->stays)
                for (int q = 0; q < s->n; q++) in |= s->c[q].x + dx + 16 > -pad && s->c[q].x + dx < 320 + pad;
            else if (!s->going &&
                (ng_frame_start - s->moved >= LEAVE_STILL * (int64_t)NG_CLOCKS_PER_FRAME || t > LEAVE_LIFE)) {
                s->going = ng_frame_start;
                LEAVE_LOG("S %u start %x gone %d\n", l->seq, s->start, dx);
            }
            // The same kind of thing, made since then, stands there.
#ifdef LEAVE_X
            for (int m = 255; m >= l->low && !no; m--) {
                const LeaveMade *q = l->made + m;
                const LeaveObj *o = lv.o + q->obj;
                if (q->obj >= 0 && o->start == s->start && o->life == q->life && o->first > s->born &&
                    abs(q->x - (s->c[0].x + dx)) < 72)
                    no = "made again";
            }
#else
            for (int q = 0; q < l->taken && !no; q++) {
                const LeaveObj *o = lv.o + l->t[q].obj;
                if (o->start == s->start && o->life == l->t[q].life && o->first > s->born &&
                    abs(l->t[q].c.x - (s->c[0].x + dx)) < 64)
                    no = "made again";
            }
#endif
            if (no)
                ;
            else if (!in)
                no = "out";
            else if (s->going && ng_frame_start - s->going > LEAVE_FADE * (int64_t)NG_CLOCKS_PER_FRAME)
                no = "faded";
            else {
                v->kept = k;
                v->born = s->born;
                v->dx = dx;
                v->dy = dy;
                v->going = s->going;
                v->light = s->stays ? dark : 255;
                l->n++;
            }
        } else if (!no)
            no = "layer lost";
        if (no) {
            s->ended = l->seq;
            LEAVE_LOG("E %u %d start %x %s after %u\n", l->seq, (int)(ng_frame_start / NG_CLOCKS_PER_FRAME), s->start,
                no, l->seq - s->born);
        }
    }
}
#ifdef LEAVE_X
#define LEAVE_WALLED(s, x) ((s)->side > 0 && (x) >= fringe_wall)

// Which entry of the list put its columns first at which slot, and in what order. As it is at the picture's end, also
// in the halfway one.
LEAVE_STAYS static struct {
    int n;
    short slot[256], turn[256];
} leave_put_up[2] = {{0}};

// Called from exec.c at the return to 00A044: an entry of the list the game is making.
void leave_made(unsigned d0, unsigned a6) {
    if (!leave_on()) return;
    const uint8_t *r = bus_wram();
    int b = r[0x9946] >> 7;
    uint32_t l = b ? 0xa94e : 0x9948;
    int e = (int)((r[l + 0x1004] << 8 | r[l + 0x1005]) - 12 - 0x404);
    if (e < 0 || e >= 256 * 12 || e % 12) return;
    e /= 12;
    LeaveList *q = lv.l + b;
    if (e == 255 || e >= q->low) {
        leave_begin(b);
        q->low = 256;
    }
    while (q->low > e) q->made[--q->low].obj = -1;
    int i = leave_drawn(b, a6);
    q->made[e] = (LeaveMade){i, (short)((int)d0 >> 16), i < 0 ? 0 : lv.o[i].life};
}

static void leave_batch(int b) {
    lv.l[b].taken = 0;
    memset(leave_put_up + b, 0, sizeof leave_put_up[b]);
    leave_step(b);
}

static LeaveTaken *leave_column(int b, int e, int slot, int x, int y, int rows, int h) {
    if (!leave_on() || e < 0 || e >= 256 * 12) return NULL;
    e /= 12;
    if (!leave_put_up[b].turn[e]) {
        leave_put_up[b].turn[e] = ++leave_put_up[b].n;
        leave_put_up[b].slot[e] = slot;
    }
    LeaveList *l = lv.l + b;
    return e < l->low ? NULL : leave_take(b, l->made[e].obj, l->made[e].life, x, y, rows, h);
}

// The slot it goes before: that of the next thing the game drew after it which is still there.
static int leave_slot(int b, const LeaveKept *s) {
    const LeaveList *l = lv.l + b;
    const short *turn = leave_put_up[b].turn;
    int up = 1, first = 0;
    for (int m = 255; m >= l->low; m--)
        if (turn[m]) {
            if (first) {
                up = turn[m] > first;
                break;
            }
            first = turn[m];
        }
    for (int k = 0; k < 8 && s->next[k].obj >= 0; k++)
        for (int m = 255; m >= l->low; m--) {
            if (!turn[m] || l->made[m].obj != s->next[k].obj || l->made[m].life != s->next[k].life) continue;
            if (!up)
                while (++m < 256 && !turn[m]);
            if (m < 256) return leave_put_up[b].slot[m];
            k = 8;
            break;
        }
    return b ? xs_to[b] > 0 ? xs_to[b] : 1 : xs_to[b] + 1;
}
#else
#define LEAVE_WALLED(s, x) 0
#endif
// Draws one line of a kept column, only beside the 4:3 picture (halfway too). Once it fades it is mixed over what is
// there.
static void leave_put(const LeaveShown *v, int q, int line, uint32_t *row) {
    const LeaveKept *s = lv.k + v->kept;
    if (!s->used || s->born != v->born) return;
    const SideColumn *c = s->c + q;
    int pad = (ng_screen_w - 320) / 2, half = leave_half(), alpha = 255;
    if (v->going) {
        int n = (int)((ng_frame_start - v->going) / NG_CLOCKS_PER_FRAME) + 1;
        if (n > LEAVE_FADE) return;
        alpha = 255 * (LEAVE_FADE + 1 - n) / (LEAVE_FADE + 1);
    }
    int x = c->x + v->dx - (half ? v->hx : 0) + pad, y = c->y - (v->dy - (half ? v->hy : 0)), dy = (line - y) & 511;
    if (x + 16 <= 0 || x >= ng_screen_w || dy >= c->rows * 16) return;
    int hi = dy & 256, z = s_zoom_rom[((c->zoom & 255) << 8) | ((dy & 255) ^ (hi ? 255 : 0))];
    if (hi) z ^= 511;
    if ((z >> 4) >= c->height) return;
    int a = c->attr, p = 0;
    unsigned tile = c->tile[z >> 4] | ((a & 240) << 12);
    while (p < s->pals && s->pal[p] != a >> 8) p++;
    const uint32_t *pens = p < s->pals ? s->rgb[p] : s_pens[s_pal_bank] + 16 * (a >> 8);
    if (lspc_animation_enabled()) {
        if (a & 8)
            tile = (tile & ~7u) | (lspc_anim_counter & 7);
        else if (a & 4)
            tile = (tile & ~3u) | (lspc_anim_counter & 3);
    }
    const uint8_t *g = s_spr + ((tile & s_spr_tiles_mask) << 8) + 16 * ((z & 15) ^ ((a & 2) ? 15 : 0));
    for (int j = 0; j < 16; j++) {
        if (!s_zoom_x[(c->zoom >> 8) & 15][j]) continue;
        int ink = g[(a & 1) ? 15 - j : j];
        if (LEAVE_WALLED(s, x - pad)) {
            x++;
            continue;
        }
        if (ink && (s->side < 0 ? x >= 0 && x < pad + 8 : x >= pad + 312 && x < ng_screen_w)) {
            uint32_t n = pens[ink];
            if (v->light < 255)
                n = 0xff000000u | (n >> 16 & 255) * v->light / 255 << 16 | (n >> 8 & 255) * v->light / 255 << 8 |
                    (n & 255) * v->light / 255;
            if (alpha < 255) {
                uint32_t o = row[x];
                n = 0xff000000u;
                for (int k = 0; k < 24; k += 8)
                    n |= (((pens[ink] >> k & 255) * alpha + (o >> k & 255) * (255 - alpha)) / 255) << k;
            }
            row[x] = n;
        }
        x++;
    }
}

// Before a picture's first line: was a state loaded, rewound, or the board reset?
static void leave_frame(void) {
    if (leave_again()) return;
    if (!leave_on()) {
        if (lv.live) leave_forget();
        return;
    }
    lv.live = 1;
    if (ng_frame_start < lv.last || ng_frame_start - lv.last > 8 * NG_CLOCKS_PER_FRAME) leave_forget();
    lv.last = ng_frame_start;
    lv.live = 1;
}
