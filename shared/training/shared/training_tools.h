// SPDX-License-Identifier: GPL-3.0-only
// The training tools' loop logic (practice point, rewind and its countdown, replay of the last attempt), lifted from
// port/main.cpp (the lines around "The training tools") with the same constants and order of steps, so that the 1/2/X
// players and the 3/4/5 engine can run one piece of code. No SDL, no board: the host does the rest.
//
// Controls: the host's own record of one frame's controls (3/4/5: three words; 1/2/X: ng_input_t).
// Host: void PointSet(); void PointBack(); bool PointIsSet(); void PointClear(); bool TimelineStepBack();
//       void TimelineClear(); bool TimelineBegun(); void Say(const std::string &); void Note(const std::string &, int
//       frames); void ClearAudio();
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace port {

// bindings.h's bits
inline constexpr uint32_t kToolRewind = 1u << 10, kToolPointBack = 1u << 11, kToolPointSet = 1u << 12,
                          kToolFast = 1u << 13, kToolReplay = 1u << 14;
inline constexpr uint32_t kToolMomentFrames = 6; // A moment of the timeline every tenth of a second
inline constexpr int kFastForwardTimes[] = {6, 2, 3, 4, 8}; // Fast forward speed's choices

template <class Controls> struct TrainingTools {
    uint32_t toolsBefore = 0, rewindHeld = 0, rewoundMoments = 0;
    uint64_t rewindResumeAt = 0; // ns; 0 when no countdown is running
    bool pointByPlayer = false;
    std::vector<Controls> attempt, replay;
    size_t replayAt = 0;
    bool replaying = false;
    bool heard = false; // Rewind has its sound (slug_fast_sound.h): what waits to be played stays

    // The countdown after rewind, asked before the tools are read: whole seconds still to wait (0: none; the game
    // runs). Any of the training tools' buttons pressed in it ends it.
    uint64_t Countdown(uint64_t now, uint32_t pressed, bool cancel) {
        if (rewindResumeAt) {
            if (cancel || (pressed & (kToolRewind | kToolPointBack | kToolPointSet | kToolFast | kToolReplay))) {
                rewindResumeAt = 0;
            }
        }
        if (rewindResumeAt) {
            if (now < rewindResumeAt) {
                return (rewindResumeAt - now + 999999999ull) / 1000000000ull;
            }
            rewindResumeAt = 0;
        }
        return 0;
    }

    struct Frame {
        bool rewinding = false; // The game takes no frame
        bool fast = false;
        bool hold = false; // The countdown begins: the game takes no frame this pass
    };

    // `countdownChoice`: rewind_countdown's, 0 to 3 for 0, 1, 3 and 5 seconds
    template <class Host>
    Frame Step(
        Host &hw, uint64_t now, uint32_t toolsAll, bool pointOn, bool rewindOn, bool fastOn, int countdownChoice) {
        Frame out;
        uint32_t tools = toolsAll &
            ((pointOn ? kToolPointBack | kToolPointSet : 0) | (rewindOn ? kToolRewind : 0) | (fastOn ? kToolFast : 0));
        tools |= pointOn ? toolsAll & kToolReplay : 0;
        const bool fast = (tools & kToolFast) != 0;
        if (fast) {
            hw.Note("FAST FORWARD", 2);
        }
        out.fast = fast;
        const uint32_t toolsPressed = tools & ~toolsBefore;
        toolsBefore = tools;
        if (!rewindOn && hw.TimelineBegun()) {
            hw.TimelineClear();
        }
        if (!pointOn && hw.PointIsSet()) {
            hw.PointClear();
            pointByPlayer = false;
        }
        if (toolsPressed & kToolPointSet) {
            pointByPlayer = true;
            hw.PointSet();
            attempt.clear();
            replaying = false;
            hw.Say("PRACTICE POINT SET");
        }
        if ((toolsPressed & kToolReplay) && hw.PointIsSet()) {
            // (the attempt just made, or the one being replayed again)
            if (!replaying) {
                replay.swap(attempt);
            }
            hw.PointBack();
            attempt.clear();
            replayAt = 0;
            replaying = !replay.empty();
            hw.ClearAudio();
        }
        if (toolsPressed & kToolPointBack) {
            if (hw.PointIsSet()) {
                hw.PointBack();
                hw.ClearAudio();
                if (!replaying && !attempt.empty()) {
                    replay.swap(attempt);
                }
                attempt.clear();
                replaying = false;
                hw.Say(pointByPlayer ? "BACK TO THE PRACTICE POINT" : "START OVER");
            } else {
                hw.Say("NO PRACTICE POINT SET YET");
            }
        }
        // Rewind: while held, a moment further back every other frame (three times the speed of play, backwards)
        const bool rewinding = (tools & kToolRewind) != 0;
        if (rewinding) {
            if (rewindHeld++ % 2 == 0) {
                const bool went = hw.TimelineStepBack();
                rewoundMoments += went && rewindHeld > 1;
            }
            char words[48];
            snprintf(words, sizeof words, "REWIND  -%.1f s", rewoundMoments * kToolMomentFrames / 60.0);
            hw.Note(words, 2);
            if (!heard) hw.ClearAudio();
        } else {
            constexpr int kRewindCountdownSeconds[] = {0, 1, 3, 5};
            const int seconds =
                countdownChoice >= 0 && countdownChoice < 4 ? kRewindCountdownSeconds[countdownChoice] : 0;
            const bool begin = rewindHeld > 0 && seconds > 0;
            rewindHeld = rewoundMoments = 0;
            if (begin) {
                rewindResumeAt = now + static_cast<uint64_t>(seconds) * 1000000000ull;
                out.hold = true; // The game does not take its next frame: the countdown does, from the next pass
                return out;
            }
        }
        out.rewinding = rewinding;
        if (replaying && replayAt >= replay.size()) {
            replaying = false;
            hw.Say("YOURS FROM HERE");
        }
        return out;
    }

    // The controls the frame about to run takes, when a replay forces them (nullptr: the player's)
    const Controls *Forced(int &noteFrames, std::string &note) {
        if (!replaying) {
            return nullptr;
        }
        note = "REPLAY";
        noteFrames = 2;
        return &replay[replayAt++];
    }

    // A frame was run with `held`
    template <class Host> void Ran(Host &hw, const Controls &held) {
        if (hw.PointIsSet() && attempt.size() < 60 * 60 * 30) {
            attempt.push_back(held);
        }
    }
};

} // namespace port
