// SPDX-License-Identifier: GPL-3.0-only
// The part of slug-crt that touches the screen (crt_switchres.cpp). The checks of it use a stand-in instead.
#pragma once
#include <string>
#include <vector>

namespace crt {

struct Screen {
    std::string name; // As Windows or X11 calls it
    int x, y, width, height;
    bool main;
};

// A mode as the driver has it, not as it was asked for
struct Mode {
    int width, height;
    double lines_rate, rate; // Lines and pictures a second, in Hz
    bool interlaced, doubled;
    bool made; // Its timings come from Switchres. Never use one where only the system knows them.
};

// The connected screens, the main one first. Empty, with a sentence in `why`, if this computer can't do it at all.
std::vector<Screen> Screens(std::string &why);
// Can this screen get modes of our own? If not, says why.
bool Open(const Screen &screen, const char *preset, bool interlaced, std::string &why);
// Has the driver learn a mode, and tells what it then is. Nothing changes on the screen.
bool Plan(int width, int height, double rate, bool interlaced, Mode &mode);
// Switches the screen to the planned mode and tells where the screen is then.
bool Show(Screen &now);
// The desktop's own mode comes back, and the driver forgets ours. Harmless when there is nothing to undo.
void Close();

} // namespace crt
