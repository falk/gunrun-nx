/* 1, 2 and X: slug_capture12.h. A run is the board as it was, the settings and every frame's controls; the rules are
 * those of 3, 4 and 5's engine (neogecomp, port/main.cpp's ReplayRun: GPL-3.0, Tommy McLeroy):
 *  - rewind and the practice point take a run being recorded back with the game: only what led to where it is is kept;
 *  - a save loaded, a reset, a mission begun or a setting that changes the game changed ends the recording, which is
 * saved;
 *  - cheats and Vulcan Fix are kept with it and set while it plays, the player's own again after;
 *  - played, it is compared with the recording every second, and says so if it goes another way. */
#include "slug_capture12.h"
#include "slug_capture.h"
#include "slug_capture_menu.h"
#include "slug_capture_words.h"
#include "slug_run_facts.h"
#include "slug_training.h"
#include "slug_nc.h"
#include "hud.h"
#include "moments.h"
#include "settings.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

extern "C" uint8_t *bus_wram(void);
extern "C" int slug_attack_on(void); // slug_attack.h
extern "C" const char *slug_attack_not_here(void);
extern "C" int ng_screen_w, ng_cpu_factor;
extern "C" const uint32_t *display_crop(const uint32_t *argb, int *w);
/* slug_training.cpp's */
extern uint64_t slug_run_frame; /* The frames run; kept with a state in memory, so taken back with the game */
void slug_state_keep(std::vector<uint8_t> &to);
bool slug_state_put(std::vector<uint8_t> &from, bool draw);
void slug_step_unseen(const ng_input_t *in);
void slug_tools_clear(void);
std::string slug_run_options(void);                 /* The tools' options that change the game, "name=value" lines */
void slug_run_options_set(const std::string &text); /* set, not saved */

namespace {
namespace fs = std::filesystem;
constexpr double kFps = 12000000.0 / 202752;
constexpr size_t kBlock = 60;
using Buttons = std::array<uint8_t, sizeof(ng_input_t)>;

fs::path PathOf(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string game, title;

struct Choices { /* The menu's two settings, in the game's settings.ini as the comforts' are */
    std::vector<recomp::FeatureInfo> list;
    std::vector<int> values;
    fs::path path;

    Choices() {
        std::vector<std::string> slots;
        for (int n = 1; n <= SLUG_CAP_SLOTS; n++) slots.push_back(std::to_string(n));
        list.push_back({"capture_keep", "Video", SLUG_CAP_KEEP, SLUG_CAP_KEEP_WORDS, 0, {"Off", "On"}});
        list.push_back({"capture_run", "Video", SLUG_CAP_SLOT, SLUG_CAP_SLOT_WORDS, 0, slots});
#ifdef _WIN32
        const wchar_t *own = _wgetenv(L"SLUG_FEATURES"), *player = _wgetenv(L"SLUG_SETTINGS");
#else
        const char *own = getenv("SLUG_FEATURES"), *player = getenv("SLUG_SETTINGS");
#endif
        path = own && *own      ? fs::path(own)
            : player && *player ? fs::absolute(player).parent_path() / "settings.ini"
                                : fs::path();
        values.assign(list.size(), 0);
        if (path.empty()) return;
        recomp::Ini ini(path);
        ini.load();
        values = recomp::FeatureValues(ini, list);
    }

    void Set(size_t at, int value) {
        values[at] = value;
        if (path.empty()) return;
        recomp::Ini ini(path);
        ini.load();
        recomp::SetFeature(ini, list, at, value);
        ini.save();
    }
};

Choices &Mine() {
    static Choices choices;
    return choices;
}

/* ---- a run's file */
constexpr char kMagic[9] = "SLUGRUN1";

struct Run {
    std::string facts, options;
    int64_t when = 0;
    std::vector<uint8_t> state;
    std::vector<Buttons> frames;
    std::vector<uint64_t> blocks; /* work RAM's hash after each kBlock frames */
    uint64_t end = 0;             /* ... and after the last */
};

std::string FileOf(int slot) {
    return std::string(cap_folder()) + "/" + title + " run " + std::to_string(slot) + ".slugrun";
}

FILE *Open(const std::string &path, const char *how) {
#ifdef _WIN32
    return _wfopen(PathOf(path).c_str(), std::wstring(how, how + strlen(how)).c_str());
#else
    return fopen(path.c_str(), how);
#endif
}

template <class T> void PutAll(FILE *file, bool &ok, const std::vector<T> &v) {
    const uint64_t n = v.size();
    ok = ok && fwrite(&n, 8, 1, file) == 1 && (!n || fwrite(v.data(), sizeof(T), v.size(), file) == v.size());
}

template <class T> void GetAll(FILE *file, bool &ok, std::vector<T> &v) {
    uint64_t n = 0;
    ok = ok && fread(&n, 8, 1, file) == 1 && n < (1ull << 30) / sizeof(T);
    if (!ok) return;
    v.resize(static_cast<size_t>(n));
    ok = !n || fread(v.data(), sizeof(T), v.size(), file) == v.size();
}

bool Write(const Run &run, const std::string &path) {
    const std::string part = path + ".part";
    FILE *file = Open(part, "wb");
    if (!file) return false;
    const uint64_t frames = run.frames.size();
    const std::vector<char> facts(run.facts.begin(), run.facts.end()), options(run.options.begin(), run.options.end());
    bool ok = fwrite(kMagic, 1, 8, file) == 8 && fwrite(&run.when, 8, 1, file) == 1 && fwrite(&frames, 8, 1, file) == 1;
    PutAll(file, ok, facts);
    PutAll(file, ok, options);
    PutAll(file, ok, run.state);
    PutAll(file, ok, run.frames);
    PutAll(file, ok, run.blocks);
    ok = ok && fwrite(&run.end, 8, 1, file) == 1;
    ok = fclose(file) == 0 && ok;
    std::error_code error;
    if (ok) fs::rename(PathOf(part), PathOf(path), error);
    if (!ok || error) {
        std::error_code e2;
        fs::remove(PathOf(part), e2);
        return false;
    }
    return true;
}

bool Read(const std::string &path, Run &run) {
    FILE *file = Open(path, "rb");
    if (!file) return false;
    char magic[8];
    uint64_t frames = 0;
    std::vector<char> facts, options;
    bool ok = fread(magic, 1, 8, file) == 8 && !memcmp(magic, kMagic, 8) && fread(&run.when, 8, 1, file) == 1 &&
        fread(&frames, 8, 1, file) == 1;
    GetAll(file, ok, facts);
    GetAll(file, ok, options);
    GetAll(file, ok, run.state);
    GetAll(file, ok, run.frames);
    GetAll(file, ok, run.blocks);
    ok = ok && fread(&run.end, 8, 1, file) == 1;
    fclose(file);
    run.facts.assign(facts.begin(), facts.end());
    run.options.assign(options.begin(), options.end());
    return ok;
}

std::string Label(int slot) {
    FILE *file = Open(FileOf(slot), "rb");
    if (!file) return std::to_string(slot) + "  (empty)";
    char magic[8] = {};
    int64_t when = 0;
    uint64_t frames = 0;
    const bool ok = fread(magic, 1, 8, file) == 8 && !memcmp(magic, kMagic, 8) && fread(&when, 8, 1, file) == 1 &&
        fread(&frames, 8, 1, file) == 1;
    fclose(file);
    if (!ok) return std::to_string(slot) + "  (not a run)";
    char stamp[24] = "";
    const std::time_t t = static_cast<std::time_t>(when);
    if (const std::tm *local = std::localtime(&t)) std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", local);
    return std::to_string(slot) + "  " + slugrun::Clock(frames / kFps) + "  " + stamp;
}

std::vector<std::string> Labels() {
    std::vector<std::string> all;
    for (int n = 1; n <= SLUG_CAP_SLOTS; n++) all.push_back(Label(n));
    return all;
}

std::vector<std::string> shown; /* The labels the menu has */

/* ---- the run being recorded or played */
enum { kNone, kRecords, kPlays } doing = kNone;

int wanted = kNone;
bool gone, differs;
Run run;
int slot;
uint64_t start, skipTo;
std::vector<uint64_t> hashes; /* work RAM's after each frame since the start */
std::vector<uint8_t> home, moment;
std::string homeOptions;
neogecomp::Moments moments;
int held, hint;
bool shotAsked;
bool waits = false; // A frame has run whose picture has not gone on screen yet
const uint32_t *waitsPicture = nullptr;
std::vector<int16_t> waitsSound;

uint64_t Hash() {
    const uint8_t *ram = bus_wram();
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t at = 0; at < 65536; at += 8) {
        uint64_t k;
        memcpy(&k, ram + at, 8);
        h = (h ^ k) * 0x100000001B3ull;
        h ^= h >> 32;
    }
    return h;
}

slugrun::Facts Now() {
    slugrun::Facts f;
    f.game = game;
    f.console = getenv("SLUG_AES") != nullptr;
    const char *full = getenv("MSLUG_EXTENDED");
    f.full = ng_screen_w > 320 && full && !strcmp(full, "1");
    f.width = ng_screen_w;
    f.fast = ng_cpu_factor - 1;
    f.dips = slugrun::Env("MSLUG_DIPS");
    f.more = slugrun::Env("SLUG_DIPS_MORE");
    return f;
}

void Begin() {
    if (!cap_writable()) return cap_say(SLUG_CAP_NO_RUN);
    slot = 0;
    std::error_code error;
    for (int n = 1; n <= SLUG_CAP_SLOTS && !slot; n++)
        if (!fs::exists(PathOf(FileOf(n)), error)) slot = n;
    if (!slot) return cap_say(SLUG_CAP_FULL_WORDS);
    run = {};
    run.facts = Now().Text();
    run.options = slug_run_options();
    slug_state_keep(run.state);
    start = slug_run_frame;
    hashes.clear();
    doing = kRecords;
    cap_say("RECORDING A RUN");
}

void Save() {
    doing = kNone;
    if (run.frames.empty()) return cap_say("NO RUN: NOTHING WAS PLAYED");
    run.when = static_cast<int64_t>(std::time(nullptr));
    run.blocks.clear();
    for (size_t b = kBlock; b <= hashes.size(); b += kBlock) run.blocks.push_back(hashes[b - 1]);
    run.end = hashes.empty() ? 0 : hashes.back();
    if (Write(run, FileOf(slot))) {
        Mine().Set(1, slot - 1); /* Play a run plays the newest */
        cap_say(("RUN " + std::to_string(slot) + " SAVED").c_str());
    } else {
        cap_say(SLUG_CAP_NO_RUN);
    }
    run = {};
}

/* `back`: the player's own game again; else it goes on from here */
void Stop(bool back) {
    if (doing != kPlays) return;
    doing = kNone;
    skipTo = 0;
    slug_run_options_set(homeOptions);
    if (back) {
        slug_state_put(home, true);
        slug_tools_clear();
    }
    home.clear();
    moments.Clear();
    run = {};
}

void Play() {
    const int which = Mine().values[1] + 1;
    Run next;
    std::error_code error;
    if (!fs::exists(PathOf(FileOf(which)), error)) return cap_say(("THERE'S NO RUN " + std::to_string(which)).c_str());
    if (!Read(FileOf(which), next) || next.frames.empty()) return cap_say("THIS FILE ISN'T A WHOLE RUN");
    if (const std::string why = slugrun::Refusal(slugrun::Read(next.facts), Now()); !why.empty())
        return cap_say(why.c_str());
    std::vector<uint8_t> before;
    slug_state_keep(before);
    if (!slug_state_put(next.state, false)) {
        slug_state_put(before, false);
        return cap_say("THIS RUN IS FROM ANOTHER VERSION OF THE GAME");
    }
    homeOptions = slug_run_options();
    slug_run_options_set(next.options);
    slug_tools_clear();
    run = std::move(next);
    home = std::move(before);
    start = slug_run_frame;
    hashes.clear();
    moments.Clear();
    slot = which;
    differs = false;
    skipTo = 0;
    hint = 0;
    held = ~0;
    doing = kPlays;
    cap_say(("RUN " + std::to_string(which)).c_str());
}

size_t At() { return static_cast<size_t>(slug_run_frame - start); }

/* After a frame was run: recorded, or compared */
void Note(const ng_input_t *in) {
    if (doing == kNone) return;
    if (slug_run_frame <= start) { /* taken back to before it began */
        if (doing == kRecords) Save();
        return;
    }
    const size_t k = At() - 1;
    if (doing == kRecords) {
        if (k > run.frames.size()) return Save(); /* A frame was missed: the run is what it was before it */
        run.frames.resize(k);
        Buttons b;
        memcpy(b.data(), in, b.size());
        run.frames.push_back(b);
    } else {
        moments.Note();
        if (!moments.Begun() || moments.Frames() >= 6) {
            slug_state_keep(moment);
            moments.Keep(moment);
        }
    }
    hashes.resize(k, 0);
    hashes.push_back(Hash());
    if (doing == kPlays && !differs && (k + 1) % kBlock == 0 && (k + 1) / kBlock <= run.blocks.size() &&
        hashes[k] != run.blocks[(k + 1) / kBlock - 1]) {
        differs = true;
        cap_say(("NOT AS RECORDED FROM " + slugrun::Clock((k + 1 - kBlock) / kFps)).c_str());
    }
}

void Buttons_(ng_input_t *in, size_t k) { memcpy(in, run.frames[k].data(), sizeof *in); }

size_t firstRow, rows;
int firstCommand = -1;
} // namespace

extern "C" {
void cap12_begin(const char *name) {
    game = name;
    const std::string stem = game;
    title = stem == "mslug2t"          ? "Metal Slug 2 Turbo"
        : stem.rfind("mslug2", 0) == 0 ? "Metal Slug 2"
        : stem.rfind("mslugx", 0) == 0 ? "Metal Slug X"
                                       : "Metal Slug";
    cap_init("captures", title.c_str(), 0);
    cap_keep(Mine().values[0]);
}

void cap12_run(void) { wanted = kRecords; }

void cap12_play(void) { wanted = kPlays; }

int cap12_plays(void) { return doing == kPlays; }

void cap12_lost(void) { gone = true; }

void cap12_shot(const uint32_t *fb) {
    int w = ng_screen_w;
    const uint32_t *part = display_crop(fb, &w);
    cap_shot(part, w, 224, w);
}

void cap12_turn(ng_input_t *in) {
    static long turn = 0;
    if (const int asked = cap_script(++turn)) { /* checks only: nothing in the players */
        if (asked & 1) cap_video();
        if (asked & 2) cap_last();
        shotAsked = (asked & 4) != 0;
        if (asked & 8) cap12_run();
        if (asked & 16) cap12_play();
        if (asked & 32) in->p1 |= NG_RIGHT;
        if (asked & 64) in->p1 |= NG_LEFT;
        if (asked & 128) in->start1 = 1;
    }
    if (gone) {
        gone = false;
        if (doing == kRecords) Save();
        Stop(false);
    }
    if (doing == kRecords && slug_run_options() != run.options) {
        Save();
        cap_say("A SETTING CHANGED: THE RUN ENDS HERE");
    }
    if (doing == kRecords && ng_cpu_factor - 1 != slugrun::Read(run.facts).fast) {
        Save();
        cap_say("THE SPEED CHANGED: THE RUN ENDS HERE");
    }
    if (wanted && slug_attack_on()) {
        wanted = kNone;
        cap_say(slug_attack_not_here());
    }
    if (wanted) {
        const int asked = wanted, was = doing;
        wanted = kNone;
        if (asked == kRecords) {
            if (was == kRecords)
                Save();
            else {
                Stop(true);
                if (was == kPlays)
                    cap_say("BACK TO YOUR GAME");
                else
                    Begin();
            }
        } else {
            if (was == kRecords) Save();
            Stop(true);
            if (was == kPlays)
                cap_say("BACK TO YOUR GAME");
            else
                Play();
        }
    }
    if (doing != kPlays) return;
    /* While one plays the player's controls are not the game's: left and right skip, Start takes over */
    const int now = (in->p1 & NG_LEFT ? 1 : 0) | (in->p1 & NG_RIGHT ? 2 : 0) | (in->start1 ? 4 : 0),
              pressed = now & ~held;
    held = now;
    const size_t jump = static_cast<size_t>(10 * kFps);
    if (pressed & 4) {
        Stop(false);
        memset(in, 0, sizeof *in);
        return cap_say("YOURS FROM HERE");
    }
    if (pressed & 2) skipTo = std::min<uint64_t>(std::max(skipTo, slug_run_frame) + jump, start + run.frames.size());
    if (pressed & 1) {
        const uint64_t to = slug_run_frame > start + jump ? slug_run_frame - jump : start;
        while (slug_run_frame > to) {
            const std::vector<uint8_t> *then = moments.StepBack();
            if (!then) break;
            moment = *then;
            slug_state_put(moment, false);
        }
        if (slug_run_frame > to) {
            moment = run.state;
            slug_state_put(moment, false);
            slug_run_frame = start;
            moments.Clear();
        }
        slug_tools_clear();
        skipTo = slug_run_frame < to ? to : 0;
    }
    for (int n = 0; n < 20 && slug_run_frame < skipTo && At() < run.frames.size(); n++) {
        ng_input_t given;
        Buttons_(&given, At());
        slug_step_unseen(&given);
        Note(&given);
    }
    if (slug_run_frame >= skipTo) skipTo = 0;
    if (slug_run_frame < start || At() >= run.frames.size()) {
        const bool atEnd = At() == run.frames.size() && !hashes.empty(), exact = atEnd && hashes.back() == run.end;
        fprintf(stderr, "run: ended after %zu frames, %s\n", hashes.size(),
            exact && !differs ? "exactly as recorded" : "NOT as recorded");
        cap_say(atEnd && !exact ? "THE RUN IS OVER (NOT AS RECORDED)" : "THE RUN IS OVER");
        Stop(true);
        memset(in, 0, sizeof *in);
    }
}

void cap12_before(ng_input_t *in) {
    if (doing == kPlays && slug_run_frame >= start && At() < run.frames.size()) Buttons_(in, At());
}

void cap12_after(const ng_input_t *in, const uint32_t *fb, const int16_t *sound, size_t frames) {
    Note(in);
    waits = true;
    waitsPicture = fb;
    waitsSound.clear();
    if (!cap_idle() && sound) waitsSound.assign(sound, sound + frames * 2);
}

void cap12_amend(const ng_input_t *in) {
    if (doing != kRecords || run.frames.empty() || run.frames.size() != At() || hashes.size() != At()) return;
    memcpy(run.frames.back().data(), in, run.frames.back().size());
    hashes.back() = Hash();
}

const uint32_t *cap12_shown(const uint32_t *fb) {
    if (!waits) return fb; // stopped, taken back, or run unseen
    waits = false;
    if (shotAsked) {
        shotAsked = false;
        cap12_shot(fb);
    }
    if (cap_idle()) {
        cap_frame(nullptr, 0, 0, 0, nullptr, 0, 0, 0);
        return fb;
    }
#ifdef SLUG_CAP_TEST
    if (static const char *const to = getenv("SLUG_CAP_SHOWN");
        to && cap_recording()) { // Each picture shown, to hold against the video's
        static FILE *const file = fopen(to, "wb");
        const int32_t head[2] = {ng_screen_w, fb != waitsPicture};
        if (file) fwrite(head, 4, 2, file), fwrite(fb, 4, static_cast<size_t>(ng_screen_w) * 224, file), fflush(file);
    }
#endif
    int w = ng_screen_w;
    const uint32_t *part = display_crop(fb, &w);
    cap_frame(part, w, 224, w, waitsSound.data(), waitsSound.size() / 2, 1, cap12_filter());
    return fb;
}

int cap12_end(int again) {
    if (waits) cap12_shown(waitsPicture); // The last frame
    if (doing == kRecords) Save();
    const bool back = doing == kPlays;
    Stop(back);
    cap_end();
    while (const char *n = cap_note()) (void)n;
    return back && again;
}
}

void CaptureOverlay(port::Hud &hud) {
    if (cap_recording()) hud.Text(0.985f, 0.09f, 1, "REC " + slugrun::Clock(cap_seconds()), 0xFF4040FFu);
    const float y = cap_recording() ? 0.16f : 0.09f;
    if (doing == kRecords) hud.Text(0.985f, y, 1, "RUN " + slugrun::Clock(run.frames.size() / kFps), 0xFF40D0FFu);
    if (doing == kPlays) {
        hud.Text(0.985f, y, 1, "RUN " + slugrun::Clock(At() / kFps) + " / " + slugrun::Clock(run.frames.size() / kFps),
            0xFF40D0FFu);
        if (hint < 300) {
            hint++;
            hud.Line("LEFT, RIGHT: 10 SECONDS   START: TAKE OVER");
        }
    }
}

namespace slug {
void AddCaptureRows(recomp::MenuConfig &mc) {
    shown = Labels();
    firstRow = mc.features.size();
    rows = Mine().list.size();
    for (const recomp::FeatureInfo &feature : Mine().list)
        mc.features.push_back({feature.category, feature.title, feature.description, feature.choices});
    mc.features[firstRow + 1].choices = shown;
    const auto mine = [](size_t i) { return i >= firstRow && i < firstRow + rows; };
    mc.value = [=, value = std::move(mc.value)](size_t i) {
        return mine(i) ? Mine().values[i - firstRow] : value ? value(i) : 0;
    };
    mc.setValue = [=, setValue = std::move(mc.setValue)](size_t i, int v) {
        if (mine(i)) {
            Mine().Set(i - firstRow, v);
            cap_keep(Mine().values[0]);
        } else if (setValue) {
            setValue(i, v);
        }
    };
    mc.defaultValue = [=, defaultValue = std::move(mc.defaultValue)](
                          size_t i) { return mine(i) || !defaultValue ? 0 : defaultValue(i); };
    firstCommand = static_cast<int>(mc.commands.size());
    mc.commands.push_back({"Video", SLUG_CAP_VIDEO, SLUG_CAP_VIDEO_WORDS});
    mc.commands.push_back({"Video", SLUG_CAP_LAST, SLUG_CAP_LAST_WORDS});
    mc.commands.push_back({"Video", SLUG_CAP_SHOT, SLUG_CAP_SHOT_WORDS});
    mc.commands.push_back({"Video", SLUG_CAP_RUN, SLUG_CAP_RUN_WORDS});
    mc.commands.push_back({"Video", SLUG_CAP_PLAY, SLUG_CAP_PLAY_WORDS});
    mc.commands.push_back({"Video", SLUG_CAP_FOLDER, SLUG_CAP_FOLDER_WORDS});
}
} // namespace slug

extern "C" void slug_window_shot(void);
extern "C" void slug_window_folder(const char *path);

namespace slug {
int CaptureCommand(int id) {
    switch (firstCommand < 0 ? -1 : id - firstCommand) {
    case 0:
        cap_video();
        return 1;
    case 1:
        cap_last();
        return 1;
    case 2:
        slug_window_shot();
        return 1;
    case 3:
        cap12_run();
        return 1;
    case 4:
        cap12_play();
        return 1;
    case 5:
        slug_window_folder(cap_folder());
        return 2;
    }
    return 0;
}

bool CaptureRowsOld() { return Labels() != shown; }

void ResetCapture() {
    Mine().Set(0, 0);
    cap_keep(0);
}
} // namespace slug
