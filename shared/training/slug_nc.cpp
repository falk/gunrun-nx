/* The board as neogecomp's facts (runtime/runngun.cpp, games/<id>/src/game.cpp, compiled as they are) see it, and their
 * hooks: places in the game's program where they look at, or change, the 68000's registers. While a tool that needs
 * them is on, exec.c runs the program instruction by instruction (its own exact loop, the one it always uses near the
 * vertical blank) and asks slug_hook at those places. With everything off, slug_hooking is 0 and nothing here runs. */
#include "slug_nc.h"
#include "slug_vulcan.h"
#include "slug_attack.h"
#include "../slug_debug.h"
#include "../slug_names.h"
#include "runtime/native68k.h"
#include "runtime/runngun.h"
#include "runtime/hit_boxes.h"
#include <m68k.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

extern "C" {
uint8_t *bus_wram(void);
uint8_t *bus_backup_ram(void);
uint16_t bus_peek16(uint32_t);
int slug_hooking;
uint8_t slug_hook_map[0x100000 / 16];
int slug_hook(uint32_t pc);
int slug_board_freeplay(void); /* neogeo.c */
extern int ng_screen_w, ng_cpu_factor;
}

namespace neogecomp {
int boxSide;
uint64_t boxStep = 1;

namespace runngun {
void Loaded(Board &b);
uint32_t MissionPlus(const Board &b);
bool GameOn(const Board &b);
void NoAttack(Board &b);
bool Picking(const Board &b);
} // namespace runngun

namespace {
Board board;

struct Hook {
    uint32_t at;
    HookFn fn;
};

std::vector<Hook> hooks;
bool landed; /* 1: Invincibility is a hook, not the game's own switch */
} // namespace

uint8_t Program::operator[](size_t at) const {
    const uint32_t a = static_cast<uint32_t>(at < 0x100000 ? at : at + 0x100000); // The bank mapped now, at 200000
    return static_cast<uint8_t>(bus_peek16(a) >> (a & 1 ? 0 : 8));
}

uint32_t M68K::Pop32() {
    const uint32_t at = a[7];
    a[7] += 4;
    return static_cast<uint32_t>(bus_peek16(at)) << 16 | bus_peek16(at + 2);
}

void AddHook(uint32_t address, const char *name, HookFn fn) {
    if (!std::strcmp(name, "attack landed")) landed = true;
    hooks.push_back({address, fn});
    slug_hook_map[address >> 4] |= static_cast<uint8_t>(1u << (address >> 1 & 7));
}

const std::string &SavesDir() { /* Only Score attack's table goes there */
    static const std::string dir = [] {
        const char *e = std::getenv("SLUG_HOME");
        return std::string(e ? e : "");
    }();
    return dir;
}
} // namespace neogecomp

using namespace neogecomp;

extern "C" int slug_hook(uint32_t pc) {
    bool moved = false;
    for (const Hook &h : hooks) {
        if (h.at != pc) continue;
        M68K c{{}, {}, pc, board, 0};
        for (int i = 0; i < 8; i++) {
            c.d[i] = m68k_get_reg(nullptr, static_cast<m68k_register_t>(M68K_REG_D0 + i));
            c.a[i] = m68k_get_reg(nullptr, static_cast<m68k_register_t>(M68K_REG_A0 + i));
        }
        const uint32_t sr = m68k_get_reg(nullptr, M68K_REG_SR);
        c.flagC = sr & 1;
        const M68K was = c;
        const bool gone = h.fn(c);
        for (int i = 0; i < 8; i++) {
            if (c.d[i] != was.d[i]) m68k_set_reg(static_cast<m68k_register_t>(M68K_REG_D0 + i), c.d[i]);
            if (c.a[i] != was.a[i]) m68k_set_reg(static_cast<m68k_register_t>(M68K_REG_A0 + i), c.a[i]);
        }
        if ((c.flagC != 0) != (was.flagC != 0)) m68k_set_reg(M68K_REG_SR, (sr & ~1u) | (c.flagC ? 1u : 0u));
        if (gone) {
            m68k_set_reg(M68K_REG_PC, c.pc);
            moved = true;
            break;
        }
    }
    return moved;
}

extern "C" int slug_debug_opened(void) { return board.featureWords[slugdebug::kOpened] != 0; }

namespace slugnc {
namespace {
slugdebug::Opener makers;

char slug_debug_game() { /* Which rows there are says which game it is */
    static const char game = [] {
        char g = 0;
        for (const recomp::FeatureInfo &feature : ThisGame().features)
            if (feature.name == "debug_menu") g = bus_peek16(0x108) == 0x0250 ? 'X' : '2';
        return g;
    }();
    return game;
}

struct Words {
    const char *name, *title, *description;
};

const Words kWords[] = {
#include "lists/nc_words.inc"
};

/* words of 1's own rows, which 3, 4 and 5 have not */
bool Mine(const std::string &name) {
    /* free play: the launcher's; the kinds of hit box only 1 has: 3, 4 and 5 have the other five. Scenery that can be
     * shot is drawn as Enemies, which "anything else you can shoot" is in the other games */
    return name != "free_play" && name != "hit_box_ground" && name != "hit_box_touch" && name != "hit_box_zone";
}

int (*valueOf)(const char *);
bool was, kept; /* On in the frame before; a save that had them on was loaded */

int Get(const char *name) { return valueOf ? valueOf(name) : 0; }

bool begins;
constexpr int kAsked = 61; /* Board::featureWords, kept in saves: missionAsked, while the soldier is picked */
/* The mission the launcher asked for, at the point asked for whatever the menu's rows say: which one while it is on the
 * way there, then (the board's number + 1) for as long as it is played */
int missionAsked, missionPlayed, pointAsked;

int Told(const std::string &name) {
    if (missionAsked && name == "start_stage") return missionAsked;
    if ((missionAsked || missionPlayed) && name == "start_point") return pointAsked;
    return Get(name.c_str());
}

/* "stage" is "mission" in these games */
std::string Mission(std::string s) {
    for (const auto &[from, to] : {std::pair<const char *, const char *>{"stage", "mission"}, {"Stage", "Mission"}})
        for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += 7) s.replace(at, 5, to);
    return s;
}

std::vector<int> Values() {
    std::vector<int> v;
    for (const recomp::FeatureInfo &feature : ThisGame().features)
        v.push_back(feature.name == "free_play" ? !slug_board_freeplay() : Told(feature.name));
    return v;
}

bool On() {
    for (const recomp::FeatureInfo &feature : ThisGame().features)
        if (Mine(feature.name) && feature.name.rfind("hit_box_", 0) != 0 && Get(feature.name.c_str()) > 0)
            return true; /* A colour alone is nothing on */
    return false;
}

/* Whether one that is on needs the hooks */
bool Hooked() {
    if (slugattack::Rush()) return true;
    if (slugattack::On()) return Get("vulcan_fix") > 0 && slugvulcan::Hooks(); /* The only one a run may have */
    if (board.featureWords[slugdebug::kWritten] & slugdebug::kOurs) return true; /* 2: its makers' menu */
    for (const char *name : {"start_stage", "start_point", "start_weapon", "call_vehicle"})
        if (Get(name) > 0) return true;
    if (Get("vulcan_fix") > 0 && slugvulcan::Hooks()) return true;
    return Get("hit_boxes") > 0 || (Get("invincible") > 0 && landed);
}

void See() {
    board.ram = bus_wram();
    board.backup.data = bus_backup_ram();
    board.backup.length = 0x10000;
    board.l.cartVectors =
        bus_peek16(0x64) != 0x00C0; /* The vertical blank's: the system program's, or the game's own */
    board.dips = slug_board_freeplay() ? 0 : 0x40;
    board.cpuSpeed = ng_cpu_factor;
}

/* The boxes. The game works out one step of play, then waits for the vertical blank that puts it on the screen, and
 * goes on; when it is slow a step takes several frames. So they are read where the wait ends (Step: the step before is
 * complete there, and its picture is the one now drawn), and stay until the next step (1 has
 * its picture on the screen a frame later: `held`, the boxes as they were at the end of the frame before) */
std::vector<HitBox> stepBoxes, frameBoxes, held;
bool behind;

bool Step(M68K &) {
    if (Get("hit_boxes") <= 0 || !ThisGame().hitBoxes) return false;
    boxSide = (ng_screen_w - 320) / 2;
    boxStep++;
    stepBoxes.clear();
    ThisGame().hitBoxes(board, stepBoxes);
    NextBoxes(board);
    return false;
}

void NoBoxes() {
    stepBoxes.clear();
    frameBoxes.clear();
    held.clear();
}

void AddStep() {
    static bool done;
    if (done) return;
    done = true;
    const auto is = [](uint32_t at, uint16_t one, uint16_t two) {
        return bus_peek16(at) == one && bus_peek16(at + 2) == two;
    };
    const uint32_t at = is(0x200C, 0x4239, 0x0010) && is(0x2004, 0x4A39, 0x0010) ? 0x200C
        : is(0x1658, 0x1B6D, 0x808A)                                             ? 0x1658
        : is(0x3A42, 0x1B6D, 0x7009)                                             ? 0x3A42
                                                                                 : 0;
    behind = at == 0x200C;
    if (at)
        AddHook(at, "a step begins", Step);
    else
        fprintf(stderr, "[boxes] the game's own step was not found: no hit boxes\n");
}
} // namespace

void Boxes(std::vector<Box> &out, int scale) {
    out.clear();
    if (Get("hit_boxes") <= 0 || !ThisGame().hitBoxes || !board.ram || slugattack::On()) return;
    See();
    for (const HitBox &b : behind && !held.empty() ? held : stepBoxes) {
        const HitBox::Kind kind = b.kind == HitBox::Ground ? HitBox::Body : b.kind;
        const char *name = hitboxes::Kind(kind).name;
        uint32_t fill, edge;
        if (!Mine(name) || !hitboxes::Style(kind, Get(name), fill, edge)) continue;
        hitboxes::StyleOf(b, fill, edge);
        const int cut = ng_screen_w == 320 ? 8 : 0; /* The game's own black strips */
        const int x = std::max(static_cast<int>(b.x0) + boxSide, cut),
                  x1 = std::min(static_cast<int>(b.x1) + boxSide, ng_screen_w - cut);
        if (x1 <= x) continue;
        out.push_back(
            {x * scale, static_cast<int>(b.y0) * scale, x1 * scale, static_cast<int>(b.y1) * scale, fill, edge});
    }
}

void Chosen(int (*value)(const char *)) { valueOf = value; }

void Features(std::vector<recomp::FeatureInfo> &list) {
    for (recomp::FeatureInfo feature : ThisGame().features) {
        if (!Mine(feature.name)) continue;
        for (const Words &w : kWords)
            if (feature.name == w.name) {
                // The same name in all six
                feature.title = feature.name == "infinite_health" ? "Infinite vehicle armor" : w.title;
                feature.description = w.description;
            }
        feature.title = Mission(feature.title);
        feature.description = Mission(feature.description);
        for (std::string &c : feature.choices) c = Mission(c);
        if (feature.name == "start_stage") {
            feature.title = SLUG_MISSION, feature.description = SLUG_MISSION_WORDS;
            if (!feature.choices.empty()) feature.choices[0] = SLUG_MISSION_OFF;
        }
        if (feature.name == "start_point") feature.title = SLUG_PART, feature.description = SLUG_PART_WORDS;
        list.push_back(feature);
    }
}

bool Active() { return slugattack::On() || On() || Get("vulcan_fix") > 0 || was || kept; }

void PowerOn() {
    See();
    board.frame = 0;
    NoBoxes();
    std::memset(board.featureWords, 0, sizeof board.featureWords);
    if (ThisGame().start) ThisGame().start(board); /* puts the hooks in their places, the first time */
    slugvulcan::AddHooks();
    AddStep();
}

bool Begins() { return begins; }

void BeginNow(int mission, int point) {
    missionAsked = missionPlayed = 0;
    pointAsked = point;
    for (const recomp::FeatureInfo &feature : ThisGame().features)
        if (feature.name == "start_stage" && mission > 0 && mission < static_cast<int>(feature.choices.size()))
            missionAsked = mission;
    if (ThisGame().beginNow) ThisGame().beginNow();
    begins = true;
}

void BeginAttack(int kind) {
    missionAsked = missionPlayed = 0;
    if (ThisGame().command) ThisGame().command(kind);
    begins = true;
}

bool Command(size_t i, const char *&page, const char *&title, const char *&description) {
    if (i >= ThisGame().commands.size()) return false;
    page = ThisGame().commands[i].category.c_str();
    title = ThisGame().commands[i].title.c_str();
    description = ThisGame().commands[i].description.c_str();
    return true;
}

bool Picking() { return runngun::Picking(board); }

void MakersKeys(ng_input_t *in) {
    if (!board.ram) return;
    const auto answer = makers.Step(board, slug_debug_game());
    if (answer == slugdebug::Opener::kAsIs) return;
    if (answer == slugdebug::Opener::kNotNow) slugattack::Say(slugdebug::kOpenNot);
    in->p1 = answer == slugdebug::Opener::kPress ? NG_D : 0;
    in->start1 = 0;
    in->select1 = answer == slugdebug::Opener::kPress;
}

bool MakersMenu() { return slug_debug_game() != 0; }

void OpenMakers() { makers.Ask(); }

int Unseen(ng_input_t *in) {
    if (!begins && !Active()) return 0;
    See();
    const int bits = ThisGame().unseen ? ThisGame().unseen(board, Values()) : -1;
    if (bits < 0 && Picking()) { /* The player's, and still on the way to the mission */
        board.featureWords[kAsked] = static_cast<uint32_t>(missionAsked);
        return 0;
    }
    if (bits < 0 && missionAsked && pointAsked && runngun::GameOn(board) && runngun::PointAhead(board)) {
        std::memset(in, 0, sizeof *in); /* between two parts of the mission: still on the way to a later one */
        return 1;
    }
    if (bits < 0) {
        begins = false;
        if (missionAsked) missionPlayed = static_cast<int>(runngun::MissionPlus(board));
        missionAsked = 0;
        return 0;
    }
    std::memset(in, 0, sizeof *in);
    if (bits & kInButton1) in->p1 = NG_A;
    in->start1 = (bits & kUnseenStart) != 0;
    in->start2 = (bits & kUnseenStart2) != 0;
    in->coin1 = (bits & kUnseenCoin) != 0;
    return 1;
}

void Before() {
    if (!begins && !Active()) {
        slug_hooking = 0;
        return;
    }
    See();
    /* (0 between two parts of a mission too: the way to a later part goes on) */
    const uint32_t mission = runngun::MissionPlus(board);
    if (mission ? mission != static_cast<uint32_t>(missionPlayed) : !runngun::GameOn(board)) missionPlayed = 0;
    slug_hooking = begins || Hooked();
    was = On() || Get("vulcan_fix") > 0;
    kept = false;
    slugvulcan::Before(board);
    ThisGame().beforeFrame(
        board, Values()); /* Once more after the last is turned off: it puts the game's own switch back */
}

void Ran(bool counted) {
    board.frame++;
    if (!counted || !(begins || was || slugattack::On())) return;
    See();
    ThisGame().afterFrame(board, Values());
    if (behind && Get("hit_boxes") > 0) {
        held.swap(frameBoxes);
        frameBoxes = stepBoxes;
    }
}

void Keep(uint8_t *to) {
    const uint32_t frame = static_cast<uint32_t>(board.frame);
    std::memcpy(to, &frame, 4);
    std::memcpy(to + 4, board.featureWords, sizeof board.featureWords);
}

void Put(const uint8_t *from) {
    uint32_t frame;
    std::memcpy(&frame, from, 4);
    board.frame = frame;
    std::memcpy(board.featureWords, from + 4, sizeof board.featureWords);
    kept = true;
    NoBoxes();
    if (Picking()) { /* back at the soldier select */
        begins = true;
        missionAsked = static_cast<int>(board.featureWords[kAsked]);
        missionPlayed = 0;
    }
}

void Loaded() {
    See();
    slugattack::Drop();
    runngun::NoAttack(board);
    begins = Picking();
    missionAsked = begins ? static_cast<int>(board.featureWords[kAsked]) : 0;
    missionPlayed = pointAsked = 0;
    kept = true;
    if (board.frame < 100000) board.frame += 100000; /* whatever ran before it: a game under way */
    runngun::Loaded(board);
}
} // namespace slugnc

bool slug_vulcan_on() { return slugnc::Get("vulcan_fix") > 0 && runngun::GameOn(board); } /* Not in the attract show */
