// Music volume and Effects volume (slug_qol.h) in 1, 2, 2 Turbo, X, 3, 4 and 5. Music and effects come out of the same
// sound chip, but its 14 channels each play one or the other at any time, and the game's sound program notes in its RAM
// which. This reads that as a note begins, and the chip then plays each channel at its own level (ymfm_opn.cpp's
// set_levels). Nothing is written to the RAM or to a save, and with both at 100% the chip works as it always did.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace slug {
class SoundParts {
public:
    // In percent, as set in the menu (6 and XX have their own, and leave these at 100)
    static int &Music() {
        static int level = 100;
        return level;
    }
    static int &Effects() {
        static int level = 100;
        return level;
    }

    // The game's sound program. 1, 2, 2 Turbo, X and 3 have Nazca's: a record in RAM for each channel begins with the
    // address of the track it plays, and 14 tracks are for music, the 8 after them for effects. 4 and 5 have SNK's
    void Program(const uint8_t *m1, size_t size) {
        m_records.clear();
        m_effects = 0;
        m_snk = false;
        for (size_t i = 0; i + 8 <= size && i < 0x8000; i++) {
            const uint8_t *p = m1 + i;
            const uint16_t at = static_cast<uint16_t>(p[2] | p[3] << 8);
            if (at < 0xF800) {
                continue;
            }
            if (p[0] == 0xDD && p[1] == 0x21 && p[4] == 0xFD && p[5] == 0x2A && p[6] == p[2] && p[7] == p[3]) {
                // ld ix,record; ld iy,(record): in the order the channels are gone through
                if (m_records.empty() || at > m_records.back()) {
                    m_records.push_back(at);
                }
            } else if (p[0] == 0xFD && p[1] == 0x21 && p[4] == 0x06 && p[5] == 8) {
                m_effects = at; // ld iy,the effects' tracks; ld b,8
            }
        }
        if (m_records.size() != kChannels || !m_effects) {
            m_records.clear();
            // ld ix,F9E0: the notes on which of ADPCM-A 4 to 6 an effect has
            m_snk = size > 0x3D5 && m1[0x3D1] == 0xDD && m1[0x3D2] == 0x21 && m1[0x3D3] == 0xE0 && m1[0x3D4] == 0xF9;
        }
    }

    // The sound program writes to the chip. ram: the Z80's 2 KB
    void Write(unsigned port, uint8_t value, const uint8_t *ram) {
        const unsigned part = port >> 1 & 1;
        if (!(port & 1)) {
            m_address[part] = value;
            return;
        }
        const uint8_t address = m_address[part];
        if (part == 1) {
            if (address == 0 && !(value & 0x80)) {
                for (int i = 0; i < 6; i++) {
                    if (value >> i & 1) {
                        Look(kAdpcmA + i, ram);
                    }
                }
            }
        } else if (address == 0x28) {
            if (value & 0xF0) {
                Look((value & 3) - 1 + (value & 4 ? 2 : 0), ram);
            }
        } else if (address == 0x10) {
            if (value & 0x80) {
                Look(kAdpcmB, ram);
            }
        } else if (address < 6) {
            Look(kSsg + address / 2, ram);
        } else if (address >= 8 && address <= 10) {
            Look(kSsg + address - 8, ram);
        }
    }

    // Another moment of the game was loaded
    void Loaded(const uint8_t *ram) {
        for (int channel = 0; channel < kChannels; channel++) {
            Look(channel, ram);
        }
    }

    // For the chip: each channel's level in 1/256, FM 1 to 4, ADPCM-A 1 to 6, ADPCM-B, SSG A to C. Null: all at 100%
    const int32_t *Levels() {
        const int music = Music(), effects = Effects();
        if ((music == 100 && effects == 100) || (m_records.empty() && !m_snk)) {
            return nullptr;
        }
        for (int channel = 0; channel < kChannels; channel++) {
            m_levels[channel] = (m_music[channel] ? music : effects) * 256 / 100;
        }
        return m_levels;
    }

private:
    enum { kAdpcmA = 4, kAdpcmB = 10, kSsg = 11, kChannels = 14 };

    void Look(int channel, const uint8_t *ram) {
        if (channel < 0 || channel >= kChannels) {
            return;
        }
        if (m_snk) {
            // Effects have the SSG, and ADPCM-A 4 to 6 and ADPCM-B while they are noted down there. (On ADPCM-B, bit 1
            // is for the pieces of music that 5 asks for like an effect)
            m_music[channel] = channel < kAdpcmA + 3 ? true
                : channel < kAdpcmB                  ? ram[0x1E0 + 5 * (channel - kAdpcmA - 3)] == 0
                : channel == kAdpcmB                 ? !(ram[0x219] & 1)
                                                     : false;
        } else if (!m_records.empty()) {
            // The records are in another order: SSG, FM, ADPCM-A, ADPCM-B
            const unsigned at = m_records[static_cast<size_t>(channel >= kSsg ? channel - kSsg : channel + 3)] & 0x7FF;
            const unsigned track = ram[at] | ram[(at + 1) & 0x7FF] << 8;
            if (track >= 0xF800) { // (else it has none, and what is still heard is what it had)
                m_music[channel] = track < m_effects;
            }
        }
    }

    std::vector<uint16_t> m_records;
    uint16_t m_effects = 0;
    bool m_snk = false;
    uint8_t m_address[2] = {};
    bool m_music[kChannels] = {};
    int32_t m_levels[kChannels] = {};
};
} // namespace slug
