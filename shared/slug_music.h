// The player's own music in place of the game's: one player for all the games, so that the folder, the
// files' names and the sound are the same in all of them. neogecomp's soundtrack.h finds the songs the game asks for and
// reads the files. This finds the folder, writes songs.txt in it, and adds the music to the game's own sound right after a
// frame is run: volume, fast forward, rewind and videos have it from there.
#pragma once
#include "../lib/neogecomp/port/soundtrack.h"
#include "slug_env.h"
#include "slug_parts.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace slug {
class Music {
public:
    enum Choice { kOn, kShuffled, kOff }; // slug_qol.h's row

    // The folder chosen in the launcher (SLUG_SOUNDTRACK), or `beside`: soundtrack, next to the game's settings
    void Follow(neogecomp::Soundtrack &tap, int choice, const std::filesystem::path &beside, bool again = false) {
        if (choice == m_choice && !again) {
            return;
        }
        m_choice = choice;
        m_ready.clear();
        tap.Replace({});
        const auto *given = SLUG_ENV("SLUG_SOUNDTRACK");
        const std::filesystem::path folder = given && *given ? std::filesystem::path(given) : beside;
        std::error_code error;
        if (choice == kOff || !tap.Configured() || folder.empty()) {
            tap.state.song = -1;
            m_on = false;
            return;
        }
        if (!beside.empty()) {
            std::filesystem::create_directories(beside, error);
            List(beside / "songs.txt", port::SongList(tap));
        }
        m_player.Open(port::PathText(folder), tap, choice == kShuffled);
        m_on = m_player.Any();
        if (!m_on) {
            tap.state.song = -1;
        }
    }

    // samples: left and right in turn, `frames` of each, as the game made them since the last call
    void Mix(const neogecomp::Soundtrack::State &state, int16_t *samples, size_t frames, uint32_t rate) {
        if (!m_on || !frames || !rate) {
            return;
        }
        if (m_player.IsPlaylist()) {
            for (int n = 0; n < 64 && m_ready.size() / 2 < frames + kWaiting; n++) {
                m_player.Make(state, true, m_made);
                Take(rate);
            }
        } else {
            m_player.Make(state, true, m_made);
            Take(rate);
        }
        const size_t count = std::min(frames, m_ready.size() / 2);
        const float level = kLevel * (static_cast<float>(SoundParts::Music()) / 100); // Music volume
        for (size_t i = 0; i < count * 2; i++) {
            const long sum = samples[i] + std::lround(m_ready[i] * level);
            samples[i] = static_cast<int16_t>(std::clamp(sum, -32768l, 32767l));
        }
        m_ready.erase(m_ready.begin(), m_ready.begin() + static_cast<std::ptrdiff_t>(count * 2));
    }

    // For 6 and XX, whose sound comes in pieces of any length: `frames` samples more, with the song's time counted here
    void Add(neogecomp::Soundtrack &tap, int16_t *samples, size_t frames, uint32_t rate) {
        if (!m_on) {
            return;
        }
        for (size_t i = 0; i < frames * 2; i++) {
            if (m_taken >= m_piece.size()) {
                m_part += rate / kBoardFrames;
                const size_t length = static_cast<size_t>(m_part);
                m_part -= static_cast<double>(length);
                m_piece.assign(length * 2, 0);
                m_taken = 0;
                tap.Frame();
                Mix(tap.state, m_piece.data(), length, rate);
            }
            samples[i] = static_cast<int16_t>(std::clamp(samples[i] + m_piece[m_taken++], -32768, 32767));
        }
    }

private:
    static constexpr double kBoardFrames = 59.185606; // The Neo Geo's frames in a second, in which songs are counted
    static constexpr size_t kWaiting = 128;     // A few samples ahead: a frame's sound is not always equally long
    static constexpr float kLevel = 0.5f * 32767; // A record is mastered far louder than the board plays

    static void List(const std::filesystem::path &file, const std::string &songs) {
        const std::string text =
            "The game's songs. Put your own music in this folder and give a file the name of the song it replaces\n"
            "(the first column) or its number (the second), with .ogg, .mp3, .flac or .wav at the end. If no file has\n"
            "a song's name, everything in the folder plays one after another instead.\n\n" + songs;
        std::ifstream in(file, std::ios::binary);
        const std::string had{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        in.close();
        if (had != text) {
            std::ofstream(file, std::ios::binary) << text;
        }
    }

    // What the player made, at the file's rate, to the game's rate (a curve through four samples)
    void Take(uint32_t rate) {
        if (m_made.empty()) {
            return;
        }
        const int from = m_player.Rate();
        if (m_ready.empty() || from != m_from || rate != m_to) {
            m_from = from;
            m_to = rate;
            std::fill(std::begin(m_past), std::end(m_past), 0.0f);
            m_at = 0;
            m_ready.assign(kWaiting * 2, 0.0f);
        }
        const double waiting = static_cast<double>(m_ready.size() / 2);
        if (waiting > rate / 4.0) { // (after a stop: not later and later)
            m_ready.erase(m_ready.begin(), m_ready.end() - static_cast<std::ptrdiff_t>(kWaiting * 2));
        }
        // The two clocks differ by a hair, so it is read by a hair faster or slower
        const double step = static_cast<double>(from) / rate * (1 + std::clamp((waiting - kWaiting) / rate, -0.002, 0.002));
        for (size_t n = 0; n < m_made.size(); n += 2) {
            std::copy(m_past + 2, m_past + 8, m_past);
            m_past[6] = m_made[n];
            m_past[7] = m_made[n + 1];
            for (; m_at < 1; m_at += step) {
                const float t = static_cast<float>(m_at);
                for (int c = 0; c < 2; c++) {
                    const float a = m_past[c], b = m_past[2 + c], d = m_past[4 + c], e = m_past[6 + c];
                    m_ready.push_back(b + 0.5f * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a))));
                }
            }
            m_at -= 1;
        }
    }

    port::SoundtrackPlayer m_player;
    std::vector<float> m_made, m_ready;
    std::vector<int16_t> m_piece;
    size_t m_taken = 0;
    double m_part = 0;
    float m_past[8] = {};
    double m_at = 0;
    int m_choice = -1, m_from = 0;
    uint32_t m_to = 0;
    bool m_on = false;
};
} // namespace slug
