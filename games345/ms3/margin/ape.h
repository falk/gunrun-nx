#pragma once
// Mission 2's ape with the gun, a slip in the cartridge. Its firing state (05C87C) loads D0 with 0x100, and where it may not
// fire puts its action's number into D0's low byte only (05C8BA) and jumps through the table at 05C63C with the whole word.
// The search for a target clears the high byte on the way, but once the boss is beaten there is no search: the jump goes 0x400
// too far, and for some actions the game restarts. The two other places with this jump (05C690, 05C836) clear D0 first.
// Called at 05C8BA by the translated code (calls.py) and by the interpreter (m68k.cpp)
namespace ape {
template <class Cpu> inline void clear(Cpu &c) {
    c.d[0] &= 0xffff00ff;
}
} // namespace ape
