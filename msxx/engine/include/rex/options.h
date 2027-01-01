// Player options shared by the runtime and the game's own code. All start as "as before".
// (Defined once, in the runtime: xboxkrnl_video.cpp. The program and the runtime are two files.)
#pragma once
#include <atomic>
#include <cstdint>

namespace rex::options {
extern std::atomic<bool> away;     // the player is in another window
extern std::atomic<bool> held;     // the game stands still: no sound blocks are taken either
extern std::atomic<bool> closing;
extern std::atomic<bool> scene;    // the picture shown is the game's scene (its own pixels three times as large)
extern std::atomic<bool> pad_a;    // pad 0 holds A (the title, on the way straight to the character select)
extern std::atomic<int> device;   // what player 1 used last: 0 the keyboard, a pad with the marks of 1 Xbox, 2 PlayStation, 3 Nintendo, 4 another
extern std::atomic<int> pads_off;  // bit n: the game gets no buttons of pad n (the menus still do)
// Every block that goes to the speakers, before volume and filters: 256 x 2 samples, or null for silence
extern std::atomic<void (*)(const void* stream, const float* pcm)> on_sound;
// Music added to such a block, before all of it: 256 samples left, then 256 right, or null
extern std::atomic<const float* (*)(const void* stream)> on_music;
extern std::atomic<void (*)(uint32_t user, void* gamepad)> on_pad;  // what a pad says (X_INPUT_GAMEPAD), before the keyboard is mixed in
extern std::atomic<uint16_t (*)(uint32_t user, uint16_t buttons)> on_keys;  // a pad's buttons, on the way to key strokes
extern std::atomic<void (*)()> on_swap;  // called on the game's thread before each picture is shown
#ifdef __ANDROID__
// A finger on the picture, on the window's thread: 0 down, 1 moves, 2 up; x and y from 0 to 1
extern std::atomic<void (*)(int what, long long finger, float x, float y)> on_finger;
#endif
}  // namespace rex::options
