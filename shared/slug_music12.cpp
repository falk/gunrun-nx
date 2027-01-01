#include "slug_music12.h"
#include "slug_music.h"
#include "slug_qol12.h"
#include "training/nc/runtime/game.h"
#include <cstring>

using neogecomp::Soundtrack;

namespace {
Soundtrack tap;
slug::Music player;
uint64_t frames;
static_assert(sizeof slug_music.playing == sizeof(Soundtrack::State));

void Take() { std::memcpy(&tap.state, slug_music.playing, sizeof tap.state); }
void Keep() { std::memcpy(slug_music.playing, &tap.state, sizeof tap.state); }

// Before the first song too: that one may be asked for in the frames run unseen as the game starts
void Follow() { player.Follow(tap, qol_music(), qol_music_folder()); }
} // namespace

extern "C" {
void slug_music_board(const uint8_t *m1, size_t size) {
    tap.FindMusic({m1, m1 + size}, neogecomp::ThisGame().soundtrack);
}

void slug_music_reset(void) {
    tap.Reset();
    slug_music = {};
    Keep();
}

uint8_t slug_music_command(uint8_t command) {
    Take();
    Follow();
    slug_music.asked = command;
    slug_music.sent = tap.Request(command, frames);
    Keep();
    return slug_music.sent;
}

uint8_t slug_music_reply(uint8_t reply) {
    if (slug_music.sent == slug_music.asked) return reply;
    if (reply == slug_music.sent) return slug_music.asked;
    if (reply == static_cast<uint8_t>(slug_music.sent | 0x80)) return static_cast<uint8_t>(slug_music.asked | 0x80);
    return reply;
}

void slug_music_frame(void) {
    frames++;
    Take();
    tap.Frame();
    Keep();
}

int slug_music_save(FILE *f) {
    Take();
    if (tap.state.song < 0) return 0;
    return fwrite("SLUGMUS1", 8, 1, f) == 1 && fwrite(&slug_music, sizeof slug_music, 1, f) == 1 ? 0 : -1;
}

int slug_music_load(FILE *f, char marker[8]) {
    slug_music_reset();
    if (std::memcmp(marker, "SLUGMUS1", 8)) return 0;
    return fread(&slug_music, sizeof slug_music, 1, f) == 1 && fread(marker, 8, 1, f) == 1 ? 0 : -1;
}

void slug_music_mix(int16_t *samples, size_t count, unsigned rate) {
    Take();
    Follow();
    Keep();
    player.Mix(tap.state, samples, count, rate);
}
}
