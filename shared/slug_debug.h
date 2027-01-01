// The menu's Debug page in 1 to 5, X and 6: the makers' own switches, which are still in the programs. Two bytes of
// work RAM, bit by bit (10F000, in 1 100000), and one that lets the makers' menu open; the BIOS's developer mode is not
// needed. With every row off nothing is written, but once what an earlier picture, or a save, had on.
#pragma once
#include <settings.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace slugdebug {
constexpr const char *kPage = "Debug";
constexpr const char *kPageWords = "The makers' own tools for testing the game.";

struct Facts {
    char game;
    uint32_t word;                  // The switches, in work RAM
    uint16_t info, ground, destroy; // Bits of theirs; 0: not in this game
    uint32_t paused, open, allowed; // The makers' pause (0: none), its menu, and whether they let it be paused now
    uint32_t mayOpen;               // Not 0: D and Select do that. The pause alone asks it
};

inline const Facts *FactsOf(char game) {
    static const Facts all[] = {
        {'1', 0x0000, 0x0001, 0, 0, 0, 0, 0, 0},
        {'2', 0xF000, 0x0100, 0x1800, 0x0001, 0x1096, 0x1097, 0x1098, 0x1099},
        {'X', 0xF000, 0x0100, 0x1800, 0x0001, 0xC2BF, 0xC2BC, 0xC2BD, 0xC2BE},
        {'3', 0xF000, 0x0100, 0x1800, 0x0001, 0x5C24, 0x5C22, 0x5C23, 0xF002},
        {'4', 0xF000, 0x0100, 0x1800, 0x0001, 0xAA2A, 0xAA28, 0xAA29, 0xF002},
        {'5', 0xF000, 0x0100, 0x1800, 0x0001, 0x7DF0, 0x7DEE, 0x7DEF, 0xF002},
        {'6', 0, 1, 1, 1, 0x3FC32E, 0x3FC32C, 0, 0x38693C}, // Its switches are 32 bits: Frame6 in ms6play.cpp
    };
    for (const Facts &one : all)
        if (one.game == game) return &one;
    return nullptr;
}

// Board::featureWords, kept in saves: what is written now (the switches, kMenu, frames left to wipe), and whether the
// makers' menu was open since the machine was turned on
constexpr int kWritten = 40, kOpened = 41;
constexpr uint32_t kMenu = 1u << 16, kWipeInfo = 1u << 17, kWipeGround = 1u << 18;
constexpr uint32_t kOurs = 1u << 19; // The makers' pause is on because our row opened their menu
constexpr const char *kOpen = "Open debug menu";
constexpr const char *kOpenWords = "Works during a mission. A chooses, B goes back. The first row closes it.";
constexpr const char *kOpenOff = "Turn on Enable debug page first.";
constexpr const char *kOpenNone = "This game has no debug menu.";
constexpr const char *kOpenNot = "You can only open it during a mission.";

inline std::vector<recomp::FeatureInfo> Rows(char game) {
    std::vector<recomp::FeatureInfo> rows;
    const Facts *f = FactsOf(game);
    if (!f) return rows;
    rows.push_back({"debug_info", kPage, "Show game info", "Shows numbers like positions over the picture.", 0, {}});
    if (f->ground)
        rows.push_back({"debug_ground", kPage, "Show ground lines",
            "Draws the ground as lines. They show up once the picture moves.", 0, {}});
    if (f->destroy)
        rows.push_back({"debug_destroy", kPage, game == '6' ? "Slug attack destroys all enemies" : "D destroys all enemies",
            game == '6' ? "Press Slug attack to destroy every enemy on the screen."
                        : "Press D to destroy every enemy on the screen. D is V on the keyboard and Y on a gamepad, unless you changed it.", 0, {}});
    if (f->paused)
        rows.push_back({"debug_menu", kPage, "Enable debug page",
            "Lets you open the makers' debug menu in the game, under Esc > Training > Advanced > Debug. It's mostly in Japanese, and "
            "things can break. Autosave turns off once you've opened it, until you restart the game.",
            0, {}});
    return rows;
}

// fix: the text layer's map (VRAM 7000). Only what the switches put there, by the game's own blank
inline void Wipe(const Facts &f, uint16_t *fix, uint32_t what) {
    const uint16_t blank = f.game == '1' || f.game == '2' || f.game == 'X' ? 0x00FF : 0x0320;
    const auto clear = [&](int x, int y, int w, int h) {
        for (int c = x; c < x + w; c++)
            for (int r = y; r < y + h; r++) fix[c * 32 + r] = blank;
    };
    if (what & kWipeInfo) {
        if (f.game == '1')
            clear(23, 3, 14, 3), clear(10, 6, 4, 1);
        else
            clear(3, 6, 35, 5);
    }
    if (what & kWipeGround)
        for (int c = 1; c < 39; c++)
            for (int r = 6; r < 31; r++) {
                uint16_t &cell = fix[c * 32 + r];
                if ((cell >= 0x0BC8 && cell <= 0x0BDD) || cell == 0x035F || cell == 0x0321 || cell == 0x0680) cell = blank;
            }
}

// Before every frame. on: the rows' values, in Rows' order, or nullptr when none may be on (a run). playing: in a mission
template <class Board> void Frame(Board &b, char game, const int *on, bool playing, uint16_t *(*fix)(Board &)) {
    const Facts *f = FactsOf(game);
    if (!f) return;
    uint32_t &was = b.featureWords[kWritten];
    uint32_t want = 0;
    if (on) {
        if (*on++ > 0) want |= f->info;
        if (f->ground && *on++ > 0) want |= f->ground;
        if (f->destroy && *on++ > 0) want |= f->destroy;
        if (f->paused && *on > 0) want |= kMenu;
    }
    if (!want && !was) return;
    if (!playing) want &= was & kMenu; // (between missions the makers' own switches stay as they are)
    const uint32_t had = was & (0xFFFF | kMenu);
    if (f->paused && had & kMenu) {
        if (b.ram[f->paused]) want |= kMenu; // Nobody is left in the makers' pause, which only its own menu ends
        if (b.ram[f->open]) b.featureWords[kOpened] = 1;
    }
    uint32_t wipe = was & (kWipeInfo | kWipeGround), left = was >> 24;
    const uint32_t gone = had & ~want;
    if (gone & f->info) wipe |= kWipeInfo;
    if (gone & f->ground) wipe |= kWipeGround;
    if (gone & (f->info | f->ground)) left = 8; // (a step of the game that is under way may still draw)
    if (want & f->info) wipe &= ~kWipeInfo;
    if (want & f->ground) wipe &= ~kWipeGround;
    uint32_t off = had & 0xFFFF; // The bits to put out, but what a row still wants
    if (gone & kMenu) {          // With the makers' menu go the switches set on its own page of them
        off = 0xFFFF;
        const uint32_t set = b.ram[f->word] << 8 | b.ram[f->word + 1];
        if (set & f->info & ~want) wipe |= kWipeInfo, left = 8;
        if (set & f->ground & ~want) wipe |= kWipeGround, left = 8;
    }
    if (want & 0xFFFF || off) {
        // (only the rows' own bits: the Invincibility cheat is another switch of the same two bytes)
        const uint32_t kept = (b.ram[f->word] << 8 | b.ram[f->word + 1]) & ~off;
        b.ram[f->word] = static_cast<uint8_t>((kept | want) >> 8);
        b.ram[f->word + 1] = static_cast<uint8_t>(kept | want);
    }
    if ((want & kMenu && playing) || gone & kMenu) b.ram[f->mayOpen] = want & kMenu ? 1 : 0;
    if (wipe && left && playing) Wipe(*f, fix(b), wipe);
    left = wipe && left ? left - 1 : 0;
    was = want | (left ? wipe : 0) | (was & kOurs) | left << 24;
}

// The presses that open the makers' menu (D and Select: the pause; again: the menu), once Ask'ed, and those that end
// their pause after it is closed, which only the menu itself does (D and Select in it). Every frame, before the game's
class Opener {
public:
    enum Answer { kAsIs, kNothing, kPress, kNotNow };

    void Ask() { m_goal = kOpening, m_wait = 0; }

    template <class Board> Answer Step(Board &b, char game) {
        const Facts *f = FactsOf(game);
        uint32_t &written = b.featureWords[kWritten];
        if (!f || !f->paused || !(m_goal || written & kOurs)) return kAsIs;
        const bool paused = b.ram[f->paused] != 0, open = b.ram[f->open] != 0;
        if (m_goal == kOpening) {
            if (open && paused) {
                written |= kOurs;
                m_goal = kNone, m_wait = 0;
                return kNothing;
            }
            if (++m_wait > 90) { // Not in a mission, or a moment the makers don't let it be paused
                m_goal = kNone, m_wait = 0;
                if (paused) written |= kOurs;
                return kNotNow;
            }
            return written & kMenu ? Beat() : kNothing;
        }
        if (!paused) {
            written &= ~kOurs;
            m_goal = kNone, m_wait = 0;
            return kAsIs;
        }
        if (m_goal != kLeaving) { // In the menu; or just closed
            m_wait = open ? 0 : m_wait + 1;
            if (m_wait < 12) return kAsIs;
            m_goal = kLeaving, m_wait = 0;
        }
        m_wait++;
        return Beat();
    }

private:
    enum Goal { kNone, kOpening, kLeaving };
    Answer Beat() const { return m_wait % 16 < 6 ? kPress : kNothing; }
    int m_goal = kNone, m_wait = 0;
};
} // namespace slugdebug
