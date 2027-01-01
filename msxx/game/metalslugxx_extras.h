// The other games' extras on top of the game: what stands over the picture while playing (FPS counter, input lag, the buttons held,
// the countdown after the menu), hit boxes by kind, the vehicle's armor, Fast forward and Frame advance.
#pragma once
#include <cstdint>
#include <memory>
#include <rex/ui/imgui_dialog.h>

namespace metalslugxx {
void ExtrasSwap(uint32_t swaps);      // every picture
void ExtrasRead();                    // the game reads the buttons for a step
bool FastForward();                   // held now
bool Advancing();
#ifdef __ANDROID__
void TellTools(bool fast, bool stopped);  // (metalslugxx_menu.cpp)
void TellAddBorder();
#endif
void StartAdvance();                  // Frame advance: the game stands still, O one picture more, P goes on
bool AdvanceHolds(bool& one);         // true: it stands still; one: a picture more now
void StartCountdown(int seconds);     // the menu was closed
bool CountdownHolds();
std::unique_ptr<rex::ui::ImGuiDialog> MakeOverlay(rex::ui::ImGuiDrawer* drawer);  // null: nothing to show
}  // namespace metalslugxx
