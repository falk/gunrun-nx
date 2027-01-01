// The sound while the game is fast forwarded or run backwards, for all the games that make it themselves: short pieces of
// what the game made, at their normal pitch, joined with short fades; what lies between them is left out. Backwards the
// same is done with the kept sound, turned round. Nothing here reaches the game. All sound is 16 bits, two channels.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

#define SLUG_FAST_SPEED "Fast forward speed"
#define SLUG_FAST_SPEED_WORDS                                                                                          \
    "How fast the game runs while you hold fast forward. If your computer can't keep up, it goes as fast as it can. "  \
    "Only matters if Fast forward is on."
#define SLUG_FAST_SOUND "Sound while fast forwarding"
#define SLUG_FAST_SOUND_BACK "Sound in fast forward and rewind"
#define SLUG_FAST_SOUND_WORDS                                                                                          \
    "Keeps the sound on while you hold fast forward. You hear short pieces of it at their normal pitch."
#define SLUG_FAST_SOUND_BACK_WORDS                                                                                     \
    "Keeps the sound on while you hold fast forward or rewind. You hear short pieces of it at their normal pitch, "    \
    "and backwards while you rewind."

namespace slugsound {
enum class Now { Plays, Fast, Back, Still }; // Still: no frame is run (a countdown, the menu)

class FastSound {
public:
    // A pass of the game's loop, once the frame is run. io: the frame's sound (count samples a channel; 0 if none was
    // run), then what is to be heard; room: how much fits. frame: the board's frames so far. keep: rewind is on, so its
    // sound is kept. waiting: how much the device still has, -1 without one. level: how much it should have.
    // times: how fast it goes (only used without a device)
    size_t Step(bool on, Now now, bool ran, uint64_t frame, bool keep, int16_t *io, size_t count, size_t room,
        uint32_t rate, long waiting, size_t level, int times) {
        if (!on) {
            if (m_used) *this = FastSound();
            return count;
        }
        m_used = true;
        if (rate != m_rate) {
            *this = FastSound();
            m_used = true;
            m_rate = rate;
        }
        if (!keep) m_past.clear();
        if (ran && keep) Remember(frame, io, count);
        if (now == Now::Plays || now == Now::Still) {
            size_t give = now == Now::Plays ? count : 0;
            if (m_state == State::Pieces)
                give = now == Now::Plays ? Leave(io, count) : End(io, room);
            else if (m_state == State::Quiet && give)
                for (size_t i = 0; i < give * 2; i++) io[i] = Part(io[i], Rise(i / 2, std::min(give, Fade())));
            if (now == Now::Still) m_state = m_state == State::Usual ? State::Usual : State::Quiet;
            if (now == Now::Plays && give) m_state = State::Usual;
            return give;
        }
        // (from fast to back or the other way it goes on as it is: the sound turns round at the same place)
        if (m_state != State::Pieces) Begin(m_state == State::Usual);
        m_state = State::Pieces;
        if (now == Now::Fast)
            m_made.insert(m_made.end(), io, io + count * 2);
        else
            Back(frame);
        size_t want = 0;
        bool must = true;
        if (waiting >= 0) {
            want = level > static_cast<size_t>(waiting) ? level - static_cast<size_t>(waiting) : 0;
            must = static_cast<size_t>(waiting) < level / 4;
        } else {
            m_owed += now == Now::Fast ? static_cast<double>(count) / std::max(1, times) : rate / 59.185606;
            want = static_cast<size_t>(m_owed);
            m_owed -= static_cast<double>(want);
        }
        return Give(io, std::min(want, room), must);
    }

    bool Used() const { return m_used; }
    bool Busy() const { return m_state != State::Usual; } // It has a say in what is heard next

    // The game is another one now (a save, a reset): what was kept is not its past
    void Lost() { m_past.clear(); }

    size_t Bytes() const { // What rewind's sound takes now
        size_t all = 0;
        for (const auto &one : m_past) all += one.second.capacity() * 2;
        return all;
    }

private:
    enum class State { Usual, Pieces, Quiet };

    size_t Fade() const { return m_rate * 12 / 1000; }   // a join
    size_t Piece() const { return m_rate * 80 / 1000; }  // what is played between two joins
    size_t Look() const { return m_rate * 6 / 1000; }    // how far to each side the best place for a join is looked for
    size_t Behind() const { return m_rate * 58 / 1000; } // how far behind the game a piece begins: rewind's sound comes
                                                         // every other frame

    static double Rise(size_t i, size_t of) { return i >= of ? 1.0 : (static_cast<double>(i) + 0.5) / of; }
    static int16_t Part(double v, double by) { return static_cast<int16_t>(std::lround(v * by)); }

    void Remember(uint64_t frame, const int16_t *io, size_t count) {
        constexpr size_t kMost = 5400; // As far as rewind goes: a minute and a half
        if (!m_past.empty() && m_past.back().first + 1 != frame) m_past.clear();
        std::vector<int16_t> own;
        if (m_past.size() >= kMost) {
            own = std::move(m_past.front().second);
            m_past.pop_front();
        }
        own.assign(io, io + count * 2);
        m_past.emplace_back(frame, std::move(own));
    }

    // The game went back to where `frame` frames were run: the sound since then, turned round
    void Back(uint64_t frame) {
        while (!m_past.empty() && m_past.back().first > frame) {
            const std::vector<int16_t> &one = m_past.back().second;
            for (size_t i = one.size() / 2; i-- > 0;) m_made.insert(m_made.end(), {one[i * 2], one[i * 2 + 1]});
            m_past.pop_back();
        }
    }

    void Begin(bool goesOn) { // goesOn: right after the usual sound, which the first piece follows on
        m_made.clear();
        m_at = m_next = m_joined = m_played = 0;
        m_joining = false;
        m_loud = goesOn ? 1 : 0;
        m_owed = 0;
    }

    size_t Made() const { return m_made.size() / 2; }

    // Where the next piece begins: near the newest sound, where it is most like what would have come
    bool Place() {
        const size_t fade = Fade(), look = Look();
        if (Made() < Behind() || Made() - Behind() < m_at + fade + look) return false; // Nothing to leave out yet
        const size_t middle = Made() - Behind();
        double best = -2;
        m_next = middle;
        for (size_t from = middle - look; from <= middle + look; from += 4) {
            double both = 0, a = 1, b = 1;
            for (size_t i = 0; i < fade; i += 4) {
                const double x = m_made[(m_at + i) * 2] + m_made[(m_at + i) * 2 + 1],
                             y = m_made[(from + i) * 2] + m_made[(from + i) * 2 + 1];
                both += x * y, a += x * x, b += y * y;
            }
            const double like = both / std::sqrt(a * b);
            if (like > best) best = like, m_next = from;
        }
        return true;
    }

    size_t Give(int16_t *to, size_t count, bool must) {
        const size_t fade = Fade();
        if (!must) { // The end of what there is stays for the next join
            const size_t left = Made() - std::min(Made(), m_joining ? m_next : m_at);
            count = std::min(count, left > fade ? left - fade : 0);
        }
        for (size_t i = 0; i < count; i++) {
            if (!m_joining && m_played >= Piece()) {
                if (Place())
                    m_joining = true, m_joined = 0;
                else
                    m_played = Piece() / 2;
            }
            const size_t first = m_joining ? m_next : m_at, left = Made() - std::min(Made(), first);
            // Quieter towards the end of what there is, so that it never breaks off
            m_loud = std::min({m_loud + 1.0 / fade, 1.0, static_cast<double>(left) / fade});
            for (int side = 0; side < 2; side++) {
                double v = left ? m_made[first * 2 + side] : 0;
                if (m_joining) {
                    const double w = Rise(m_joined, fade);
                    v = v * w + m_made[m_at * 2 + side] * (1 - w);
                }
                to[i * 2 + side] = Part(v, m_loud);
            }
            if (!left) continue;
            m_played++;
            if (!m_joining) {
                m_at++;
            } else {
                m_at++, m_next++;
                if (++m_joined == fade) m_at = m_next, m_joining = false, m_played = 0;
            }
        }
        Forget();
        return count;
    }

    void Forget() { // What was played, and what never will be
        if (m_at > m_rate / 4) {
            const size_t gone = m_at;
            m_made.erase(m_made.begin(), m_made.begin() + static_cast<std::ptrdiff_t>(gone * 2));
            m_at -= gone;
            m_next -= std::min(m_next, gone);
        }
        const size_t most = m_rate * 2, stay = m_rate / 4;
        if (!m_joining && Made() > m_at + most) { // Nobody takes it: the device stands still
            const auto from = m_made.begin() + static_cast<std::ptrdiff_t>((m_at + stay) * 2);
            m_made.erase(from, m_made.end() - static_cast<std::ptrdiff_t>(stay * 2));
            m_played = Piece();
        }
    }

    // The usual sound again: from the pieces' own into the frame's
    size_t Leave(int16_t *io, size_t count) {
        const size_t fade = std::min(count, Fade());
        m_tail.resize(fade * 2);
        Give(m_tail.data(), fade, true);
        for (size_t i = 0; i < fade * 2; i++) {
            const double w = Rise(i / 2, fade);
            io[i] = static_cast<int16_t>(std::lround(io[i] * w + m_tail[i] * (1 - w)));
        }
        return count;
    }

    size_t End(int16_t *io, size_t room) { // Silence follows
        const size_t fade = std::min(room, Fade());
        Give(io, fade, true);
        for (size_t i = 0; i < fade * 2; i++) io[i] = Part(io[i], 1 - Rise(i / 2, fade));
        return fade;
    }

    uint32_t m_rate = 0;
    State m_state = State::Usual;
    bool m_used = false, m_joining = false;
    std::vector<int16_t> m_made, m_tail;                // what the game made since it goes fast or back
    size_t m_at = 0, m_next = 0, m_joined = 0, m_played = 0; // in samples: here, the next piece, how far each has come
    double m_loud = 1, m_owed = 0;
    std::deque<std::pair<uint64_t, std::vector<int16_t>>> m_past; // each frame's number and sound
};
} // namespace slugsound
