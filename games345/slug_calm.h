// Screen flashes Off (shared/slug_flash.h) in 3, 4 and 5: while a line is shown, the chip holds the colours it is to be
// drawn with, and gets its own back after it. The game never sees them.
#pragma once
#include "../shared/slug_flash.h"
#include <cstring>
#include <utility>

namespace slugcalm {
inline bool off = false;              // The player's choice: no flashes
inline slug_flash flash{};            // For how long now
inline const uint16_t *now = nullptr; // This picture's colours, or null: the game's own

inline void Drop() { flash.age = 0; } // The game is somewhere else now

// first: the game's own picture begins with this line (60fps draws the picture between with the same colours)
template <class State, class Writes> class Line {
public:
    Line(State &state, Writes &writes, bool first) : m_state(state), m_writes(writes) {
        uint16_t *pens = state.palette[state.paletteBank];
        if (first) {
            if (!off) Drop();
            now = off ? slug_flash_step(&flash, pens, state.palette[!state.paletteBank]) : nullptr;
        }
        if (!now) return;
        m_pens = pens;
        std::memcpy(m_own, pens, sizeof m_own);
        std::memcpy(pens, now, sizeof m_own);
        std::swap(m_none, writes);
    }

    ~Line() {
        if (!m_pens) return;
        std::memcpy(m_pens, m_own, sizeof m_own);
        std::swap(m_none, m_writes);
    }

    Line(const Line &) = delete;
    Line &operator=(const Line &) = delete;

private:
    State &m_state;
    Writes &m_writes, m_none;
    uint16_t *m_pens = nullptr, m_own[SLUG_FLASH_PENS];
};
} // namespace slugcalm
