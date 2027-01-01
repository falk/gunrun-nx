/* neogecomp's facts of Metal Slug 1, 2 and X (stage and checkpoint starts, cheats) on the players' own board. */
#pragma once
#include <neogeorecomp/neogeo.h>
#include <settings.h>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace slugnc {
void Features(std::vector<recomp::FeatureInfo> &list); // What the menu gets of them, with 3/4/5's words
void Chosen(int (*value)(const char *name));           // Where their values are read
bool Active();                                         // One of them is on (or was, until the frame before)
void PowerOn();                                        // The board is made anew
bool Begins();                                         // ... for Begin at the mission: no usual start-up
// The menu's Begin at the mission (then PowerOn); or this one, at its first point
void BeginNow(int mission = 0, int point = 0);
void BeginAttack(int kind); // The same, for a run of this kind (slug_attack.h)
bool Command(size_t i, const char *&page, const char *&title, const char *&description); // Their rows in the menu
// At the soldier select of a mission begun, or between it and the mission
bool Picking();
int Unseen(ng_input_t *in); // 1: the next frame is run unseen, with these controls
void Before();              // Before a frame of the game
// The board ran a frame; counted: the tools' own after it too
void Ran(bool counted = true);
constexpr size_t kKept = 65 * 4;
void Keep(uint8_t *to); // The tools' own words, for rewind and saves
void Put(const uint8_t *from);
void MakersKeys(ng_input_t *in); // The presses that open the makers' menu (slug_debug.h), after OpenMakers
bool MakersMenu();                // This game has one
void OpenMakers();

// In the overlay's dots (`scale` to one of the picture's), as port::Hud::Mark takes them
struct Box {
    int x0, y0, x1, y1;
    uint32_t fill, edge;
};

// The hit boxes of the picture on show (none: the tool is off)
void Boxes(std::vector<Box> &out, int scale);
void Loaded(); // A save was loaded (after Put, if it had the words)
} // namespace slugnc
