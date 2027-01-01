// SPDX-License-Identifier: GPL-3.0-only
// slug-crt: switches a real CRT to a game's own resolution and rate, and back. The only program here that changes a
// screen's mode. slug-go starts it (slug/crt_link.h) and keeps its input open; the game has the same pipe
// (shared/slug_crt.h). When both are gone, however they ended, the input closes, and the desktop comes back.
//
//   slug-crt FILE       FILE: the screens whose picture the player has said yes to. The log goes beside it.
// Read, one a line, each answered with one line:
//   make MONITOR SCREEN WIDTH HEIGHT RATE      -> ok X Y WIDTH HEIGHT ask|kept     or: no SENTENCE
//        SCREEN: 0 finds the CRT, 1 the main screen, 2... the others
//   keep     the player can see the picture    -> ok, or no if it was too late
//   asked    has the player said yes?          -> kept or ask, or no if the picture is not there
//   away     another program is in front       -> ok
//   again    the game is back in front         -> as make
//   back     the desktop again                 -> ok
#include "crt_mode.h"
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#else
#include <csignal>
#include <unistd.h>
#endif
#include <filesystem>
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

// What each kind of monitor takes. Written down here once more, so that no file or fault in Switchres can widen it.
struct Range {
    double lines_low, lines_high; // Hz
    int low, high, interlaced_low, interlaced_high;
};

struct Monitor {
    const char *name; // Switchres' own name of it
    std::vector<Range> ranges;
};

static const Range k15{15625, 16200, 192, 288, 448, 576}, kTv{15625, 15750, 192, 288, 448, 576},
    k25{24960, 24960, 384, 400, 768, 800}, k31{31400, 31500, 400, 512, 0, 0};
// In the order of the setting (slug_crt.h, SLUG_CRT_MONITORS)
static const Monitor kMonitors[] = {
    {"arcade_15", {k15}}, {"generic_15", {kTv}}, {"arcade_15_25_31", {k15, k25, k31}}, {"arcade_31", {k31}}};

static bool Allowed(const Monitor &monitor, const crt::Mode &mode) {
    if (!(mode.rate >= 49.5 && mode.rate <= 65)) return false;
    for (const Range &range : monitor.ranges) {
        const int low = mode.interlaced ? range.interlaced_low : range.low,
                  high = mode.interlaced ? range.interlaced_high : range.high;
        // A graphics card can't hit every frequency exactly, so allow a thousandth.
        if (mode.lines_rate >= range.lines_low * 0.999 && mode.lines_rate <= range.lines_high * 1.001 &&
            low > 0 && mode.height >= low && mode.height <= high)
            return true;
    }
    return false;
}

struct Wish {
    int monitor = 0, screen = 0, width = 0, height = 0;
    double rate = 0;
};

static fs::path s_file;
static Wish s_wish;
static bool s_shown = false, s_trial = false;
static std::string s_key; // Monitor, lines and screen, as noted in s_file
static Clock::time_point s_until;
// How long a picture nobody has said yes to may stay. The game asks for 10 seconds; it needs a moment to start.
static constexpr std::chrono::seconds kTrial(20);

static void Back() {
    if (s_shown) fprintf(stderr, "the desktop comes back\n");
    s_shown = false;
    crt::Close();
    fflush(stderr);
}

static bool Kept(const std::string &key) {
    std::ifstream file(s_file);
    for (std::string line; std::getline(file, line);)
        if (line == key) return true;
    return false;
}

static std::string Make() {
    std::string why;
    Back();
    const Monitor &monitor = kMonitors[s_wish.monitor];
    const std::vector<crt::Screen> screens = crt::Screens(why);
    if (screens.empty()) return "no " + (why.empty() ? "No screen was found." : why);
    size_t at = screens.size();
    if (s_wish.screen > 0)
        at = s_wish.screen - 1;
    else {
        // A desktop with so few lines is a CRT's.
        for (size_t i = screens.size(); i-- > 0;)
            if (screens[i].height <= 576) at = i;
        if (at == screens.size() && screens.size() == 1) at = 0;
        if (at == screens.size()) return "no Choose which screen is the CRT in CRT screen.";
    }
    if (at >= screens.size()) return "no The screen chosen in CRT screen isn't connected.";
    const crt::Screen screen = screens[at];
    const bool tall = s_wish.height > 288, only31 = monitor.ranges[0].lines_low > 30000;
    // On a 15 kHz monitor 480 lines only fit interlaced. Where only 31 kHz works, each of the 224 lines is shown twice.
    bool has31 = false;
    for (const Range &range : monitor.ranges) has31 |= range.lines_low > 30000;
    const bool interlaced = tall && !has31;
    const int height = !tall && only31 ? s_wish.height * 2 : s_wish.height;
    s_key = std::string(monitor.name) + " " + std::to_string(height) + (interlaced ? "i " : " ") + screen.name;
    if (!crt::Open(screen, monitor.name, interlaced, why)) {
        crt::Close();
        return "no " + why;
    }
    bool planned = false;
    // First a very wide mode, which every card can time exactly. Then the game's own columns.
    for (int width : {2560, s_wish.width}) {
        crt::Mode mode = {};
        if (!crt::Plan(width, height, s_wish.rate, interlaced, mode)) continue;
        fprintf(stderr, "planned: %dx%d%s, %.4f Hz, %.1f lines a second\n", mode.width, mode.height,
            mode.interlaced ? "i" : "", mode.rate, mode.lines_rate);
        // As many lines as asked for, or a few black ones more. Columns: a whole number for each of the game's.
        if (mode.made && !mode.doubled && mode.interlaced == interlaced && mode.width % s_wish.width == 0 &&
            mode.width > 0 && mode.height >= height && mode.height < height + height / 3 &&
            std::fabs(mode.rate / s_wish.rate - 1) < 0.02 && Allowed(monitor, mode)) {
            planned = true;
            break;
        }
        fprintf(stderr, "not used\n");
    }
    crt::Screen now = screen;
    if (planned) {
        s_shown = true;
        planned = crt::Show(now);
    }
    if (!planned) {
        Back();
        return "no Your graphics card couldn't make the CRT's picture, so this is the normal one.";
    }
    s_trial = !Kept(s_key);
    s_until = Clock::now() + kTrial;
    fprintf(stderr, "on %s: %dx%d at %d,%d, %s\n", now.name.c_str(), now.width, now.height, now.x, now.y,
        s_trial ? "to be asked" : "known");
    char line[128];
    snprintf(line, sizeof line, "ok %d %d %d %d %s", now.x, now.y, now.width, now.height, s_trial ? "ask" : "kept");
    return line;
}

static std::string Answer(const std::string &line) {
    Wish wish;
    if (sscanf(line.c_str(), "make %d %d %d %d %lf", &wish.monitor, &wish.screen, &wish.width, &wish.height,
            &wish.rate) == 5) {
        if (wish.monitor < 0 || wish.monitor >= static_cast<int>(std::size(kMonitors)) || wish.screen < 0 ||
            wish.width < 256 || wish.width > 720 || wish.height < 192 || wish.height > 512)
            return "no That isn't a picture for a CRT.";
        s_wish = wish;
        return Make();
    }
    if (line == "again") return s_wish.width ? Make() : "no Nothing was made before.";
    if (line == "keep") {
        if (!s_shown) return "no";
        if (s_trial) std::ofstream(s_file, std::ios::app) << s_key << "\n";
        s_trial = false;
        return "ok";
    }
    if (line == "asked") return !s_shown ? "no" : s_trial ? "ask" : "kept";
    if (line == "away" || line == "back") {
        Back();
        return "ok";
    }
    return "no ?";
}

// The lines read, by a thread of their own. An empty one stands for the end.
static std::mutex s_mutex;
static std::condition_variable s_more;
static std::deque<std::string> s_lines;

static void Push(const std::string &line) {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_lines.push_back(line);
    s_more.notify_one();
}

static void Read() {
    char line[256];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        if (*line) Push(line);
    }
    Push("");
}

static int Run() {
    const fs::path log = s_file.parent_path() / "crt-log.txt";
#ifdef _WIN32
    if (!_wfreopen(log.c_str(), L"w", stderr)) return 1;
#else
    if (!freopen(log.c_str(), "w", stderr)) return 1;
#endif
    // Only the answers go to the real output. Whatever Switchres prints by itself goes into the log.
    FILE *out = fdopen(dup(1), "w");
    if (!out || dup2(fileno(stderr), 1) < 0) return 1;
#ifndef _WIN32
    // Asked to end, by whatever: the desktop comes back first.
    signal(SIGPIPE, SIG_IGN);
    static sigset_t ends;
    sigemptyset(&ends);
    for (int one : {SIGTERM, SIGINT, SIGHUP}) sigaddset(&ends, one);
    pthread_sigmask(SIG_BLOCK, &ends, nullptr);
    std::thread([] {
        int which;
        sigwait(&ends, &which);
        Push("");
    }).detach();
#endif
    std::thread(Read).detach();
    for (;;) {
        std::string line;
        {
            std::unique_lock<std::mutex> lock(s_mutex);
            const auto any = [] { return !s_lines.empty(); };
            if (s_shown && s_trial) {
                if (!s_more.wait_until(lock, s_until, any)) {
                    lock.unlock();
                    fprintf(stderr, "nobody said yes in time\n");
                    Back();
                    continue;
                }
            } else
                s_more.wait(lock, any);
            line = s_lines.front();
            s_lines.pop_front();
        }
        fprintf(stderr, "> %s\n", line.c_str());
        if (line.empty()) break;
        const std::string answer = Answer(line);
        fprintf(stderr, "< %s\n", answer.c_str());
        fflush(stderr);
        fprintf(out, "%s\n", answer.c_str());
        fflush(out);
    }
    Back();
    std::_Exit(0); // (the thread that reads may still be waiting)
}

#ifdef _WIN32
int main() {
    int count = 0;
    wchar_t **args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (count != 2) return 1;
    s_file = args[1];
    return Run();
}
#else
int main(int count, char **args) {
    if (count != 2) return 1;
    s_file = args[1];
    return Run();
}
#endif
