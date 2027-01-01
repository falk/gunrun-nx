// SPDX-License-Identifier: GPL-3.0-only
// slug_crt.h, as a part of menu.cpp: that one is in every game, and has the questions (SlugAsk).
#include "slug_crt.h"
#include <chrono>
#include <cstdio>
#ifdef _WIN32
#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

namespace recomp {
namespace crt {
    using Clock = std::chrono::steady_clock;
    static bool there = false;                        // SLUG_CRT_NOW was given
    static int now[3], first[3];                      // Output, monitor, screen
    static bool on = false, ask = false;              // SLUG_CRT
    static std::string why;                           // SLUG_CRT_WHY
    static int place[4];                              // The screen
    static FILE *in = nullptr, *out = nullptr;        // The pipe
    enum Question { kNone, kKeep, kWhy, kChange };
    static Question question = kNone;
    static bool restart = false;
    static Clock::time_point until, changed;          // The time to answer; the last change
#ifdef SLUG_TEST
    static Clock::time_point asked;
#endif
    static constexpr int kSeconds = 10;
    static constexpr const char *kKeepWords =
        "If you see the game well, choose Continue. If not, the normal picture comes back by itself in {} seconds.";

    static void Read() {
        static bool known = false;
        if (known) return;
        known = true;
        const char *e = std::getenv("SLUG_CRT_NOW");
        there = e && std::sscanf(e, "%d %d %d", now, now + 1, now + 2) == 3;
        std::copy(now, now + 3, first);
        long long from = -1, to = -1;
        int asked = 0;
        e = std::getenv("SLUG_CRT_WHY");
        if (e) why = e;
        e = std::getenv("SLUG_CRT");
        if (!there || !e ||
            std::sscanf(e, "%d %d %d %d %d %lld %lld", place, place + 1, place + 2, place + 3, &asked, &from, &to) != 7)
            return;
#ifdef _WIN32
        const int a = _open_osfhandle(static_cast<intptr_t>(from), 0), b = _open_osfhandle(static_cast<intptr_t>(to), 0);
        in = a < 0 ? nullptr : _fdopen(a, "r");
        out = b < 0 ? nullptr : _fdopen(b, "w");
#else
        in = fdopen(static_cast<int>(from), "r");
        out = fdopen(static_cast<int>(to), "w");
#endif
        on = true;
        ask = asked != 0;
    }

    // One line to the program that switches the screen, and its answer
    static std::string Tell(const char *what) {
        if (!in || !out) return "no";
        std::fprintf(out, "%s\n", what);
        std::fflush(out);
        char line[256] = "";
        if (!std::fgets(line, sizeof line, in)) return "no";
        line[strcspn(line, "\r\n")] = 0;
        return line;
    }

    static void Write() {
        const char *path = std::getenv("SLUG_CRT_CHOICES");
        if (!path) return;
        std::ofstream file(std::filesystem::u8path(path), std::ios::trunc);
        file << "crt_output=" << now[0] << "\ncrt_monitor=" << now[1] << "\ncrt_display=" << now[2] << "\n";
    }

    static void Off() { // The normal picture, from the next start on
        now[0] = 0;
        Write();
        restart = true;
    }

    static bool Differs() {
        return now[0] != first[0] || (now[0] && (now[1] != first[1] || now[2] != first[2]));
    }

    // The question has been answered.
    static void Said(bool yes) {
        const Question which = question;
        question = kNone;
        if (which == kKeep) {
            ask = false;
            if (yes && Tell("keep") == "ok") return;
            Tell("away");
            Off();
        } else if (which == kWhy) {
            if (yes) return;
            now[0] = first[0] = 0;
            Write();
        } else if (which == kChange) {
            if (yes) {
                restart = true;
                return;
            }
            std::copy(first, first + 3, now);
            Write();
        }
    }

    // Three rows at the end of the host's; the Display page has its own order (slug_display.h).
    static void Rows(MenuConfig &mc) {
        Read();
        if (!there) return;
        const size_t from = mc.features.size();
        mc.features.push_back({"Display", SLUG_CRT_OUTPUT, SLUG_CRT_OUTPUT_WORDS " Changing it restarts the game.",
            {"Off", "On"}});
        mc.features.push_back({"Display", SLUG_CRT_MONITOR, SLUG_CRT_MONITOR_WORDS, {SLUG_CRT_MONITORS}});
        mc.features.push_back({"Display", SLUG_CRT_SCREEN, SLUG_CRT_SCREEN_WORDS, {SLUG_CRT_SCREENS}});
        mc.value = [from, own = mc.value](size_t i) { return i >= from ? now[i - from] : own ? own(i) : 0; };
        mc.setValue = [from, own = mc.setValue](size_t i, int value) {
            if (i < from) {
                if (own) own(i, value);
                return;
            }
            if (now[i - from] == value) return;
            now[i - from] = value;
            changed = Clock::now();
            Write();
        };
        mc.defaultValue = [from, own = mc.defaultValue](size_t i) { return i >= from || !own ? 0 : own(i); };
        if (mc.offered)
            mc.offered = [from, own = mc.offered](size_t i, int choice) { return i >= from || own(i, choice); };
        if (mc.favourite)
            mc.favourite = [from, own = mc.favourite](size_t i, int choice) { return i < from && own(i, choice); };
    }
} // namespace crt
} // namespace recomp

extern "C" {
int slug_crt_on(void) {
    recomp::crt::Read();
    return recomp::crt::on;
}

void slug_crt_screen(int *x, int *y, int *w, int *h) {
    int *const to[4] = {x, y, w, h};
    for (int i = 0; i < 4; i++) *to[i] = recomp::crt::place[i];
}

void slug_crt_place(int ow, int oh, int lines, int *x, int *y, int *w, int *h) {
    *x = 0;
    *w = ow;
    *h = lines * std::max(1, oh / lines);
    *y = (oh - *h) / 2;
}

int slug_crt_asks(void) {
    using namespace recomp::crt;
    Read();
#ifdef SLUG_TEST // SLUG_CRT_TURNS: the player turns it on
    if (there && !restart && !now[0] && why.empty() && std::getenv("SLUG_CRT_TURNS")) {
        now[0] = 1;
        Write();
    }
#endif
    return there && !question && !restart && (ask || !why.empty() || Differs());
}

void slug_crt_ask(void) {
    using namespace recomp::crt;
    if (ask) {
        question = kKeep;
        until = Clock::now() + std::chrono::seconds(kSeconds);
        recomp::SlugAsk("KEEP THIS PICTURE?", recomp::i18n::TrFormat(kKeepWords, {std::to_string(kSeconds)}));
        return;
    }
    if (!why.empty()) {
        question = kWhy;
        recomp::SlugAsk("CRT OUTPUT ISN'T ON",
            recomp::i18n::Tr(why) + " " +
                recomp::i18n::Tr(std::string("Continue plays with the normal picture. Cancel also turns CRT output off.")));
        why.clear(); // Said once
        return;
    }
    question = kChange;
#ifdef SLUG_TEST
    asked = Clock::now();
#endif
#ifndef SLUG_CRT_CHANGE_WORDS // XX has its own
#define SLUG_CRT_CHANGE_WORDS                                                                                          \
    "The game will restart. On a CRT it has the original play area, and saves don't carry over between the two play "   \
    "areas. Your place here is kept for when you switch back."
#endif
    recomp::SlugAsk("CHANGE CRT OUTPUT?", SLUG_CRT_CHANGE_WORDS);
}

int slug_crt_restart(int menu) {
    using namespace recomp::crt;
    if (!there || restart) return restart;
    if (question == kNone && Differs() && !recomp::SlugAsking()) {
        // The choices can be gone through first.
        if (menu && Clock::now() - changed < std::chrono::milliseconds(900)) return 0;
        if (menu) slug_crt_ask(); // (otherwise the host opens it: slug_crt_asks)
    } else if (question != kNone && !menu) { // The menu was closed over the question.
        recomp::SlugDrop();
        Said(question == kWhy);
#ifdef SLUG_TEST // and says yes a second later
    } else if (question == kChange && std::getenv("SLUG_CRT_TURNS") && Clock::now() - asked > std::chrono::seconds(1)) {
        recomp::SlugDrop();
        Said(true);
#endif
    } else if (question == kKeep) {
        const int left = static_cast<int>(
            std::chrono::ceil<std::chrono::seconds>(until - Clock::now()).count());
#ifdef SLUG_TEST // SLUG_CRT_SAYS: the player says yes after two seconds
        if (left < 9 && std::getenv("SLUG_CRT_SAYS")) {
            recomp::SlugDrop();
            Said(true);
            return restart;
        }
#endif
        if (left <= 0) {
            recomp::SlugDrop();
            Said(false);
        } else
            recomp::popup.text = recomp::i18n::TrFormat(kKeepWords, {std::to_string(left)});
    }
    return restart;
}

void slug_crt_away(void) { recomp::crt::Tell("away"); }

int slug_crt_back(void) {
    using namespace recomp::crt;
    char known[8] = "";
    int p[4];
    if (std::sscanf(Tell("again").c_str(), "ok %d %d %d %d %7s", p, p + 1, p + 2, p + 3, known) != 5) return 0;
    std::copy(p, p + 4, place);
    return 1;
}
}
