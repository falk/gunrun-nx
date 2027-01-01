#include "slug_attack.h"
#include "slug_attack_table.h"
#include "../slug_names.h"
#include "hud.h"
#include "menu_layout.h"
#include "menu_look.h"
#include "i18n.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <vector>

#ifdef SLUG_ATTACK_KEEP // A test build only: a run that starts at a save, to see it end after the ending
#include "runtime/game.h"

// kScoreAttack
namespace neogecomp {
namespace runngun {
void NoAttackKept(Board &board) { board.featureWords[0] = 1; }
} // namespace runngun
} // namespace neogecomp
#endif
namespace recomp {
extern int (*MenuLock)(const std::string &page, const std::string &title);
extern const char *MenuLockedWords;
}

namespace slugattack {
namespace {
using slugtable::Score;

enum State { kOff, kRun, kBox } state = kOff;

std::string folder, said, soldier;
uint32_t score = 0;
int away = 0;                       // frames since player 1 last played
bool seen = false;                  // The game has begun
bool fast = false;                  // The 200% processor was used, if only for a part of it: not Arcade speed
bool rapid = false, vulcan = false; // Rapid fire, Vulcan Fix: on at any time
std::vector<Score> table;
int place = 0, chosen = 0, held = 0, shown = 0;

long frames = 0; // The board's, since the run was asked for

int kind = kScoreRun;
bool timed = false;           // Against the clock: a Speedrun or Boss Rush
int bosses = 0;               // Boss Rush: how many there are
int only = 0;                 // ... or the mission of the one that is fought alone
std::string boss;             // ... and his name
int won = 0;                  // ... and frames since he was beaten
constexpr bool kBarOn = true; // Boss Rush: the boss health bar is shown whatever its setting says
slugtimer::Timer timer;
uint64_t framesOut = 0; // The clock when he was out
double rate = 60;
std::string level, lives;

std::string Time() { return slugtimer::Clock(timer.now.frames, rate); }

bool Finished() { return timer.now.state == slugtimer::Timer::kStands; }

void Log(const char *what) { // tests: SLUG_ATTACK_LOG=file
    static FILE *f = getenv("SLUG_ATTACK_LOG") ? fopen(getenv("SLUG_ATTACK_LOG"), "w") : nullptr;
    if (f) {
        fprintf(f, "%ld %s, score %lu, place %d, %s", frames, what, static_cast<unsigned long>(score), place,
            fast ? "optimized" : "arcade");
        if (timed)
            fprintf(f, ", %s %s, %llu frames, %d continues", Finished() ? "finished" : "not finished", Time().c_str(),
                static_cast<unsigned long long>(timer.now.frames), timer.now.continues);
        if (only) fprintf(f, ", %s", boss.c_str());
        else if (kind == kBossRush) fprintf(f, ", %d of %d bosses", timer.now.bosses, bosses);
        fprintf(f, "\n");
        fflush(f);
    }
}

constexpr int kAway = 90; // frames of CONTINUE or GAME OVER before the box

// The go-between's file for the game; without it, one beside the saves
std::filesystem::path Path() {
#ifdef _WIN32
    if (const wchar_t *e = _wgetenv(L"SLUG_ATTACK_TABLE"); e && *e) {
        return e;
    }
#else
    if (const char *e = getenv("SLUG_ATTACK_TABLE"); e && *e) {
        return e;
    }
#endif
    return folder.empty() ? std::filesystem::path() : std::filesystem::path(folder) / "score_attack.txt";
}

std::vector<Score> Table() {
    std::ifstream f;
    if (const std::filesystem::path p = Path(); !p.empty()) {
        f.open(p);
    }
    return slugtable::Read(f);
}

void Write(const std::vector<Score> &list) {
    const std::filesystem::path to = Path();
    if (to.empty()) {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(to.parent_path(), error);
    std::filesystem::path fresh = to;
    fresh += ".new";
    {
        std::ofstream f(fresh, std::ios::binary | std::ios::trunc);
        for (const Score &score : list) {
            f << slugtable::Line(score) << "\n";
        }
        f.close();
        if (!f) {
            std::filesystem::remove(fresh, error);
            return;
        }
    }
    std::filesystem::rename(fresh, to, error);
}

void Keep() { // The score into the table: `place` from 1, 0 if it has none
    table = Table();
    place = 0;
    if (!score) {
        return;
    }
    size_t at = 0;
    while (at < table.size() && table[at].points >= score) {
        at++;
    }
    if (at >= static_cast<size_t>(slugtable::kKept)) {
        return;
    }
    char when[16] = "-";
    const time_t now = time(nullptr);
    if (const tm *t = localtime(&now)) {
        strftime(when, sizeof when, "%Y-%m-%d", t);
    }
    const char *kind = getenv("SLUG_ATTACK_KIND");
    const std::string with = std::string(kind && *kind ? std::string(kind) + " " : "") +
        // One line: Metal Slug 6's build.sh replaces two pieces of it
        // clang-format off
        "speed=" + (fast ? "optimized" : "arcade") + " rapid_fire=" + (rapid ? "1" : "0") + " vulcan_fix=" + (vulcan ? "1" : "0");
        // clang-format on
    table.insert(table.begin() + static_cast<std::ptrdiff_t>(at), Score{score, when, soldier, with});
    if (table.size() > static_cast<size_t>(slugtable::kKept)) {
        table.resize(slugtable::kKept);
    }
    place = static_cast<int>(at) + 1;
    Write(table);
}

// What the menu may not change during a run, and what it shows there meanwhile (menu.cpp, MenuLock): -1 free, -2 the
// player's own, else the choice the run has. Nothing here is written to the settings
int Locked(const std::string &page, const std::string &title) {
    if (state == kOff) {
        return -1;
    }
    const auto is = [&](std::initializer_list<const char *> list) {
        return std::find(list.begin(), list.end(), title) != list.end();
    };
    if (page == recomp::layout::kCheats) {
        return 0;
    }
    if (page == recomp::layout::kTraining) {
        return is({"Practice point", "Rewind", "Fast forward", SLUG_MISSION, SLUG_PART}) ? 0 : -2;
    }
    if (page == "Debug") {
        return 0;
    }
    if (page == "Hit boxes") {
        return title == "Show hit boxes" ? 0 : -2;
    }
    if (kind == kBossRush && kBarOn && title == "Boss health bar") {
        return 1; // On
    }
    if (timed) { // The player's own, as they were when the run began
        return is({"Difficulty", "Lives", "Time limit", "Continues", "Continue", "Free play", "Machine", "System mode", "Speed",
                   "Slowdown", "Preset", "Screen shape", "Play area", "Version", "Save state", "Load state", recomp::layout::kTestMenu,
                   "Reset all options"})
            ? -2
            : -1;
    }
    if (is({"Difficulty", "Lives", "Time limit"})) {
        return 0; // The arcade's: 4, 3, 60
    }
    if (title == "Continues" || title == "Continue") {
        return 1; // Off
    }
    if (title == "Load state") {
        return 1; // free: its text says that the run ends
    }
    return is({"Free play", "Machine", "Speed", "Preset", "Screen shape", "Play area", "Version",
               recomp::layout::kInsertCoin, recomp::layout::kTestMenu, "Reset all options"})
        ? -2
        : -1;
}

const bool hooked = (recomp::MenuLock = Locked, true);

std::string Number(uint32_t v) {
    std::string s = std::to_string(v);
    for (int at = static_cast<int>(s.size()) - 3; at > 0; at -= 3) {
        s.insert(static_cast<size_t>(at), ",");
    }
    return s;
}

std::string Th(int n) { return std::to_string(n) + (n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"); }

const std::string &Dips() {
    static const std::string d = [] {
        const char *e = getenv("SLUG_ATTACK_BOARD");
        return std::string(e ? e : "");
    }();
    return d;
}
} // namespace

void Begin(const std::string &where, int which, const std::string &name) {
    static const char *const locked[] = {
        "Locked during Score attack.", "Locked during a Speedrun.", "Locked during a Boss Rush."};
    folder = where;
    kind = std::min(which, static_cast<int>(kBossRush));
    only = which - kind;
    boss = name;
    timed = kind != kScoreRun;
    timer = {};
    recomp::MenuLockedWords = locked[kind];
    state = kRun;
    seen = fast = rapid = vulcan = false;
    soldier = "Marco"; // 1 has no select
    score = 0;
    frames = 0;
    away = place = won = 0;
    table = timed ? std::vector<Score>() : Table();
    said.clear();
    static const bool once = (atexit(Leave), true); // The game closed in the middle of a run
    (void)once;
}

static void Open() { // The box
    state = kBox;
    chosen = shown = 0;
    Log("box");
    held = ~0; // What is down as it opens is no answer
}

bool Step(int player1, int mode, bool game, uint32_t points, bool processor) {
    frames++;
    if (state != kRun) {
        return state == kBox;
    }
    if (only && Finished()) { // The one boss is beaten: the box, once he has blown up, and no next mission
        if (++won > 4 * rate) {
            Open();
        }
        return state == kBox;
    }
    if (game && player1 == 1) {
        fast = fast || processor;
        if (!seen) {
            Log("begins");
        }
        seen = true;
        score = points;
        away = 0;
        return false;
    }
    if (!seen) {
        return false;
    }
    if (timed && player1 == 2) { // He may go on
        away = 0;
        return false;
    }
    // At the CONTINUE count, or back at the title: over. Out, but still in the game: its ending goes on, or GAME OVER
    if (!away) {
        away = 1;
        framesOut = timer.now.frames;
        Log(player1 == 2 ? "at the CONTINUE count" : "out");
    }
    if ((player1 != 2 && mode == 2) || ++away < kAway) {
        return false;
    }
    if (!timed) {
        Keep();
    }
    if (!Finished()) {
        timer.now.frames = framesOut;
    }
    Open();
    return true;
}

void Leave() {
    if (state == kRun && seen) {
        if (!timed) {
            Keep();
        }
        Log("left");
    }
    state = kOff;
}

void Drop() {
#ifdef SLUG_ATTACK_KEEP
    return;
#endif
    if (state == kRun) {
        static const char *const over[] = {"SCORE ATTACK IS OVER: A SAVE WAS LOADED",
            "THE SPEEDRUN IS OVER: A SAVE WAS LOADED", "THE BOSS RUSH IS OVER: A SAVE WAS LOADED"};
        Say(over[kind]);
        Log("a save was loaded");
    }
    state = kOff;
}

void Soldier(const char *name) { soldier = name; }

void Time(uint64_t frame, const slugtimer::Look &look, double itsRate) {
    if (state != kRun || kind != kSpeedrun) {
        return;
    }
    const slugtimer::Timer::Run was = timer.now;
    rate = itsRate;
    timer.Step(frame, look);
    if (was.state != timer.now.state) {
        Log(Finished() ? "the last hit" : "lands");
    }
    if (was.continues != timer.now.continues) {
        Log("goes on");
    }
}

void Fights(uint64_t frame, const slugtimer::Look &look, const slugboss::Look &his, int mission, int missions,
    double itsRate) {
    if (state != kRun || kind != kBossRush || away) { // (away: GAME OVER ends the fight too)
        return;
    }
    const slugtimer::Timer::Run was = timer.now;
    rate = itsRate;
    bosses = missions;
    timer.Step(frame, look, his.fight, his.beaten, mission == (only ? only : missions));
    if (was.state != timer.now.state) {
        Log(Finished() ? "the last hit" : timer.now.state == slugtimer::Timer::kRuns ? "a fight" : "it stands");
    }
    if (was.continues != timer.now.continues) {
        Log("goes on");
    }
}

void Rules(const std::string &itsLevel, const std::string &itsLives) { level = itsLevel, lives = itsLives; }

int Which() { return kind + only; }

bool Timed() { return state != kOff && timed; }

bool Rush() { return state != kOff && kind == kBossRush; }

int Only() { return Rush() ? only : 0; }

bool BossBar(bool wanted) { return wanted || (kBarOn && Rush()); }

std::string Clock() { return state == kRun && timed && seen ? Time() : std::string(); }

uint32_t ClockColor() { return Finished() ? 0xFF40D0FFu : 0xFFFFFFFFu; }

const char *NotHere() {
    static const char *const words[] = {"NOT IN SCORE ATTACK", "NOT IN A SPEEDRUN", "NOT IN A BOSS RUSH"};
    return words[kind];
}

const char *NoCheats() {
    static const char *const words[] = {
        "CHEATS ARE OFF IN SCORE ATTACK", "CHEATS ARE OFF IN A SPEEDRUN", "CHEATS ARE OFF IN A BOSS RUSH"};
    return words[kind];
}

void Used(bool rapidFire, bool vulcanFix) {
    if (state == kRun) {
        rapid = rapid || rapidFire;
        vulcan = vulcan || vulcanFix;
    }
}

void Say(const std::string &words) { said = words; }

std::string Said() {
    std::string s;
    s.swap(said);
    return s;
}

int AskedKind() {
    static const int asked = [] {
        const char *start = getenv("SLUG_START"), *save = getenv("SLUG_LOAD");
        if (!start || (save && *save)) {
            return -1;
        }
        return !strcmp(start, "attack") ? kScoreRun
            : !strcmp(start, "speedrun") ? kSpeedrun
            : !strncmp(start, "bossrush", 8) ? kBossRush + atoi(start + 8)
                                             : -1;
    }();
    return asked;
}

bool Asked() { return AskedKind() >= 0; }

bool AskedTimed() { return AskedKind() > kScoreRun; }

bool On() { return state != kOff; }

bool Playing() { return state == kRun; }

bool Over() { return state == kBox; }

void Second(bool start) {
    static bool was;
    if (start && !was && timed && state == kRun)
        Say(kind == kBossRush ? "A BOSS RUSH IS FOR ONE PLAYER" : "A SPEEDRUN IS FOR ONE PLAYER");
    was = start;
}

Hold Held() {
    const bool playing = state == kRun && seen;
    return {playing || state == kBox, (playing && !timed) || state == kBox, (playing && away > 0) || state == kBox,
        state == kBox};
}

std::string Readout() { // short: beside the game's own LEVEL and CREDIT, at the bottom
    if (state != kRun || timed) {
        return {};
    }
    if (table.empty()) {
        return "SCORE ATTACK";
    }
    return score > table[0].points ? "NEW BEST " + Number(score) : "BEST " + Number(table[0].points);
}

Answer Buttons(uint32_t now) {
    const uint32_t pressed = now & ~static_cast<uint32_t>(held);
    held = static_cast<int>(now);
    if (++shown < 45) { // The shoot button is still being pressed
        return kNothing;
    }
    if (pressed & (kUp | kLeft)) {
        chosen = 0;
    }
    if (pressed & (kDown | kRight)) {
        chosen = 1;
    }
    return pressed & kYes ? chosen ? kTitle : kAgain : kNothing;
}

int RestartToBegin(int which) {
    return which == kScoreRun ? Dips() == "other" ? 78 : 0 : Dips() != "run" ? 0 : 79 + which;
}

int RestartToTitle() { return Dips() == "run" ? 79 : 0; }

void Draw(port::Hud &hud) {
    if (state != kBox) {
        return;
    }
    hud.Layer(
        "attack" + std::to_string(chosen) + "," + std::to_string(score) + "," + std::to_string(place) +
            (timed ? "," + Time() + "," + std::to_string(kind) + boss : ""),
        [](uint32_t *pixels, int width, int height, float) {
            using namespace recomp;
            using namespace recomp::menu_look;
            const text::Canvas canvas{pixels, width, height};
            const Look look = height < 480 ? CrtLook(width, height) : WindowLook(width, height);
            const Type type{canvas, nullptr};
            const float u = look.u, pad = (look.crt ? 8 : 26) * u, usual = std::min(width - 24 * u, 560 * u),
                        step = text::kLineHeight * look.dot + 5 * u;
            const float unit = std::max(1.0f, std::round(look.dot * 1.5f)), big = unit + std::max(1.0f, look.dot),
                        gap = (look.crt ? 5 : 16) * u, buttonH = (look.crt ? 16 : 44) * u;
            // A score played other than usual says how, in a line of its own; without any, two columns
            const int count = static_cast<int>(table.size());
            const bool wide =
                std::any_of(table.begin(), table.end(), [](const Score &s) { return !slugtable::Differs(s).empty(); });
            const float rest = 2 * pad + 9 * unit + gap + 9 * big + gap + step + gap + step + gap + buttonH;
            const int rows = wide
                ? std::min(count, std::max(3, static_cast<int>((static_cast<float>(height) - 8 * u - rest) / step)))
                : std::min((count + 1) / 2, slugtable::kKept / 2);
            float w = usual; // wide enough for the longest of them, if the screen is
            const float number = type.Width("10. ", look.dot), widest = type.Width("99,999,999", look.dot);
            const auto how = [](const Score &s) {
                return slugtable::Label(s, [](const char *t) { return std::string(Tr(t)); });
            };
            for (const Score &s : table)
                w = std::min(static_cast<float>(width) - 24 * u,
                    std::max(w, std::ceil(2 * pad + number + widest + 12 * u + type.Width(how(s), look.small) + 1)));
            const bool rush = kind == kBossRush;
            const std::string result = timed
                ? Finished() ? Tr(only ? "You beat the boss!" : rush ? "You beat every boss!" : "You beat the game!")
                    : !timer.now.frames ? Tr("The run ended before it began.")
                                        : i18n::TrFormat("The run ended after {}.", {Time()})
                : !score                     ? Tr("No score this time.")
                : place == 1                  ? Tr("That's your new best score!")
                : place                       ? "That's your " + Th(place) + " best score."
                        : "Not in your best " + std::to_string(slugtable::kKept) + ". You need more than " +
                    Number(table.back().points) + ".";
            // A Speedrun or Boss Rush: how it was played, a line each
            const auto way = [](const char *name) {
                const char *k = getenv("SLUG_ATTACK_KIND");
                return slugtable::Value(Score{0, "", "", k ? k : ""}, name);
            };
            const auto given = [](const std::string &own, const char *name) {
                const char *e = getenv(name);
                return !own.empty() ? own : std::string(e ? Tr(e) : "");
            };
            std::vector<std::pair<const char *, std::string>> facts;
            if (timed) {
                const std::string shape = way("shape");
                facts = {{"Boss", boss},
                    {"Bosses beaten",
                             !rush || only || Finished() ? ""
                                                 : i18n::TrFormat("{} of {}",
                                                       {std::to_string(timer.now.bosses), std::to_string(bosses)})},
                    {"Speed", way("machine").empty() ? "" : Tr(fast ? "Optimized" : "Arcade")},
                    {"Difficulty", given(level, "SLUG_RUN_LEVEL")}, {"Lives", given(lives, "SLUG_RUN_LIVES")},
                    {"View",
                        shape == "4:3" ? shape
                                       : shape + ", " + Tr(way("area") == "original" ? "Original" : "Full width")},
                    {"Continues used", std::to_string(timer.now.continues)}};
                facts.erase(std::remove_if(facts.begin(), facts.end(), [](const auto &f) { return f.second.empty(); }),
                    facts.end());
            }
            const float listed = timed ? static_cast<float>(facts.size()) : rows ? static_cast<float>(rows + 1) : 0;
            const float h =
                pad + 9 * unit + gap + 9 * big + gap + step + gap + (listed ? listed * step + gap : 0) + buttonH + pad;
            const float x = std::round((width - w) / 2), y = std::round((height - h) / 2),
                        rim = std::max(1.0f, std::round(2 * u));
            canvas.Fill(0, 0, static_cast<float>(width), static_cast<float>(height), {0, 0, 0, 150});
            FillRound(canvas, x - rim, y - rim, w + 2 * rim, h + 2 * rim, 5 * u, {12, 12, 7, 255});
            FillRound(canvas, x, y, w, h, 4 * u, {96, 96, 72, 255});
            FillRound(
                canvas, x, y + rim, w, h - rim, 4 * u, text::Color{look.panel.r, look.panel.g, look.panel.b, 255});
            Hazard(canvas, x, y + rim, w, 6 * u);
            const auto middle = [&](float at, const std::string &s, text::Color c) {
                type.Draw(std::round(x + (w - type.Width(s, look.dot)) / 2), at, look.dot, c, s);
            };
            const auto arcade = [&](float at, float dots, const std::string &s) {
                Arcade(canvas, x + (w - slug_arcade_width(s.c_str()) * dots) / 2, at, dots, s);
            };
            float ty = y + pad;
            arcade(ty, unit, rush ? "BOSS RUSH" : timed ? "SPEEDRUN" : "SCORE ATTACK");
            ty += 9 * unit + gap;
            arcade(ty, big, !timed ? Number(score) : Finished() ? Time() : "NOT FINISHED");
            ty += 9 * big + gap;
            middle(ty, result, look.textColor);
            ty += step + gap;
            float cx = x + w / 2; // (further to the left where a long name needs the room: two bosses)
            for (const auto &[name, value] : facts) {
                cx = std::min(cx, x + w - pad - gap / 2 - type.Width(value, look.dot));
            }
            cx = std::round(cx);
            for (const auto &[name, value] : facts) {
                type.Draw(cx - gap / 2 - type.Width(Tr(name), look.dot), ty, look.dot, look.dim, Tr(name));
                type.Draw(cx + gap / 2, ty, look.dot, look.textColor, value);
                ty += step;
            }
            ty += facts.empty() ? 0 : gap;
            if (rows) {
                middle(ty, Tr("Best scores"), look.dim);
                ty += step;
                const float column = wide ? w - 2 * pad : (w - 2 * pad - gap) / 2;
                for (int k = 0; k < (wide ? rows : count); k++) {
                    // Its own place always, if there is no room for all
                    const int i = wide && k == rows - 1 && place > rows ? place - 1 : k;
                    const float cx = wide ? x + pad
                        : count < 2       ? x + (w - column) / 2
                                          : x + pad + (i >= rows ? column + gap : 0),
                                cy = ty + static_cast<float>(wide ? k : i % rows) * step;
                    const bool mine = i + 1 == place;
                    if (mine) {
                        canvas.Fill(cx - 4 * u, cy - 3 * u, column + 8 * u, 7 * look.dot + 6 * u, look.accent);
                    }
                    const text::Color ink = mine ? look.onAccent : look.textColor;
                    const std::string points = Number(table[static_cast<size_t>(i)].points);
                    type.Draw(cx, cy, look.dot, ink, std::to_string(i + 1) + ".");
                    type.Draw(wide ? cx + number + widest - type.Width(points, look.dot)
                                   : cx + column - type.Width(points, look.dot),
                        cy, look.dot, ink, points);
                    if (wide) {
                        const float from = cx + number + widest + 12 * u;
                        type.Draw(from, cy, look.small, mine ? look.onAccent : look.dim,
                            type.Fit(how(table[static_cast<size_t>(i)]), look.small, cx + column - from));
                    }
                }
                ty += static_cast<float>(rows) * step + gap;
            }
            const char *names[2] = {"Play again", "Back to the title"};
            const float bw = (w - 2 * pad - gap) / 2;
            for (int i = 0; i < 2; i++) {
                const float bx = x + pad + static_cast<float>(i) * (bw + gap);
                FillRound(canvas, bx, ty, bw, buttonH, 4 * u,
                    i == 0 ? text::Color{184, 40, 24, 255} : text::Color{74, 76, 54, 255});
                if (chosen == i) {
                    Ring(canvas, bx - rim, ty - rim, bw + 2 * rim, buttonH + 2 * rim, std::max(1.0f, std::round(3 * u)),
                        look.accent);
                }
                const std::string name = Tr(names[i]);
                type.Draw(bx + (bw - type.Width(name, look.dot)) / 2, std::round(ty + (buttonH - 7 * look.dot) / 2),
                    look.dot, {255, 255, 255, 255}, name);
            }
        },
        true);
}
} // namespace slugattack

extern "C" int slug_attack_on(void) { return slugattack::On(); }

extern "C" const char *slug_attack_not_here(void) { return slugattack::NotHere(); }

extern "C" void slug_attack_rapid(void) { slugattack::Used(true, false); }
