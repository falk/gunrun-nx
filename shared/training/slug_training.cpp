/* The glue between the players of 1, 2 and X and 3/4/5's own training code: port/hud.h (what is written over the
 * picture), runtime/moments.h (rewind's memory), shared/training_tools.h (the loop logic, lifted from port/main.cpp),
 * recomp-common's menu, settings and state_slots.h. The feature names, choices and descriptions are the ones
 * mslug3.exe lists (training/lists/features.inc). */
#include "slug_training.h"
#include "moments.h"
#include "hud.h"
#include "menu_layout.h"
#include "slug_train_menu.h"
#include "settings.h"
#include "slug_nc.h"
#include "../slug_debug.h"
#include "slug_attack.h"
#include "shared/training_tools.h"
#include "../slug_buttons.h"
#include "../slug_capture.h"
#include "../slug_capture12.h"
#include "../slug_capture_menu.h"
#include "../slug_names.h"
#include "../slug_training_list.h"
#include "../slug_fast_sound.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

/* ---- a FILE that is memory: the board's own state functions, as they are (linked with --wrap) ---- */
extern "C" size_t __real_fwrite(const void *, size_t, size_t, FILE *);
extern "C" size_t __real_fread(void *, size_t, size_t, FILE *);
extern "C" int __real_fseek(FILE *, long, int);

namespace {
char memTag;
FILE *const kMem = reinterpret_cast<FILE *>(&memTag);
std::vector<uint8_t> *memBytes;
size_t memAt;
} // namespace

extern "C" size_t __wrap_fwrite(const void *p, size_t size, size_t n, FILE *file) {
    if (file != kMem) return __real_fwrite(p, size, n, file);
    const size_t all = size * n;
    if (memAt + all > memBytes->size()) memBytes->resize(memAt + all);
    if (all) memcpy(memBytes->data() + memAt, p, all);
    memAt += all;
    return n;
}

extern "C" size_t __wrap_fread(void *p, size_t size, size_t n, FILE *file) {
    if (file != kMem) return __real_fread(p, size, n, file);
    const size_t left = memBytes->size() - memAt;
    if (!size || size * n > left) n = size ? left / size : 0;
    if (n) memcpy(p, memBytes->data() + memAt, size * n);
    memAt += size * n;
    return n;
}

extern "C" int __wrap_fseek(FILE *file, long off, int from) {
    if (file != kMem) return __real_fseek(file, off, from);
    const long to = (from == SEEK_CUR          ? static_cast<long>(memAt)
                            : from == SEEK_END ? static_cast<long>(memBytes->size())
                                               : 0) +
        off;
    if (to < 0 || static_cast<size_t>(to) > memBytes->size()) return -1;
    memAt = static_cast<size_t>(to);
    return 0;
}

extern "C" int ng_screen_w;
#ifdef _WIN32
extern "C" __declspec(dllimport) void *__stdcall GetCurrentThread(void);
extern "C" __declspec(dllimport) int __stdcall QueryThreadCycleTime(void *, unsigned long long *);
#else // nanoseconds of this thread's work instead of cycles: only for the checks' log
#include <time.h>

static void *GetCurrentThread() { return nullptr; }

static void QueryThreadCycleTime(void *, unsigned long long *n) {
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    *n = t.tv_sec * 1000000000ull + t.tv_nsec;
}
#endif
constexpr int NG_SCREEN_H = 224;
uint64_t slug_run_frame; /* slug_capture12.cpp: the frames run, a part of every state in memory */

namespace {

/* ---- the options ---- */
struct Option {
    recomp::FeatureInfo info;
    int value = 0;
};

std::vector<recomp::FeatureInfo> Mine() {
    std::vector<recomp::FeatureInfo> list = {
#include "lists/features.inc"
    };
    list.push_back({"vulcan_fix", "Game", "Vulcan Fix",
        "Hold fire in a Slug to lock the Vulcan's angle and keep firing while you move. Let go to turn it again. Off "
        "is how the arcade played.",
        0, {}});
    slugnc::Features(list);
    /* The order 3, 4 and 5's menu has them in: MenuRank */
    static const char *const order[] = {"resume_countdown", "vulcan_fix", "overlay_opacity", "input_display",
        "practice_point", "rewind", "rewind_countdown", "fast_forward",
        "fast_forward_speed", "fast_forward_sound"};
    const auto rank = [](const recomp::FeatureInfo &feature) {
        return std::find_if(std::begin(order), std::end(order), [&](const char *n) { return feature.name == n; }) -
            std::begin(order);
    };
    std::stable_sort(list.begin(), list.end(), [&](const auto &a, const auto &b) { return rank(a) < rank(b); });
    return list;
}

const std::vector<recomp::FeatureInfo> &Features() {
    static const std::vector<recomp::FeatureInfo> list = Mine();
    return list;
}

std::vector<int> values;

std::string settingsPath() {
    if (const char *e = getenv("SLUG_FEATURES")) return e;
    if (const char *e =
            getenv("SLUG_SETTINGS")) { /* The go-between's player.ini: the game's settings.ini is beside it */
        const std::string s = e;
        const size_t cut = s.find_last_of("/\\");
        if (cut != std::string::npos) return s.substr(0, cut + 1) + "settings.ini";
    }
    return "features.ini";
}

void load() {
    if (!values.empty()) return;
    recomp::Ini ini(settingsPath());
    ini.load();
    values = recomp::FeatureValues(ini, Features());
}

int at(const char *name) {
    for (size_t i = 0; i < Features().size(); i++)
        if (Features()[i].name == name) return static_cast<int>(i);
    return -1;
}

int get(const char *name) {
    load();
    const int i = at(name);
    return i < 0 ? 0 : values[i];
}

void set(const char *name, int v) {
    load();
    const int i = at(name);
    if (i < 0 || values[i] == v) return;
    values[i] = v;
    recomp::Ini ini(settingsPath());
    ini.load();
    ini.set("features", name, std::to_string(v));
    ini.save();
}

/* ---- the board ---- */
slug_board board;

/* SLUG_TIME: each rewind cost, in time and in the thread's own cycles: a long time with the usual cycles was spent
 * waiting for the processor */
struct Cost {
    const char *what;
    double sum = 0, worst = 0, cycles = 0, worstCycles = 0, atWorst = 0;
    int n = 0, slow = 0;
    std::chrono::steady_clock::time_point t0;
    unsigned long long c0 = 0;

    void Begin() {
        QueryThreadCycleTime(GetCurrentThread(), &c0);
        t0 = std::chrono::steady_clock::now();
    }

    void End() {
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        unsigned long long c1 = 0;
        QueryThreadCycleTime(GetCurrentThread(), &c1);
        const double c = static_cast<double>(c1 - c0);
        sum += us;
        cycles += c;
        if (us > worst) worst = us, atWorst = c;
        worstCycles = std::max(worstCycles, c);
        if (us > 2000) slow++;
        if (++n % 50 == 0)
            fprintf(stderr,
                "%s: %d times, mean %.0f us %.0f kcycles, worst %.0f us (that one %.0f kcycles), most cycles %.0f k, "
                "over 2 ms %d\n",
                what, n, sum / n, cycles / n / 1000, worst, atWorst / 1000, worstCycles / 1000, slow);
    }
};

Cost keepCost{"rewind keep"}, stepCost{"rewind step"};

bool timing() {
    static const bool on = getenv("SLUG_TIME") != nullptr;
    return on;
}

slug_window window;
neogecomp::Moments moments;
std::vector<uint8_t> nowState, pointState;
bool pointSet;
port::TrainingTools<ng_input_t> tools;
std::string note;
int noteFrames;
bool fastNow, quietNow, backNow, loudNow;
slugsound::FastSound fastSound;
int countdownLeft;
uint32_t inputsNow;
bool resumeAsked;
uint64_t resumeAt;

void keep(std::vector<uint8_t> &to) {
    to.clear();
    memBytes = &to;
    memAt = 0;
    if (board.state_write(kMem)) return to.clear();
    fwrite(&slug_run_frame, 1, sizeof slug_run_frame, kMem);
    uint8_t own[slugnc::kKept];
    slugnc::Keep(own);
    fwrite(own, 1, sizeof own, kMem);
}

bool put(std::vector<uint8_t> &from) {
    if (from.empty()) return false;
    memBytes = &from;
    memAt = 0;
    if (board.state_read(kMem)) return false;
    uint8_t own[slugnc::kKept];
    if (from.size() < sizeof own + sizeof slug_run_frame) return false;
    memcpy(&slug_run_frame, from.data() + from.size() - sizeof own - sizeof slug_run_frame, sizeof slug_run_frame);
    memcpy(own, from.data() + from.size() - sizeof own, sizeof own);
    slugnc::Put(own);
    return true;
}

void redraw(std::vector<uint8_t> &from) { /* The picture of the frame after the state gone back to */
    if (!put(from)) return;
    board.render();
    put(from);
}

struct Host {
    void PointSet() {
        keep(pointState);
        pointSet = true;
    }

    void PointBack() {
        redraw(pointState);
        moments.Clear();
    }

    bool PointIsSet() const { return pointSet; }

    void PointClear() { pointSet = false; }

    bool TimelineStepBack() {
        if (timing()) stepCost.Begin();
        const std::vector<uint8_t> *then = moments.StepBack();
        if (then) {
            nowState = *then;
            redraw(nowState);
            if (timing()) stepCost.End();
        }
        return then != nullptr;
    }

    bool TimelineBegun() const { return moments.Begun(); }

    void TimelineClear() { moments.Clear(); }

    void Say(const std::string &words) {
        note = words;
        noteFrames = 90;
    }

    void Note(const std::string &words, int frames) {
        note = words;
        noteFrames = frames;
    }

    void ClearAudio() {
        if (window.clear_audio) window.clear_audio();
    }
} host;

constexpr uint32_t kToolStop = 1 << 15, kToolStep = 1 << 16; /* P and O */

/* For tests: SLUG_TEST_TOOLS names a file of `from[-to] rewind|fast|set|back|replay` lines */
uint32_t scripted(long frame) {
    struct Held {
        long from, to;
        uint32_t bit;
    };

    static std::vector<Held> held;
    static bool read;
    if (!read) {
        read = true;
        const char *path = getenv("SLUG_TEST_TOOLS");
        if (FILE *file = path ? fopen(path, "r") : nullptr) {
            char line[128], range[64], word[32];
            while (fgets(line, sizeof line, file)) {
                if (sscanf(line, "%63s %31s", range, word) != 2) continue;
                Held h{};
                if (sscanf(range, "%ld-%ld", &h.from, &h.to) != 2) h.to = h.from = atol(range);
                const std::string w = word;
                h.bit = w == "rewind" ? port::kToolRewind
                    : w == "fast"     ? port::kToolFast
                    : w == "set"      ? port::kToolPointSet
                    : w == "back"     ? port::kToolPointBack
                    : w == "replay"   ? port::kToolReplay
                    : w == "stop"     ? (1u << 15)
                    : w == "step"     ? (1u << 16)
                    : w == "begin"    ? (1u << 17)
                    : w == "alloff"   ? (1u << 18)
                    : w == "attack"   ? (1u << 19)
                    : w == "speedrun" ? (1u << 21)
                    : w == "bossrush" ? (1u << 22)
                                      : 0;
                held.push_back(h);
            }
            fclose(file);
        }
    }
    uint32_t bits = 0;
    for (const Held &h : held)
        if (frame >= h.from && frame <= h.to) bits |= h.bit;
    return bits;
}

uint64_t nowNs(long frame) {
    static const bool test = getenv("SLUG_TEST_TOOLS") != nullptr; /* A test's clock: the frames */
    if (test) return static_cast<uint64_t>(frame) * 16896000ull + 1;
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

port::Hud hud;
bool stopped, resetWanted;
int stepHeld, exitCode;
long frameShown;
uint32_t toolsWere;

void attack(int kind) { /* A run: a new game from power-on, or by way of the go-between */
    if ((exitCode = slugattack::RestartToBegin(kind))) return;
    slugnc::BeginAttack(kind);
    pointSet = stopped = false;
    resetWanted = true;
}

/* ---- the menu's rows ---- */
size_t menuFirst, menuCount;
int makersCommand = -1, frameCommand = -1, beginCommand = -1, attackCommand = -1;
bool onTheWay, picking;
int wayFrames;
std::chrono::steady_clock::time_point wayBegan;

} // namespace

extern "C" {

void slug_train_init(const slug_board *b) {
    board = *b;
    load();
    slugnc::Chosen(get);
    /* The launcher's Start at mission N; a save chosen there, or the place kept over a restart, goes before it */
    const char *start = getenv("SLUG_START"), *save = getenv("SLUG_LOAD");
    if (start && start[0] >= '1' && start[0] <= '9' && !start[1] && !(save && *save)) {
        const char *from = getenv("SLUG_FROM"); /* The place in it: start_point's number */
        slugnc::BeginNow(start[0] - '0', from ? atoi(from) : 0);
    }
    if (slugattack::Asked()) slugnc::BeginAttack(slugattack::AskedKind());
    slug_train_power();
}

void slug_train_window(const slug_window *w) { window = *w; }

void slug_train_list(void) { fputs(recomp::FeatureListText(slug::TrainingRows(Features())).c_str(), stdout); }

int slug_train_option_count(void) {
    load();
    return static_cast<int>(Features().size());
}

const char *slug_train_option_name(int i) { return Features()[i].name.c_str(); }

const char *slug_train_option_title(int i) { return Features()[i].title.c_str(); }

const char *slug_train_option_page(int i) { return Features()[i].category.c_str(); }

const char *slug_train_option_description(int i) { return Features()[i].description.c_str(); }

int slug_train_option_choices(int i) { return static_cast<int>(Features()[i].choices.size()); }

const char *slug_train_option_choice(int i, int c) { return Features()[i].choices[c].c_str(); }

int slug_train_option_get(const char *name) { return get(name); }

void slug_train_option_set(const char *name, int v) { set(name, v); }

int slug_training_uses(uint32_t tool) {
    return tool == port::kToolRewind                                              ? get("rewind")
        : tool == port::kToolFast                                                 ? get("fast_forward")
        : tool & (port::kToolPointBack | port::kToolPointSet | port::kToolReplay) ? get("practice_point")
                                                                                  : 0;
}

int slug_train_power(void) {
    resetWanted = false;
    slug_train_lost();
    slugnc::PowerOn();
    return slugnc::Begins();
}

int slug_train_exit(int reset) {
    if (reset && !exitCode) exitCode = slugattack::RestartToTitle();
    return exitCode;
}

int slug_train_begins(void) { return slugnc::Begins(); }

void slug_train_booted(void) { slugnc::Ran(false); }

int slug_train_wants_reset(void) { return resetWanted; }

/* At the end of the file, where a player that knows nothing of it does not look */
static const char kTail[9] = "SLUGTOOL";

void slug_train_save(FILE *file) {
    if (!slugnc::Active()) return;
    uint8_t own[slugnc::kKept];
    slugnc::Keep(own);
    fwrite(own, 1, sizeof own, file);
    fwrite(kTail, 1, 8, file);
}

void slug_train_load(FILE *file) {
    uint8_t own[slugnc::kKept + 8] = {};
    if (fseek(file, -static_cast<long>(sizeof own), SEEK_END) == 0 && fread(own, 1, sizeof own, file) == sizeof own &&
        !memcmp(own + slugnc::kKept, kTail, 8)) {
        slugnc::Put(own);
    } else {
        memset(own, 0, sizeof own);
        slugnc::Put(own);
    }
    slugnc::Loaded();
}

void slug_train_lost(void) {
    fastSound.Lost();
    picking = false;
    cap12_lost();
    stopped = false;
    moments.Clear();
    tools.replaying = false;
    tools.attempt.clear();
    tools.rewindResumeAt = 0;
}

static const int *pictureLate;

/* For tests: SLUG_60_BOXES names a file for the boxes drawn; without a window nothing is drawn over the picture: as if
 * it were */
static void boxesLog() {
    static const bool test = getenv("SLUG_60_BOXES") != nullptr;
    if (int w, h; test) slug_overlay(&w, &h);
}

int slug_train_frame(long frame, ng_input_t *in) {
    if (!pictureLate) boxesLog();
    fastNow = quietNow = backNow = false;
    countdownLeft = 0;
    inputsNow = in->p1;
    const bool attacking = slugattack::On();
    const bool pointOn = !attacking && get("practice_point"), rewindOn = !attacking && get("rewind"),
               fastOn = !attacking && get("fast_forward");
    const uint64_t now = nowNs(frame);
    frameShown = frame;
    const uint32_t all = scripted(frame) | (window.tools ? window.tools(in) : 0);
    const uint32_t pressed = all & ~toolsWere;
    toolsWere = all;
    if (pressed & (1u << 17)) {
        slugnc::BeginNow();
        resetWanted = true;
    }
    if (pressed & (1u << 18)) /* tests: every tool turned off, as in the menu */
        for (const recomp::FeatureInfo &f : Features()) set(f.name.c_str(), 0);
    if (const uint32_t run = pressed & (1u << 19 | 1u << 21 | 1u << 22))
        attack(run & 1u << 22 ? slugattack::kBossRush : run & 1u << 21 ? slugattack::kSpeedrun : slugattack::kScoreRun);
    if (const std::string words = slugattack::Said(); !words.empty()) host.Note(words, 180);
    if (slugattack::Over()) {
        using namespace slugattack;
        const uint32_t p = in->p1;
        switch (Buttons((p & 1 ? kUp : 0) | (p & 2 ? kDown : 0) | (p & 4 ? kLeft : 0) | (p & 8 ? kRight : 0) |
            (p & 0x30 || in->start1 || all & (1u << 20) ? kYes : 0))) {
        case kAgain:
            attack(Which());
            break;
        case kTitle:
            if (!(exitCode = RestartToTitle())) resetWanted = true;
            break;
        default:
            break;
        }
    } else if (attacking &&
        pressed &
            (kToolStop | port::kToolRewind | port::kToolFast | port::kToolPointBack | port::kToolPointSet |
                port::kToolReplay)) {
        host.Note(slugattack::NotHere(), 90);
    }
    const slugattack::Hold hold =
        slugattack::Held(); /* One player and one credit; and while the box is open the game gets nothing */
    slugattack::Second(in->start2 != 0);
    if (hold.others) in->p2 = in->start2 = in->select2 = in->test = 0;
    if (hold.coins) in->coin1 = in->coin2 = 0;
    if (attacking) slugattack::Used(false, get("vulcan_fix") != 0); /* Rapid fire: slug_qol12.cpp */
    if (hold.start) in->start1 = 0;
    if (hold.all) in->p1 = in->select1 = 0;
    slugnc::MakersKeys(in);
    inputsNow = in->p1;
    /* A game being run unseen to where the player begins: a picture now and then, no sound, as fast as the machine goes
     */
    ng_input_t given;
    int ran = 0;
    for (; ran < 20 && !resetWanted && slugnc::Unseen(&given); ran++) {
        slugnc::Before();
        board.run(&given);
        slugnc::Ran();
        slug_run_frame++;
    }
    if (ran) {
        if (!onTheWay) {
            host.ClearAudio();
            wayFrames = 0;
            wayBegan = std::chrono::steady_clock::now();
        }
        wayFrames += ran;
        onTheWay = quietNow = true;
        resumeAsked = false;
        note = "LOADING...";
        noteFrames = 2;
        return 1;
    }
    if (slugnc::Picking()) { /* The soldier select: the player's; the mission begins after it */
        if (onTheWay) {
            fprintf(stderr, "[training] at the soldier select after %d frames, %.1f s\n", wayFrames,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - wayBegan).count());
            wayFrames = noteFrames = 0;
            moments.Clear();
        }
        onTheWay = false;
        picking = true;
    } else if (onTheWay || picking) { /* there: this is where practice begins */
        onTheWay = picking = false;
        fprintf(stderr, "[training] there after %d frames, %.1f s\n", wayFrames,
            std::chrono::duration<double>(std::chrono::steady_clock::now() - wayBegan).count());
        moments.Clear();
        if (pointOn) {
            host.PointSet();
            tools.attempt.clear();
            host.Say("PRACTICE POINT SET HERE");
        }
    }
    if (pressed & kToolStop && !attacking) stopped = !stopped;
    if (stopped) { /* As port/main.cpp: a press is a frame on; held, frame after frame after a moment */
        quietNow = true;
        stepHeld = all & (kToolStep | port::kToolFast) ? stepHeld + 1 : 0;
        return stepHeld != 1 && !(stepHeld > 24 && stepHeld % 4 == 0);
    }
    if (resumeAsked) {
        resumeAsked = false;
        constexpr int seconds[] = {0, 1, 2, 3, 4, 5};
        resumeAt = now + static_cast<uint64_t>(seconds[get("resume_countdown") % 6]) * 1000000000ull;
    }
    if (resumeAt) {
        if (now < resumeAt) {
            countdownLeft = static_cast<int>((resumeAt - now + 999999999ull) / 1000000000ull);
            quietNow = true;
            return 1;
        }
        resumeAt = 0;
    }
    if (!pointOn && !rewindOn && !fastOn && !pointSet && !moments.Begun() && !tools.rewindResumeAt) {
        slugnc::Before();
        return 0;
    }
    const uint32_t held = all;
    if (const uint64_t left = tools.Countdown(now, held, false)) {
        countdownLeft = static_cast<int>(left);
        quietNow = true;
        return 1;
    }
    tools.heard = get("fast_forward_sound") != 0;
    const auto f = tools.Step(host, now, held, pointOn, rewindOn, fastOn, get("rewind_countdown"));
    fastNow = f.fast;
    backNow = f.rewinding;
    if (f.hold || f.rewinding) {
        quietNow = true;
        return 1;
    }
    quietNow = f.fast;
    if (const ng_input_t *forced = tools.Forced(noteFrames, note)) *in = *forced;
    inputsNow = in->p1;
    slugnc::Before();
    return 0;
}

void slug_train_after(const ng_input_t *in) {
    slugnc::Ran();
    slug_run_frame++; /* Before a moment is kept: it is of the board as it is now */
    if (pointSet) tools.Ran(host, *in);
    if (!get("rewind") || slugattack::On()) return;
    moments.Note();
    if (!moments.Begun() || moments.Frames() >= port::kToolMomentFrames) {
        if (timing()) keepCost.Begin();
        keep(nowState);
        moments.Keep(nowState);
        if (timing()) keepCost.End();
    }
}

/* The last frame was run again with these controls (slug_lag12.cpp, Early frame): the attempt has them */
void slug_train_amend(const ng_input_t *in) {
    if (pointSet && !tools.replaying && !tools.attempt.empty()) tools.attempt.back() = *in;
    inputsNow = in->p1;
}

int slug_train_fast(void) {
    return fastNow ? port::kFastForwardTimes[get("fast_forward_speed") % std::size(port::kFastForwardTimes)] : 0;
}

int slug_train_quiet(void) { return quietNow; }

size_t slug_train_sound(int16_t *io, size_t count, size_t room, int ran, long waiting) {
    constexpr uint32_t rate = 55555; /* NG_AUDIO_RATE */
    loudNow = false;
    const bool on = get("fast_forward_sound") && !slugattack::On();
    if (!on && !fastSound.Used()) return count;
    using slugsound::Now;
    const Now now = backNow ? Now::Back : fastNow ? Now::Fast : quietNow || !ran ? Now::Still : Now::Plays;
    loudNow = on && (backNow || fastNow || fastSound.Busy());
    count = fastSound.Step(on, now, ran, slug_run_frame, get("rewind"), io, count, room, rate, waiting,
        rate * 60 / 1000, slug_train_fast());
    loudNow = loudNow && count;
    return count;
}

int slug_train_loud(void) { return loudNow; }

int slug_train_replaying(void) { return tools.replaying; }

int slug_train_stopped(void) { return stopped; }

static std::vector<slugnc::Box> boxesBefore;

void slug_boxes_keep(const int *late) {
    if (pictureLate) boxesLog();
    pictureLate = late;
    slugnc::Boxes(boxesBefore, port::Hud::kScale);
}

const uint32_t *slug_overlay(int *w, int *h) {
    hud.Begin(ng_screen_w * port::Hud::kScale, NG_SCREEN_H * port::Hud::kScale);
    hud.Opacity(port::OverlayOpacityOf(get("overlay_opacity")));
    static std::vector<slugnc::Box> boxes;
    const bool late = pictureLate && *pictureLate;
    slugnc::Boxes(boxes, port::Hud::kScale);
    if (late) {
        static std::vector<slugnc::Box> next;
        next.swap(boxes);
        boxes = boxesBefore;
        if (*pictureLate == 2) /* over a halfway picture: halfway too, where a box is the same one in both */
            for (slugnc::Box &a : boxes) {
                const slugnc::Box *same = nullptr;
                int off = 64 * port::Hud::kScale;
                for (const slugnc::Box &box : next) {
                    const int d = std::abs(a.x0 - box.x0) + std::abs(a.y0 - box.y0);
                    if (box.edge == a.edge && d < off &&
                        std::abs(box.x1 - box.x0 - a.x1 + a.x0) < 2 * port::Hud::kScale &&
                        std::abs(box.y1 - box.y0 - a.y1 + a.y0) < 2 * port::Hud::kScale)
                        same = &box, off = d;
                }
                if (same)
                    a.x0 = (a.x0 + same->x0) / 2, a.y0 = (a.y0 + same->y0) / 2, a.x1 = (a.x1 + same->x1) / 2,
                    a.y1 = (a.y1 + same->y1) / 2;
            }
    }
    static FILE *f = getenv("SLUG_60_BOXES") ? fopen(getenv("SLUG_60_BOXES"), "w") : nullptr;
    if (f) {
        uint64_t sum = 1;
        for (const slugnc::Box &box : boxes)
            for (const int v : {box.x0, box.y0, box.x1, box.y1, static_cast<int>(box.edge)})
                sum = (sum ^ static_cast<uint32_t>(v)) * 1099511628211u;
        fprintf(f, "%ld %d %llx", frameShown, late ? *pictureLate : 0, static_cast<unsigned long long>(sum));
        for (const slugnc::Box &box : boxes) fprintf(f, " %d,%d,%d,%d,%x", box.x0, box.y0, box.x1, box.y1, box.edge);
        fputc('\n', f);
        fflush(f);
    }
    for (const slugnc::Box &box : boxes) hud.Mark(box.x0, box.y0, box.x1, box.y1, box.fill, box.edge);
    if (countdownLeft > 0) {
        hud.Text(0.5f, 0.45f, 0, "RESUMING IN " + std::to_string(countdownLeft), 0xFFB469FFu);
    } else {
        if (noteFrames > 0) {
            noteFrames--;
            if (SLUG_CAP_LOW(note.c_str()))
                hud.Text(0.5f, 0.955f, 0, note);
            else
                hud.Note(note.c_str());
        }
        if (get("input_display")) hud.Inputs(inputsNow);
        const std::string run = onTheWay ? std::string() : slugattack::Readout();
        if (!run.empty()) hud.Text(0.015f, 0.955f, -1, run, 0xFFFFFFFFu); /* below: the clock is above */
        slugattack::Draw(hud);
        if (stopped) hud.Note(("FRAME " + std::to_string(slug_run_frame)).c_str());
    }
    if (noteFrames <= 0) {
        if (const char *words = cap_note()) {
            note = words;
            noteFrames = 150;
        }
    }
    CaptureOverlay(hud);
    const bool any = hud.Any();
    hud.Changed();
    *w = hud.width;
    *h = hud.height;
    return any ? hud.pixels.data() : nullptr;
}

void slug_train_say(const char *words) { host.Say(words); }

void slug_train_menu_closed(void) {
    load();
    resumeAsked = get("resume_countdown") != 0;
}

const char *slug_bind(int tool, int pad, int player) {
    static const char *const name[SLUG_BINDS] = {SLUG_BIND_NAMES};
    static std::string value[SLUG_BINDS][2][2];
    static bool read;
    if (!read) {
        read = true;
        recomp::Ini ini(settingsPath());
        ini.load();
        for (int t = 0; t < SLUG_BINDS; t++)
            for (int p = 0; p < 2; p++) {
                value[t][0][p] = ini.get(p ? "keyboard2" : "keyboard1", name[t]);
                value[t][1][p] = ini.get(p ? "gamepad2" : "gamepad1", name[t]);
            }
    }
    return value[tool][pad][player].c_str();
}

} // extern "C"

/* slug_capture12.cpp's: the board in memory, a frame run unseen, and the options that change the game */
void slug_state_keep(std::vector<uint8_t> &to) { keep(to); }

bool slug_state_put(std::vector<uint8_t> &from, bool draw) {
    if (!put(from)) return false;
    if (draw) redraw(from);
    return true;
}

void slug_step_unseen(const ng_input_t *in) {
    slugnc::Before();
    board.run(in);
    slugnc::Ran();
    slug_run_frame++;
}

void slug_tools_clear(void) {
    moments.Clear();
    tools.replaying = false;
    tools.attempt.clear();
    tools.rewindResumeAt = 0;
    host.ClearAudio();
}

static bool ChangesGame(const recomp::FeatureInfo &feature) {
    static const char *const no[] = {"resume_countdown", "overlay_opacity", "input_display", "practice_point", "rewind",
        "rewind_countdown", "fast_forward",
        "fast_forward_speed", "fast_forward_sound"};
    return feature.category != "Hit boxes" &&
        std::none_of(std::begin(no), std::end(no), [&](const char *n) { return feature.name == n; });
}

std::string slug_run_options(void) {
    load();
    std::string all;
    for (size_t i = 0; i < Features().size(); i++)
        if (ChangesGame(Features()[i])) all += Features()[i].name + "=" + std::to_string(values[i]) + "\n";
    return all;
}

void slug_run_options_set(const std::string &text) { /* For as long as it plays: the settings file is not written */
    load();
    for (size_t from = 0; from < text.size();) {
        const size_t end = std::min(text.find('\n', from), text.size()), eq = text.find('=', from);
        if (eq < end) {
            const int i = at(text.substr(from, eq - from).c_str());
            if (i >= 0 && ChangesGame(Features()[i])) values[i] = atoi(text.substr(eq + 1, end - eq - 1).c_str());
        }
        from = end + 1;
    }
}

namespace slug {
void AddTrainingRows(recomp::MenuConfig &mc) {
    load();
    menuFirst = mc.features.size();
    menuCount = Features().size();
    for (const recomp::FeatureInfo &feature : Features())
        mc.features.push_back({feature.category, feature.title, feature.description, feature.choices});
    const auto value = mc.value;
    const auto setValue = mc.setValue;
    const auto defaultValue = mc.defaultValue;
    mc.value = [value](size_t i) {
        if (i >= menuFirst && i < menuFirst + menuCount) return values[i - menuFirst];
        return value ? value(i) : 0;
    };
    mc.setValue = [setValue](size_t i, int v) {
        if (i >= menuFirst && i < menuFirst + menuCount)
            set(Features()[i - menuFirst].name.c_str(), v);
        else if (setValue)
            setValue(i, v);
    };
    mc.defaultValue = [defaultValue](size_t i) {
        if (i >= menuFirst && i < menuFirst + menuCount) return 0;
        return defaultValue ? defaultValue(i) : 0;
    };
    mc.pages.push_back({"Hit boxes", recomp::layout::kTraining,
        "Boxes over the picture that show what can hit what. You can turn each kind on or off and change its color.",
        false});
    attackCommand = static_cast<int>(mc.commands.size());
    for (const char *page, *title, *words; slugnc::Command(mc.commands.size() - static_cast<size_t>(attackCommand), page, title, words);)
        mc.commands.push_back({page, title, words});
    mc.pages.push_back({SLUG_RUSH_TITLE, recomp::layout::kGame, SLUG_RUSH_PAGE_WORDS, false});
    beginCommand = static_cast<int>(mc.commands.size());
    mc.commands.push_back({recomp::layout::kTraining, SLUG_START, SLUG_START_WORDS});
    frameCommand = static_cast<int>(mc.commands.size());
    mc.commands.push_back({recomp::layout::kTraining, "Frame advance",
        "Pauses the game so you can go through it one frame at a time. Press O (your step hotkey), Tab or the right trigger for the next "
        "frame, or hold it to keep going. The frame's number is at the bottom of the picture. P (your pause hotkey), or this row again, "
        "lets the game run on."});
    mc.pages.push_back({slugdebug::kPage, recomp::layout::kTraining, slugdebug::kPageWords, false});
    if (slugnc::MakersMenu()) {
        makersCommand = static_cast<int>(mc.commands.size());
        mc.commands.push_back({slugdebug::kPage, slugdebug::kOpen, slugdebug::kOpenWords});
    }
}

bool TrainingCommand(int id) {
    if (attackCommand >= 0 && id >= attackCommand && id < beginCommand) {
        attack(id - attackCommand);
        return true;
    }
    if (id == beginCommand) {
        slugnc::BeginNow();
        resetWanted = true;
        return true;
    }
    if (makersCommand >= 0 && id == makersCommand) {
        slug_train_makers();
        return true;
    }
    if (id != frameCommand) return false;
    if (slugattack::On()) {
        slugattack::Say(slugattack::NotHere());
        return true;
    }
    stopped = !stopped;
    return true;
}

void ResetTraining() {
    for (const recomp::FeatureInfo &feature : Features()) set(feature.name.c_str(), 0);
}
} // namespace slug

extern "C" void slug_train_makers(void) {
    if (!slugnc::MakersMenu())
        slugattack::Say(slugdebug::kOpenNone);
    else if (slugattack::On())
        slugattack::Say(slugattack::NotHere());
    else if (get("debug_menu") <= 0)
        slugattack::Say(slugdebug::kOpenOff);
    else
        slugnc::OpenMakers();
}
