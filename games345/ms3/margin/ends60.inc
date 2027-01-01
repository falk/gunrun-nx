// SPDX-License-Identifier: GPL-3.0-only
// Included by romfill.inc, inside ms3rom. What stands past the end of a map where the picture fades away into a new
// area: another stretch of the game's own map, or black, in front of anybody walking on. Margins only. One row a place:
// on = false leaves it as it was.
struct End {
    bool on;
    uint32_t base;   // The layer's map
    int from, to;    // pixels of the layer (column 0 = 0) the row is about
    int top, bottom; // And its lines

    enum { Art, Turned, Black, Keep } what;

    int u, v;                   // Art: the pixel of the map shown at (from, top), Turned: from there leftwards
    bool cover;                 // nobody is seen in front of it
    const char *edge = nullptr; // How far past the map it begins on each line, a hex digit a line
    uint32_t map = 0;           // Another map the art is from (0: its own)
    int rows = 16;              // And how many rows high that one is
    bool standing = false;      // Only while the wall before it stands (Layer::cut)
};

constexpr const char *mineEdge =
    "0000000000123456789abcdefedefedefeddcba98889876556543221223344456789abcdeeddcbaabbbbcdedcdcbabbbaabcbbabcba9878766"
    "6543222344321012345678876554544443433222345677765444321111122333432101000123456789876676543456789ababcdcba98765565"
    "4332121011000000000000000000";
constexpr const char *tubeEdge =
    "000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
    "0000000001233333456767899abcdefededcbcba987776789abbccddcbaa9989ababcdeddcbbcbbcdefedccbcdcdcbba988887898777665443"
    "3212333344321000000000000000";
constexpr const char *ringsEdge =
    "000000000000000000000000000000000000000000000000000000012345676765543455676656677767767767654345544343334566766543"
    "345443232101210000000000011111233454332334455555445567777667676777767765676777777665455432100012101221122234555556"
    "777665432101111122112111222333344433321122223344333332123345454455555445567777777677665432100000000000000000";
constexpr const char *harbourFoot =
    "000000000000000000000000000000000000000000000000000000123444332212233222344322101223432221000012222332223445432112"
    "234322100000001234555677655666676555676776777776543332100122232123432210000012222332222343212210000000000000000000"
    "0000000000000000000000000000";
constexpr const char *harbourEdge =
    "000000000000000000000000000000000000000000012345665432100000000011000112344456766554333332100001222212222334567666"
    "777666666667777677776677777655677777767765444323223333210000123454433444343344345676677654433432100000000000000000"
    "0000000000000000000000000000";
constexpr End ends[] = {
    // Mission 2, the harbour's end: the broken wall closes past the last column (another stretch of the same wall), the
    // foot of the wall goes on as it was; not the hole turned round
    {true, 0x2325c0, 632, 688, 0, 180, End::Art, 480, 0, false, harbourEdge},
    {true, 0x2325c0, 632, 688, 180, 256, End::Art, 592, 180, false, harbourFoot + 180},
    // Mission 5, the room of rings: past the last column of its front layer another stretch of the room, not
    // the layer turned round
    {true, 0x22a5d0, 280, 336, 0, 336, End::Art, 493, 6, false, ringsEdge, 0x3bc080, 21},
    // Mission 3, the hall of lifts: the upper walkway and its rails go on past the map's end (a plain stretch of them)
    {true, 0x3b1ef0, 832, 896, 0, 112, End::Art, 624, 0, false},
    // and its floor under them; the rails on the wall's foot turned round
    {true, 0x3b1ef0, 832, 896, 208, 224, End::Turned, 831, 208, false},
    {true, 0x3b1ef0, 832, 896, 224, 272, End::Art, 576, 224, false},
    // Mission 3, under water: the two sunken towers that bar the way, turned round
    {true, 0x246230, 1152, 1208, 0, 256, End::Turned, 1151, 0, false, nullptr, 0, 16, true},
    {true, 0x246230, 2304, 2360, 0, 256, End::Turned, 2303, 0, false, nullptr, 0, 16, true},
    // Mission 5, the ship's corridor: the opening behind the shutter has a dark frame on its right as on its left, and
    // past
    // it the corridor's own plain wall
    {true, 0x415460, 3872, 3882, 0, 192, End::Black, 0, 0, true},
    {true, 0x415460, 3882, 3960, 0, 192, End::Art, 1930, 80, true},
    {true, 0x415460, 3872, 3960, 192, 336, End::Keep, 0, 0, true},
    // Mission 5, the flesh tunnel: the door at its end has its other post
    {true, 0x5b5d80, 264, 340, 104, 196, End::Turned, 216, 104, true},
    {true, 0x5b5d80, 264, 340, 0, 512, End::Turned, 263, 0, true},
    // Mission 4, the shrine on the pier: out behind its second post
    {true, 0x223d08, 480, 568, 0, 512, End::Keep, 0, 0, true},
    {true, 0x223588, 480, 568, 0, 512, End::Keep, 0, 0, true},
    // Mission 4, the mine: its timbering ends against the rock it began with
    {true, 0x4382ac, 1656, 1712, 0, 256, End::Art, 96, 0, true, mineEdge},
    {true, 0x434eac, 1656, 1712, 0, 256, End::Art, 96, 0, true, mineEdge},
    // Mission 5, the cave of tubes: another chamber like the one passed begins there, out behind its first curtain
    {true, 0x43b32c, 952, 1012, 0, 256, End::Art, 212, 0, true, tubeEdge},
    // Mission 4, under the ceiling of spikes: a block of the ceiling's own stone stands at the end
    {true, 0x3b9680, 954, 1012, 0, 201, End::Art, 26, 0, true, nullptr, 0x3ba580},
    {true, 0x3b9680, 954, 1012, 201, 256, End::Keep, 0, 0, true},
    // Mission 2, the ice cave: its wall comes round every 8 columns, to the left of the map as well (the game goes on
    // so)
    {true, 0x231240, -256, 0, 0, 304, End::Art, 0, 0, false},
    // Mission 5, the start of the mothership's corridor: its wall comes round every 8 columns, the puddle
    // spreads as far to the left again
    {true, 0x5b5320, -64, 0, 201, 215, End::Turned, 63, 201, false},
    {true, 0x5b5320, -64, 0, 0, 256, End::Art, 64, 0, false},
    // Mission 4, the pyramid climb: the hill's face goes on to the right course by course, its stones whole
    {true, 0x317b3c, 520, 568, 320, 448, End::Art, 264, 320, false,
        "000000000000000000000000121000000000000000000000000000000000000000000000000000000000123210000000000012221000"
        "00012344567878989987"},
    {true, 0x317b3c, 520, 568, 448, 480, End::Art, 374, 448, false,
        "11112321123443211234433211233444"},
    {true, 0x317b3c, 520, 568, 480, 528, End::Art, 321, 480, false,
        "987889998888778787656767876787898788778999998766"},
    {true, 0x317b3c, 520, 568, 528, 560, End::Art, 358, 528, false,
        "32321211012101210112343455567876"},
    {true, 0x317b3c, 520, 568, 560, 608, End::Art, 269, 560, false,
        "556778765433232100123454332111232101112343221000"},
    {true, 0x317b3c, 520, 568, 608, 640, End::Art, 198, 608, false,
        "11233334444454544455655432100101"},
    {true, 0x317b3c, 520, 568, 640, 688, End::Art, 155, 640, false,
        "233211232111234556654321001212334566767876677899"},
    {true, 0x317b3c, 520, 568, 688, 736, End::Art, 199, 688, false,
        "888888998989888766656667666676544556789876776665"},
    {true, 0x317b3c, 520, 568, 736, 768, End::Art, 470, 736, false,
        "00010001233445676544456565543210"},
    // Mission 4, the nest of the bugs: other growth stands left of its first wall
    {true, 0x294c20, -48, 0, 0, 256, End::Art, 1552, 0, false,
        "000000000000000000000000000000000000000000000000000000000000000000000000121000000000000000111122333210000000"
        "000000001000001222232333344432333444321000000000000123344433434323344322222222222223322222222210000000011111"
        "1112344434444321000000000000000000000000"},
    // Mission 3, the cave behind the sea: its rocks come round every 8 columns
    {true, 0x3b2cc0, -48, 0, 0, 256, End::Art, 80, 0, false},
    // Mission 2, the ice cave to the right as to the left
    {true, 0x231240, 512, 560, 0, 304, End::Art, 384, 0, false},
};

constexpr unsigned endKey(uint32_t base) { return (base >> 2 ^ base >> 11) & 255; }

constexpr auto endKeys = [] {
    std::array<bool, 256> k{};
    for (const End &end : ends) k[endKey(end.base)] = true;
    return k;
}();

// The rows of each key, in their order
constexpr auto endRows = [] {
    std::array<std::array<uint8_t, 17>, 256> k{}; // the number, then the rows
    for (size_t i = 0; i < std::size(ends); i++) {
        auto &of = k[endKey(ends[i].base)];
        of[++of[0]] = uint8_t(i);
    }
    return k;
}();

inline const End *endat(const Layer &layer, int x, int line, bool cover = false) {
    if (!endKeys[endKey(layer.base)]) return nullptr;
    const int u = x - layer.X, v = (line - layer.oy) & 511;
    const auto &rows = endRows[endKey(layer.base)];
    for (int i = 1; i <= rows[0]; i++) {
        const End &end = ends[rows[i]];
        if (end.on && end.base == layer.base && u >= end.from && u < end.to && v >= end.top && v < end.bottom &&
            (cover ? end.cover : end.what != End::Keep)) {
            if (end.standing && layer.cut == 1 << 20) continue;
            if (end.edge) {
                const char h = end.edge[v - end.top];
                const int cut = h <= '9' ? h - '0' : h - 'a' + 10;
                if (end.to ? u < end.from + cut : u >= -cut) continue;
            }
            return &end;
        }
    }
    return nullptr;
}
