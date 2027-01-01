#include "gunrun_screen.hpp"

#include <arisa/components/button.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/control_size.hpp>
#include <arisa/components/group.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/scroll_view.hpp>
#include <arisa/components/spacer.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/components/zstack.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/composition/length.hpp>
#include <arisa/composition/overlay_layer.hpp>
#include <arisa/controls/closed_range.hpp>
#include <arisa/controls/picker.hpp>
#include <arisa/controls/picker_style.hpp>
#include <arisa/controls/progress_view.hpp>
#include <arisa/controls/slider.hpp>
#include <arisa/controls/toggle.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <format>
#include <string>
#include <utility>
#include <vector>

namespace gunrun_nx {

using namespace arisa;
using composition::Element;

namespace {

constexpr theme::Colour kBackdrop{0.06F, 0.08F, 0.11F, 1.0F};
constexpr theme::Colour kPanel{0.10F, 0.12F, 0.16F, 0.97F};

auto leading(theme::Space spacing) -> components::VStackOptions {
  return {.alignment = components::HorizontalAlignment::leading,
          .spacing = spacing};
}

auto quiet(std::string text) -> Element {
  return components::Text(std::move(text))
      .font(theme::Font::footnote)
      .foreground_style(theme::ColourRole::text_secondary);
}

auto toggle(std::string title, bool on, std::move_only_function<void(bool) const> set)
    -> Element {
  return Element{controls::Toggle(
      std::move(title),
      composition::Binding<bool>{[on] { return on; }, std::move(set)})};
}

template <class T>
auto choice(std::string title, T now, std::move_only_function<void(T) const> set,
            std::vector<std::pair<std::string, T>> values) -> Element {
  return components::VStack(
      leading(theme::space::xs), quiet(title),
      controls::Picker(
          std::move(title),
          composition::Binding<T>{[now] { return now; }, std::move(set)},
          [values = std::move(values)] {
            std::vector<Element> tags;
            tags.reserve(values.size());
            for (const auto& [name, value] : values) {
              tags.push_back(components::Text(name).tag(value));
            }
            return Element{components::Group(std::move(tags))};
          })
          .picker_style(controls::SegmentedPickerStyle{}));
}

auto fill(Element element, composition::Alignment alignment) -> Element {
  return std::move(element).frame({.max_width = composition::infinity,
                                   .max_height = composition::infinity,
                                   .alignment = alignment});
}

} // namespace

auto GunRunScreen::GameInfo::body(composition::Context& context) const
    -> Element {
  const std::string info = context.read(controller_.get().hud_text());
  const std::string banner = context.read(controller_.get().status_banner());
  static_cast<void>(context.read(controller_.get().settings_rev()));
  std::vector<Element> lines;
  for (const std::string& text :
       {controller_.get().settings().show_hud ? info : std::string{}, banner}) {
    if (!text.empty()) {
      lines.push_back(components::Text(text)
                          .font(theme::Font::footnote)
                          .padding(theme::space::sm)
                          .background(kPanel, theme::Shape::capsule()));
    }
  }
  return fill(components::VStack(leading(theme::space::sm), std::move(lines))
                  .padding(theme::space::md),
              composition::Alignment::top_leading);
}

auto GunRunScreen::picture_settings() const -> std::vector<Element> {
  GunRunController& ctrl = controller_;
  const Settings& now = ctrl.settings();
  std::vector<Element> rows;
  rows.push_back(choice<PictureSize>(
      "Picture size", now.size,
      [&ctrl](PictureSize size) { ctrl.set_picture_size(size); },
      {{"Widescreen", PictureSize::wide},
       {"4:3", PictureSize::television},
       {"Pixel perfect", PictureSize::pixel_perfect}}));
  rows.push_back(choice<PictureLook>(
      "Look", now.look,
      [&ctrl](PictureLook look) { ctrl.set_picture_look(look); },
      {{"Sharp", PictureLook::sharp},
       {"Smooth", PictureLook::smooth},
       {"CRT", PictureLook::crt}}));
  rows.push_back(choice<SlowdownMode>(
      "Slowdown in busy scenes",
      now.cpu_speed >= 3   ? SlowdownMode::none
      : now.cpu_speed >= 2 ? SlowdownMode::reduced
      : now.object_search  ? SlowdownMode::search
      : now.slot_scan      ? SlowdownMode::enhanced
                           : SlowdownMode::original,
      [&ctrl](SlowdownMode mode) { ctrl.set_slowdown(mode); },
      {{"As the arcade", SlowdownMode::original},
       {"Enhanced", SlowdownMode::enhanced},
       {"Search (2/Turbo)", SlowdownMode::search},
       {"Less", SlowdownMode::reduced},
       {"None", SlowdownMode::none}}));
  return rows;
}

auto GunRunScreen::launcher(composition::Context& context) const -> Element {
  GunRunController& ctrl = controller_;
  static_cast<void>(context.read(ctrl.catalog_rev()));
  static_cast<void>(context.read(ctrl.settings_rev()));
  const std::string banner = context.read(ctrl.status_banner());
  const auto focus = context.state(game_focus);
  const Settings& now = ctrl.settings();

  // The games there are; the hardware test only when there is nothing else to run
  const auto& games = ctrl.games();
  std::vector<Element> rows;
  std::string missing;
  bool any = false;
  int first = -1;
  for (const GameEntry& g : games) {
    any = any || (g.available && !g.is_hw_test);
  }
  for (int i = 0; i < static_cast<int>(games.size()); ++i) {
    const GameEntry& g = games[static_cast<std::size_t>(i)];
    if (!g.available) {
      missing += "\n" + g.name + ": " + g.status;
      continue;
    }
    if (g.is_hw_test && any) {
      continue;
    }
    if (first < 0 || g.id == now.last_game) {
      first = i;
    }
    rows.push_back(
        components::Button(
            [&ctrl, id = g.id] { static_cast<void>(ctrl.launch_by_id(id)); },
            components::HStack(components::Text(g.name).font(theme::Font::headline),
                               components::Spacer(), quiet(g.year))
                .frame({.max_width = composition::infinity}))
            .control_size(components::ControlSize::large)
            .button_style(components::ButtonStyle::bordered())
            .focused(focus, i)
            .frame({.max_width = composition::infinity,
                    .alignment = composition::Alignment::leading}));
  }
  if (!missing.empty()) {
    rows.push_back(quiet("Put ROM sets in /switch/gunrun/roms/ on the SD card." +
                         missing));
  }

  Element left =
      components::VStack(
          leading(theme::space::md),
          components::Text("GunRun").font(theme::Font::title),
          components::ScrollView(
              components::VStack(leading(theme::space::sm), std::move(rows))
                  .padding(theme::space::sm))
              .default_focus(focus, first),
          components::HStack(
              components::HStackOptions{.spacing = theme::space::sm},
              components::Button("Look for ROMs again",
                                 [&ctrl] { ctrl.rescan_roms(); }),
              components::Button("Quit", [&ctrl] { ctrl.request_exit(); })))
          .padding(theme::space::lg)
          .frame({.width = 540.0F,
                  .max_height = composition::infinity,
                  .alignment = composition::Alignment::top_leading});

  std::vector<Element> settings = picture_settings();
  settings.push_back(quiet(std::format("Volume {}%", now.volume)));
  settings.push_back(controls::Slider(
      composition::Binding<double>{
          [volume = now.volume] { return static_cast<double>(volume); },
          [&ctrl](double value) { ctrl.set_volume(static_cast<int>(value)); }},
      controls::ClosedRange<double>{.lower_bound = 0.0, .upper_bound = 100.0},
      5.0));
  settings.push_back(toggle("Free play (no coins)", now.free_play,
                            [&ctrl](bool on) { ctrl.set_free_play(on); }));
  settings.push_back(toggle("Start at the title screen", now.skip_bios,
                            [&ctrl](bool on) { ctrl.set_skip_bios(on); }));
  settings.push_back(toggle("Home console version", now.aes_mode,
                            [&ctrl](bool on) { ctrl.set_aes_mode(on); }));
  settings.push_back(toggle("Show frame rate", now.show_hud,
                            [&ctrl](bool on) { ctrl.set_show_hud(on); }));
  settings.push_back(quiet(
      "Y shoot   X or ZR rapid fire   B jump   A or R grenade\n"
      "+ start   - pause menu"));

  Element right = components::ScrollView(
                      components::VStack(leading(theme::space::md),
                                         std::move(settings))
                          .padding(theme::space::lg))
                      .frame({.max_width = composition::infinity,
                              .max_height = composition::infinity})
                      .background(kPanel, theme::Shape::rounded(20.0F));

  std::vector<Element> whole;
  whole.push_back(fill(
      components::HStack(
          components::HStackOptions{.spacing = theme::space::lg},
          std::move(left), std::move(right))
          .padding(theme::space::lg),
      composition::Alignment::center));
  if (!banner.empty()) {
    whole.push_back(fill(components::Text(banner)
                             .padding(theme::space::md)
                             .background(kPanel, theme::Shape::capsule())
                             .padding(theme::space::lg),
                         composition::Alignment::bottom));
  }
  return fill(components::ZStack(components::ZStackOptions{}, std::move(whole)),
              composition::Alignment::center)
      .background(kBackdrop);
}

auto GunRunScreen::loading() const -> Element {
  return fill(components::VStack(
                  components::VStackOptions{.spacing = theme::space::lg},
                  controls::ProgressView(),
                  components::Text(controller_.get().active_game_name())
                      .font(theme::Font::title2)),
              composition::Alignment::center)
      .background(kBackdrop);
}

auto GunRunScreen::pause_menu(composition::Context& context) const -> Element {
  GunRunController& ctrl = controller_;
  static_cast<void>(context.read(ctrl.settings_rev()));
  const std::string banner = context.read(ctrl.status_banner());
  const auto focus = context.state(resume_focus);

  std::vector<Element> rows;
  rows.push_back(
      components::Text(ctrl.active_game_name()).font(theme::Font::title2));

  std::vector<Element> actions;
  actions.push_back(
      components::Button("Resume", [&ctrl] { ctrl.resume_game(); })
          .button_style(components::ButtonStyle::bordered_prominent())
          .focused(focus));
  if (!ctrl.settings().free_play) {
    actions.push_back(components::Button("Insert coin",
                                         [&ctrl] { ctrl.insert_coin(); }));
  }
  actions.push_back(
      components::Button("Save", [&ctrl] { ctrl.save_state(); }));
  actions.push_back(components::Button("Load", [&ctrl] { ctrl.load_state(); })
                        .disabled(!ctrl.has_state()));
  rows.push_back(components::HStack(
      components::HStackOptions{.spacing = theme::space::sm},
      std::move(actions)));

  for (Element& row : picture_settings()) {
    rows.push_back(std::move(row));
  }
  rows.push_back(toggle("Show frame rate", ctrl.settings().show_hud,
                        [&ctrl](bool on) { ctrl.set_show_hud(on); }));
  rows.push_back(components::HStack(
      components::HStackOptions{.spacing = theme::space::sm},
      components::Button("Restart game", [&ctrl] { ctrl.reset_game(); }),
      components::Button("Choose another game",
                         [&ctrl] { ctrl.return_to_launcher(); })));
  rows.push_back(quiet(banner.empty() ? "B or + to go back to the game" : banner));

  return fill(components::VStack(leading(theme::space::md), std::move(rows))
                  .padding(theme::space::lg)
                  .frame({.width = 600.0F})
                  .background(kPanel, theme::Shape::rounded(20.0F))
                  .default_focus(focus),
              composition::Alignment::center);
}

auto GunRunScreen::body(composition::Context& context) const -> Element {
  const ScreenMode mode = context.read(controller_.get().screen_mode());
  switch (mode) {
    case ScreenMode::launcher:
      return launcher(context).preferred_color_scheme(theme::ColorScheme::dark);
    case ScreenMode::loading:
      return loading().preferred_color_scheme(theme::ColorScheme::dark);
    case ScreenMode::paused:
      return pause_menu(context).preferred_color_scheme(theme::ColorScheme::dark);
    case ScreenMode::playing:
      break;
  }
  // Nothing of the UI but the info layer: the game's picture is under it
  return fill(components::ZStack(), composition::Alignment::center)
      .exclusive_frame(true, {composition::OverlayLayer::hud})
      .overlay(true, composition::OverlayLayer::hud,
               Element{GameInfo{controller_.get()}})
      .preferred_color_scheme(theme::ColorScheme::dark);
}

} // namespace gunrun_nx
