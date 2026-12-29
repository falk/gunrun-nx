#pragma once

#include "gunrun_state.hpp"

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/focus_state.hpp>

#include <functional>
#include <string>
#include <vector>

namespace gunrun_nx {

// The whole UI: the list of games, the pause menu, and nothing but the game while it runs (GamePicture draws that)
class GunRunScreen final : public arisa::composition::Component {
 public:
  explicit GunRunScreen(GunRunController& controller) noexcept
      : controller_(controller) {}

  auto operator==(const GunRunScreen& other) const -> bool {
    return &controller_.get() == &other.controller_.get();
  }

  auto body(arisa::composition::Context& context) const
      -> arisa::composition::Element override;

 private:
  class GameInfo;

  static constexpr arisa::composition::FocusState<int> game_focus{
      "gunrun-game"};
  static constexpr arisa::composition::FocusState<bool> resume_focus{
      "gunrun-resume"};

  auto launcher(arisa::composition::Context& context) const
      -> arisa::composition::Element;
  auto loading() const -> arisa::composition::Element;
  auto pause_menu(arisa::composition::Context& context) const
      -> arisa::composition::Element;
  auto picture_settings() const -> std::vector<arisa::composition::Element>;

  std::reference_wrapper<GunRunController> controller_;
};

// Over the running game: the frame rate when asked for, and short messages
class GunRunScreen::GameInfo final : public arisa::composition::Component {
 public:
  explicit GameInfo(const GunRunController& controller) noexcept
      : controller_(controller) {}

  auto operator==(const GameInfo& other) const -> bool {
    return &controller_.get() == &other.controller_.get();
  }

  auto body(arisa::composition::Context& context) const
      -> arisa::composition::Element override;

 private:
  std::reference_wrapper<const GunRunController> controller_;
};

} // namespace gunrun_nx
