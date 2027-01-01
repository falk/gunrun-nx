// From neogeorecomp by sp00nznet and Danilo P. da Silva's version of it (MIT). Modified by deaconblue5 for GunRun, December 2026.
/*
 * ym2610.cpp — YM2610 sound synthesis, through ymfm (ext/ymfm, BSD-3).
 *
 * audio.c keeps modelling the timers, status and IRQ the sound driver
 * syncs to; this file only turns register writes into samples. FM and
 * ADPCM-A/B come out in stereo, the SSG in mono, mixed here. ADPCM
 * samples are read from the V ROMs, which on the Neo Geo serve both
 * ADPCM-A and ADPCM-B.
 */
#include "../shared/slug_parts.h"
#include "ymfm_opn.h"
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

namespace {

class neogeo_ym : public ymfm::ymfm_interface {
public:
    neogeo_ym() : chip(*this) {}

    uint8_t ymfm_external_read(ymfm::access_class type, uint32_t address) override {
        if (type != ymfm::ACCESS_ADPCM_A && type != ymfm::ACCESS_ADPCM_B) return 0;
        for (int i = 0; i < nvrom; i++) {
            if (address < vsize[i]) return vrom[i][address];
            address -= (uint32_t)vsize[i];
        }
        return 0;
    }

    ymfm::ym2610 chip;
    const uint8_t *vrom[8] = {};
    size_t vsize[8] = {};
    int nvrom = 0;
};

neogeo_ym *s_chip;
slug::SoundParts s_parts; // Music volume and Effects volume
const uint8_t *s_ram;     // The Z80's

}

extern "C" {

void ym2610_init(const uint8_t *const *vroms, const size_t *sizes, int n) {
    if (!s_chip) s_chip = new neogeo_ym();
    s_chip->nvrom = n > 8 ? 8 : n;
    for (int i = 0; i < s_chip->nvrom; i++) { s_chip->vrom[i] = vroms[i]; s_chip->vsize[i] = sizes[i]; }
    s_chip->chip.set_fidelity(ymfm::OPN_FIDELITY_MED);
    s_chip->chip.reset();
}

// The game's sound program and the RAM it works in
void ym2610_program(const uint8_t *m1, size_t size, const uint8_t *ram) {
    s_parts.Program(m1, size);
    s_ram = ram;
}

// Preserve ADPCM end flags and playback progress along with the synthesis state. Compare the byte count with this YMFM
// revision before loading any chip data.
int ym2610_snapshot(FILE *file, int saving) {
    if (!s_chip) return -1;
    std::vector<uint8_t> data;
    ymfm::ymfm_saved_state size_probe(data, true);
    s_chip->chip.save_restore(size_probe);
    uint32_t length = static_cast<uint32_t>(data.size());
    if (saving) {
        return fwrite(&length, sizeof(length), 1, file) == 1 && fwrite(data.data(), 1, length, file) == length ? 0 : -1;
    }
    uint32_t stored;
    if (fread(&stored, sizeof(stored), 1, file) != 1 || stored != length ||
        fread(data.data(), 1, length, file) != length)
        return -1;
    ymfm::ymfm_saved_state restore(data, false);
    s_chip->chip.save_restore(restore);
    s_parts.Loaded(s_ram);
    return 0;
}

void ym2610_reset(void) {
    if (s_chip) s_chip->chip.reset();
}

void ym2610_write(int port, uint8_t v) {
    if (!s_chip) return;
    s_chip->chip.write((uint32_t)port, v);
    s_parts.Write((unsigned)port, v, s_ram);
}

/* The ADPCM end flags (port 2 reads status 1). */
uint8_t ym2610_read(int port) {
    return s_chip ? s_chip->chip.read((uint32_t)port) : 0;
}

/* `n` stereo samples at the chip's rate (8 MHz / 144). */
void ym2610_generate(int16_t *out, size_t n) {
    ymfm::ym2610::output_data o;
    if (s_chip) s_chip->chip.set_levels(s_parts.Levels());
    for (size_t i = 0; i < n; i++) {
        int32_t l = 0, r = 0;
        if (s_chip) {
            s_chip->chip.generate(&o);
            l = o.data[0] + o.data[2];
            r = o.data[1] + o.data[2];
        }
        out[i * 2] = (int16_t)(l < -32768 ? -32768 : l > 32767 ? 32767 : l);
        out[i * 2 + 1] = (int16_t)(r < -32768 ? -32768 : r > 32767 ? 32767 : r);
    }
}

}

// The whole chip in memory. Returns its size. Kept in `to`, or put back from `from`.
extern "C" int slug_sound_state(uint8_t *to, const uint8_t *from, unsigned size) {
    static std::vector<uint8_t> data;
    if (!s_chip) return 0;
    if (from) {
        data.assign(from, from + size);
        ymfm::ymfm_saved_state put(data, false);
        s_chip->chip.save_restore(put);
        s_parts.Loaded(s_ram);
        return static_cast<int>(size);
    }
    data.clear();
    ymfm::ymfm_saved_state keep(data, true);
    s_chip->chip.save_restore(keep);
    if (to && data.size() == size)
        for (unsigned i = 0; i < size; i++) to[i] = data[i];
    return static_cast<int>(data.size());
}
