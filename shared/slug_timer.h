// The clock of a Speedrun (training/slug_attack.h), the same in all eight games: each game only says what it sees in a
// frame (Look). It starts as the player's feet touch the ground at the beginning of Mission 1 and stops with the last hit
// on the last boss. It counts the board's own frames: slowdown is in the time, our menu is not. Never writes to the game.
// In a Boss Rush it runs only while a boss is fought.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace slugtimer {
struct Look {
    bool lands = false;  // Mission 1: the player stands on the ground and can move
    bool beaten = false; // The last boss has had the last hit
    bool plays = false;  // Player 1 plays
    bool asked = false;  // ... or is at the CONTINUE count
};

// Where the time is, at the right: below the FPS counter, player 2's score and the marks of a recording, above GO!
constexpr float kPlace = 0.225f;

// M:SS.CC, from an hour on H:MM:SS.CC
inline std::string Clock(uint64_t frames, double rate) {
    const auto all = static_cast<uint64_t>(static_cast<double>(frames) * 100 / rate + 1e-6);
    const auto part = [all](uint64_t by, uint64_t of) { return static_cast<unsigned>(all / by % of); };
    char text[32];
    if (all >= 360000)
        std::snprintf(text, sizeof text, "%u:%02u:%02u.%02u", static_cast<unsigned>(all / 360000), part(6000, 60),
            part(100, 60), part(1, 100));
    else
        std::snprintf(text, sizeof text, "%u:%02u.%02u", part(6000, 60), part(100, 60), part(1, 100));
    return text;
}

struct Timer {
    enum State { kWaits, kRuns, kStands };

    struct Run {
        State state = kWaits;
        uint64_t frames = 0;
        int continues = 0;
        bool asked = false;  // At the CONTINUE count
        int bosses = 0;      // Boss Rush: beaten so far
        bool beaten = false; // ... and this mission's is one of them
    } now;

    // A frame was played, or a few at once. The same number again: that frame was run once more with other controls
    void Step(uint64_t frame, const Look &look) {
        const uint64_t passed = Passed(frame);
        if (now.state == kWaits && look.lands)
            now.state = kRuns;
        else if (now.state == kRuns)
            now.frames += passed;
        if (now.state != kRuns) return;
        if (look.beaten) now.state = kStands;
        Continues(look);
    }

    // The same in a Boss Rush. fight: a boss is fought; beaten: the mission's boss has had the last hit; last: he is the
    // last mission's
    void Step(uint64_t frame, const Look &look, bool fight, bool beaten, bool last) {
        const uint64_t passed = Passed(frame);
        if (now.state == kStands) return;
        if (now.state == kRuns) now.frames += passed;
        now.bosses += beaten && !now.beaten;
        now.beaten = beaten;
        now.state = beaten && last ? kStands : fight && !beaten ? kRuns : kWaits;
        Continues(look);
    }

private:
    uint64_t Passed(uint64_t frame) {
        if (at != kNowhere && frame == at)
            now = before;
        else
            last = at;
        before = now;
        at = frame;
        return last != kNowhere && frame > last ? frame - last : 1;
    }

    void Continues(const Look &look) {
        now.continues += now.asked && look.plays;
        now.asked = look.asked || (now.asked && !look.plays); // (something may come between: a picture without either)
    }

    static constexpr uint64_t kNowhere = ~0ull;
    Run before;
    uint64_t at = kNowhere, last = kNowhere;
};
} // namespace slugtimer
