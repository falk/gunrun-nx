// Metal Slug 6, 60fps: the game makes 30 steps a second; between two of them the last drawing list is drawn once more with everything that
// moved evenly put half its way back. Drawing only: the game's memory, time and sound are never touched. Filled by ms6_half.inc, used by gles.cpp
#pragma once
#include <cstdint>
#include <unordered_map>
struct Ms6Shift { float dx, dy; };
struct Ms6Half
{
	bool on = false;	// the switch
	bool ok = false;	// the list being drawn has a halfway picture
	int force = 0;		// tests: 1 = redraw without moving anything
	std::unordered_map<uint64_t, Ms6Shift> at;	// corner (x, y, z as sent to the graphics chip) -> how far it moved on the screen in this step
	void (*show)() = nullptr;	// the halfway picture is in the frontend's picture buffer now
	int found = 0, moved = 0, corners = 0;
	static uint64_t key(float x, float y, float z)
	{
		uint32_t a, b, c;
		__builtin_memcpy(&a, &x, 4); __builtin_memcpy(&b, &y, 4); __builtin_memcpy(&c, &z, 4);
		uint64_t h = (a * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)b << 32 | c);
		return (h ^ h >> 29) * 0xBF58476D1CE4E5B9ull;
	}
};
extern Ms6Half ms6half;
