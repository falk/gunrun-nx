#pragma once

#include <arisa/provider/gpu/frame_hook.hpp>
#include <arisa/provider/horizon/deko3d_gpu.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>

namespace gunrun_nx {

// How the 320x224 picture fills the screen
enum class PictureSize : std::uint8_t {
  pixel_perfect = 0, // the largest whole number of screen pixels per game pixel
  television = 1,    // 4:3, as an arcade monitor shows it
  wide = 2,          // stretched over the whole screen
};

enum class PictureLook : std::uint8_t {
  sharp = 0,
  smooth = 1,
  crt = 2,
};

struct PictureStatistics {
  std::uint64_t shown{0};    // new pictures drawn
  std::uint64_t repeated{0}; // frames that had no new picture to draw
  std::uint64_t dropped{0};  // pictures never drawn
};

// Draws the game under the UI, straight into Arisa's frame. The UI thread hands in one picture per frame; the render
// thread draws each of them once, in order.
class GamePicture {
 public:
  static constexpr std::uint32_t kWidth = 320;
  static constexpr std::uint32_t kHeight = 224;

  [[nodiscard]] static auto create(arisa::provider::horizon::Deko3dGpu& gpu)
      -> std::expected<GamePicture, std::string>;

  GamePicture(GamePicture&&) noexcept;
  auto operator=(GamePicture&&) noexcept -> GamePicture&;
  GamePicture(const GamePicture&) = delete;
  auto operator=(const GamePicture&) -> GamePicture& = delete;
  ~GamePicture();

  void push(const std::uint32_t* rgba);

  void set_style(PictureSize size, PictureLook look);
  // Game pixels to leave out at the left and the right: a monitor's bezel hides them, and most games leave them ragged
  void set_side_crop(std::uint32_t columns);
  // Frames keep coming while the game runs; paused, the last picture stays up, darker
  void play();
  void pause();
  void hide();

  auto statistics() const -> PictureStatistics;
  void reset_statistics();
  auto missed_vsyncs() const noexcept -> std::uint64_t;

  auto capture_bmp(const char* path) -> bool;

 private:
  struct State;

  GamePicture(arisa::provider::horizon::Deko3dGpu& gpu,
              std::shared_ptr<State> state,
              arisa::provider::FrameHook hook) noexcept;

  arisa::provider::horizon::Deko3dGpu* gpu_;
  std::shared_ptr<State> state_;
  arisa::provider::FrameHook hook_;
};

} // namespace gunrun_nx
