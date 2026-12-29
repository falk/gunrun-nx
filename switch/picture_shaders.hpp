#pragma once

#include <cstdint>
#include <span>

namespace gunrun_nx {

// Filled in by arisa_add_shaders (CMakeLists.txt) from shaders/picture_*
class PictureShaders {
 public:
  static auto vertex() noexcept -> std::span<const std::uint8_t>;
  static auto sharp() noexcept -> std::span<const std::uint8_t>;
  static auto smooth() noexcept -> std::span<const std::uint8_t>;
  static auto crt() noexcept -> std::span<const std::uint8_t>;
};

} // namespace gunrun_nx
