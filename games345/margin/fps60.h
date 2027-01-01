// 60fps for 4 and 5 (from 3's, fps60/three): what the game's own drawing keeps for the second copy of it
// (shared60.cpp), and the calls.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#if __has_include("../../shared/slug_either.h") // There with the input lag options, lag/
#include "../../shared/slug_either.h"
#define FPS60_LAG
#endif
namespace fps60 {
extern int on; // 0 off, 1 tests, 2 as played

struct Place {
    void *at;
    size_t size;
};

// An object (a6) puts a drawing into the list (09AA64, 00CDFC)
void made(uint32_t entry, uint32_t obj, uint32_t d0, uint32_t d7);
// The column preclip::observe has just kept is of this drawing (a2)
void tag(uint64_t total, uint32_t entry);
// The same for one too far out for it
void out(uint64_t total, uint32_t entry, uint64_t frame, bool down, bool flipped, int slot, int x, int y, int h,
    unsigned attr, const uint8_t *data);
void reg(int line, uint32_t address, uint16_t value, int pixel); // A write to the video's registers
void pal(int line, uint32_t address, uint16_t value, uint16_t mask, int pixel);
// The work memory as the scenery is worked out from it
void ram(const uint8_t *ram);
void line(int line, const void *state, uint64_t total, bool begin); // A line begins / is about to be shown
void begin(const void *board, const void *state, size_t size, uint64_t frame);
// The things the game has deleted that are still shown (leavers.inc), as they are before the first line
void left(const std::vector<uint8_t> &things);
void end(const uint32_t *picture);
void lost();                                                           // Another place in the game: begin anew
const std::vector<uint32_t> *shown(const std::vector<uint32_t> &real); // What is shown for the game's (wide) picture
// The picture to show for this frame, however often it is asked
void compose(uint64_t frame, const uint32_t *picture, std::vector<uint32_t> &wide);
void set(bool on);
// The game stands still (stopped, a frame on at a time, the menu): its newest picture is shown
void still(bool);
// The picture shown for this frame: 0 its own, 1 the one before it, 2 the one halfway from that (the hit boxes over it)
int behind(uint64_t frame);
bool get();
// Is an input lag option on (run ahead, early frame, one frame less)? Asked before a halfway picture is made and before
// a picture is shown one later: if it is, neither is done. (The menu turns the one off when the other goes on; this is
// only the safety net: launcher/shared/slug_either.h.)
#ifdef FPS60_LAG
inline bool lagOption() { return slug::lagOptionOn; }
#else
inline bool lagOption() { return false; }
#endif
void hash(const uint32_t *picture); // tests
} // namespace fps60
