// The city streamer changes descriptors up to one ring before the outgoing facade leaves the display. Locate each
// column in its own map while using a single latched origin and shared cache for both.
static unsigned city_cell(const MS2MapInfo *m, int world, int row) {
    if (m->descriptor == 0xe6da8 && world >= 0 && world < 200 && row >= -8 && row < 20)
        return 0x335d48 + 4 * (world * 28 + row + 8);
    int col = map_column(m, world);
    return col < 0 || row < 0 || row >= (int)m->height ? 0 : m->map + 4 * (col * m->height + row);
}

// Train tracks and skyline rotate through the SCB ring even when the ROM descriptor is temporarily empty. Recover
// phase from live columns.
// X's tree and bridge strips start on different source rows. Match each SCB to its actual sequence, including disabled
// edge strips. Index by first nonblank tile to avoid scanning 9408 records per slot.
static int track_start[32], track_rows[32];
// The tree map (0x3210a0, 392 columns of 24) is streamed into its 32 slots only as far as the 4:3 picture. A slot in
// the wide margin still holds the previous stretch. Its own column is found from the slots on screen: per block of 32
// columns, the distance between the scroll's column and the map's.
static int track_col[32], track_pick, track_score;

static struct {
    int block, base;
} track_block[4];

static int track_row(int n) {
    static uint16_t head[65536], link[392 * 24];
    static const uint8_t *cart;
    if (cart != ms2_p) {
        cart = ms2_p;
        memset(head, 0, sizeof head);
        for (int i = 0; i < 392 * 24; i++) {
            unsigned t = ms2_word(0x3210a0 + 4 * i);
            link[i] = head[t];
            head[t] = i + 1;
        }
    }
    int skip = 0;
    while (skip < 24 && !lspc_vram[n * 64 + 2 * skip]) skip++;
    if (skip == 24) return -1;
    int score = 1, best = -1;
    track_pick = -1;
    track_score = 0;
    for (int k = head[lspc_vram[n * 64 + 2 * skip]]; k; k = link[k - 1]) {
        int i = k - 1 - skip, row = (k - 1) % 24 - skip;
        if (row < 0) continue;
        int a = 0;
        while (a + row < 24 && ms2_word(0x3210a0 + 4 * (i + a)) == lspc_vram[n * 64 + 2 * a] &&
            ms2_word(0x3210a2 + 4 * (i + a)) == lspc_vram[n * 64 + 2 * a + 1])
            a++;
        if (a > score && a > skip) {
            score = a;
            best = row;
            track_pick = (i + 24 * 32) / 24 - 32;
            track_score = a - skip;
        }
    }
    return best;
}

// Is the live strip n what the map has in this column? A strip that is empty or switched off matches an empty column.
static int track_same(int n, int col) {
    if (col < 0 || col >= 392) return 0;
    int skip = 0, off = !(lspc_vram[0x8200 + n] & 63);
    while (skip < 24 && !lspc_vram[n * 64 + 2 * skip]) skip++;
    if (off || skip == 24) {
        for (int r = 0; r < 24; r++)
            if (ms2_word(0x3210a0 + 4 * (col * 24 + r))) return 0;
        return 1;
    }
    for (int top = 0; top < 24; top++) {
        int a = 0;
        while (a + top < 24 && ms2_word(0x3210a0 + 4 * (col * 24 + top + a)) == lspc_vram[n * 64 + 2 * a]) a++;
        if (a + top == 24 && a > skip) return 1;
    }
    return 0;
}

static int train_ring(int k, int ring) {
    int phase = 0, top = 0, rows = 0, agree = 0;
    int active = 0, dx[32], dy[32], height[32];
    int prev = 0, base = 0, known = 0, vote[32];
    if (ring == 33) {
        MS2MapInfo q;
        known = ms2_map_info(ms2_p, bus_wram(), 1, &q) && q.map == 0x3210a0 && q.width == 392;
        if (known) {
            prev = q.previous_x;
            base = q.base_column;
        }
        for (int j = 0; j < 32; j++) vote[j] = 1 << 30;
    }
    for (int j = 0; j < 32; j++) {
        int n = ring + j, x = ms2_x(n), t = lspc_vram[0x8200 + n];
        int row = ring == 33 ? track_row(n) : 0;
        if (ring == 33 && known && row >= 0 && track_score >= 15 && x >= 0 && x < 320 && (t & 63) && !(t & 64))
            vote[j] = ext_world_column(j, x, prev) - track_pick;
        if (ring == 33) {
            track_start[j] = row < 0 ? 0 : row;
            track_rows[j] = row < 0 ? 0 : 24 - row;
        }
        if (x < 0 || x >= 320 || !(t & 63) || (t & 64) || (lspc_vram[0x8000 + n] & 4095) != 4095 || row < 0) continue;
        dx[active] = x - 16 * j;
        dy[active] = 512 - (t >> 7) - 16 * row;
        height[active++] = t & 63;
    }
    for (int a = 0; a < active; a++) {
        int count = 0;
        for (int b = 0; b < active; b++) count += !((dx[a] - dx[b]) & 511) && !((dy[a] - dy[b]) & 511);
        if (count > agree) {
            agree = count;
            phase = dx[a];
            top = dy[a];
            rows = height[a];
        }
    }
    if (agree < 6) return 0;
    EdgeMap *p = &planes[k];
    p->m = (MS2MapInfo){0};
    p->m.ring = ring;
    p->m.height = rows > 32 ? 32 : rows;
    if (ring == 33) p->m.height = 24;
    p->x = phase;
    p->y = top;
    p->live_ring = 2;
    if (ring == 33) {
        for (int j = 0; j < 32; j++) track_col[j] = -1;
        if (known) {
            // The blocks on screen, by their votes.
            for (int j = 0; j < 32; j++)
                if (vote[j] != 1 << 30) {
                    int n = 0;
                    for (int i = 0; i < 32; i++) n += vote[i] == vote[j];
                    int w = ext_world_column(j, ms2_x(33 + j), prev), b = w >> 5;
                    if (n >= 2) {
                        track_block[b & 3].block = b + 1;
                        track_block[b & 3].base = vote[j];
                    }
                }
            // The map only goes on past an edge if the last two strips on screen are its own. Where the game has
            // stopped drawing it (open sky, the night boss) the margin keeps what the slots hold.
            int goes[2] = {0, 0};
            for (int j = 0; j < 32; j++) {
                int x = ms2_x(33 + j), w = ext_world_column(j, x, prev), b = w >> 5,
                    side = x >= 272 && x < 304 ? 1
                    : x >= 0 && x < 32         ? 0
                                               : -1;
                if (side >= 0 && track_block[b & 3].block == b + 1 && track_same(33 + j, w - track_block[b & 3].base))
                    goes[side]++;
            }
            for (int j = 0; j < 32; j++) {
                int x = ((phase + 16 * j + 128) & 511) - 128, w = ext_world_column(j, x, prev), b = w >> 5,
                    at = 1 << 30;
                if ((x > 296 && goes[1] > 1) || (x < 8 && goes[0] > 1)) {
                    if (track_block[b & 3].block == b + 1)
                        at = track_block[b & 3].base;
                    else if (x > 296 && track_block[(b - 1) & 3].block == b)
                        at = base > track_block[(b - 1) & 3].base ? base : track_block[(b - 1) & 3].base;
                }
                if (at != 1 << 30 && w - at >= 0 && w - at < 392) track_col[j] = w - at;
            }
        }
    }
    slot_for[ring] = k + 1;
    return 1;
}

static int x_train_phase(const uint8_t *ram, int k) {
    if (ms2_dir32(ram + 0xd7b6 + 46) == 0xb8566) {
        if (k == 2 && !ms2_dir32(ram + 0xe83e + 46) && train_ring(k, 1)) return 1;
        if (k == 1 && ms2_dir_signed(ram + 0xd7b6 + 50) != 0 && train_ring(k, 33)) return 1;
        if (k == 0 && (ms2_dir32(ram + 0xc72e + 46) == 0xb8600 || ms2_dir32(ram + 0xc72e + 46) == 0xb8550)) {
            // At the engine handoff three sections share one ring. Use the actual slot x positions, even when a
            // section contains deliberately empty columns.
            int pred = ms2_dir_signed(ram + 0xc72e + 28), phase = 0, agree = 0;
            int top = 0, seen = 0, ring = ms2_dir16(ram + 0xc72e + 44) + 1;
            if (ring > 349) return 0;
            for (int j = 0; j < 32; j++) {
                int n = ring + j, x = ms2_x(n), t = lspc_vram[0x8200 + n];
                int world = j + 32 * ((x - pred - 16 * j + 256) >> 9);
                if (x < 0 || x >= 320 || abs(x - world * 16 - pred) > 24) continue;
                if (!agree) phase = x - world * 16;
                if (x - world * 16 == phase) agree++;
                if (world < 260 && (t & 63)) {
                    top = -(t >> 7);
                    seen = 1;
                }
            }
            if (agree >= 12 && phase >= -4192) {
                EdgeMap *l = &planes[0];
                l->x = phase;
                {
                    // The car bobs, and its strips are switched off for a frame now and then. The last height is
                    // kept.
                    static int held;
                    static int64_t at;
                    if (seen)
                        held = top < -256 ? top + 512 : top;
                    else if (ng_frame_start - at > 4 * NG_CLOCKS_PER_FRAME || ng_frame_start < at)
                        held = -48;
                    at = ng_frame_start;
                    l->y = held;
                }
                l->m = (MS2MapInfo){0};
                l->m.ring = ring;
                l->m.height = 20;
                l->live_ring = 3;
                slot_for[ring] = 1;
                return 1;
            }
        }
    }
    return 0;
}

// NGH-250 streams the land battleship through a separate ring. Each strip is top-trimmed independently, aligned on the
// same bottom. Capture its actual changing tiles and palette as the hull lists and sinks.
static int x_hull_skip[20];

static int x_hull_phase(EdgeMap *p, MS2MapInfo m, int k) {
    int xpos[20], ypos[20], hits = 0;
    for (int j = 0; j < 20; j++) {
        int n = m.ring + j, t = lspc_vram[0x8200 + n], h = t & 63;
        int count = 0;
        while (count < 13 && (lspc_vram[n * 64 + 2 * count + 1] & 0xfef0) == 0x7040) count++;
        x_hull_skip[j] = 13 - count;
        if (!h || h != count || (t & 64) || (lspc_vram[0x8000 + n] & 4095) != 4095) continue;
        xpos[hits] = ms2_x(n) - 16 * j;
        ypos[hits++] = ((512 - (t >> 7) - 16 * (13 - h) + 256) & 511) - 256;
    }
    int best = 0;
    for (int a = 0; a < hits; a++) {
        int count = 0;
        for (int b = 0; b < hits; b++) count += xpos[a] == xpos[b] && ypos[a] == ypos[b];
        if (count > best) {
            best = count;
            p->x = xpos[a];
            p->y = ypos[a];
        }
    }
    if (!best) return 0;
    p->live_ring = 4;
    p->m = m;
    p->frame = ng_frame_start;
    slot_for[m.ring] = k + 1;
    return 1;
}

static int x_city_phase(EdgeMap *p, MS2MapInfo m, int k) {
    if (m.map == 0x332468 && m.ring == 33 && m.width == 20 && m.height == 13) return x_hull_phase(p, m, k);
    // During the pursuit the same 32 SCB columns are recycled independently of the preceding static map. The
    // hidden slots retain their tiles even after their enable bits are cleared.
    if (m.descriptor == 0xe6da8 && m.previous_x <= -5136) {
        int phase = 0, count = 0, kick = 0; // The boss's death shakes the ground up and down
        for (int j = 0; j < 32; j++) {
            int n = m.ring + j, t = lspc_vram[0x8200 + n], sx = ms2_x(n);
            if ((t & 127) != 33 || abs((t >> 7) - 184) > 24 || sx < -16 || sx > 319) continue;
            int world = j + 32 * ((sx - m.previous_x - 16 * j + 256) >> 9);
            int anchor = sx - 16 * world;
            if (abs(anchor - m.previous_x) > 24) continue;
            if (!count) {
                phase = anchor;
                kick = t >> 7;
            }
            count += anchor == phase && t >> 7 == kick;
        }
        if (count >= 12) {
            p->live_ring = 1;
            p->x = phase;
            p->y = -kick;
            p->m = m;
            p->frame = ng_frame_start;
            slot_for[m.ring] = k + 1;
            return 1;
        }
    }
    p->live_ring = 0;
    return 0;
}

// The way out of Mission 4's marsh: the houses behind it end under the gate, and their next map (0x3415c8, column 194
// of the street) comes a screen later. On the right it is there already.
static int x_marsh_gate(const EdgeMap *p, int x, int line, uint32_t *pixel) {
    const EdgeMap *street = &planes[0];
    int u = x - street->x - 194 * 16;
    if (p->m.map != 0x33b4c8 || street->m.map != 0x33bcc8 || street->frame != ng_frame_start || u < 10 * 16) return 0;
    unsigned pen = x_temple_tex(0x3415c8, 36, u, line - street->y + 48);
    if (pen) *pixel = s_pens[s_pal_bank][pen];
    return 1;
}

static int x_start34(const EdgeMap *p, int u, int y, uint32_t *pixel) {
    if (p->m.map == 0x335d48 && y >= 256 && u >= 80 * 16 && u < 88 * 16) {
        // The way down after the bus: the street's lower stones begin at column 88. Left of it they go on turned round.
        unsigned pen = x_temple_tex(p->m.map, p->m.height, 176 * 16 - 1 - u, y);
        if (pen) *pixel = s_pens[s_pal_bank][pen];
        return 1;
    }
    if (u >= 0 || u < -48) return 0;
    int x, d = -u - 1;
    switch (p->m.map) {
    case 0x3210a0:
        if (y < 208) return 1;
        if (y < 229) {
            if (y < 223 + d / 8) return 1;
            x = (d * 5 / 7) % 13;
            y -= ((x + d) * 2) / 11;
        } else
            x = u + (y < 272 ? 192 : 256);
        break;
    case 0x32a3a0:
        x = u + 192;
        break;
    case 0x33b4c8:
        x = u + 128;
        break;
    case 0x335d48:
        x = 1098 + u;
        if (y >= 185 && y < 203) x = 198 + u;
        if (y >= 203) x = 1096 + u;
        break;
    default:
        return 0;
    }
    unsigned pen = x_temple_tex(p->m.map, p->m.height, x, y);
    if (pen) *pixel = s_pens[s_pal_bank][pen];
    return 1;
}
