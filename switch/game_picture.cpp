#include "game_picture.hpp"

#include "picture_shaders.hpp"

#include <deko3d.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace gunrun_nx {

using arisa::provider::FrameDrive;
using arisa::provider::FrameInfo;
using arisa::provider::FrameStage;
using arisa::provider::GpuSerial;
using arisa::provider::horizon::Deko3dGpu;
using arisa::provider::horizon::Deko3dMemory;
using arisa::provider::horizon::Deko3dMemoryKind;

namespace {

constexpr std::uint32_t kPictureBytes =
    GamePicture::kWidth * GamePicture::kHeight * 4u;
constexpr std::size_t kSlots = 8;   // (the GPU can hold on to three frames' worth)
constexpr std::size_t kQueued = 2;  // (more waiting than this only adds delay)
constexpr std::size_t kShaders = 4; // vertex, then one per PictureLook

struct Params {
  float rect[4];
  float size[4];
  float level[4];
};

} // namespace

struct GamePicture::State {
  struct Slot {
    Deko3dMemory::Allocation pixels;
    std::optional<GpuSerial> used_by;
    bool busy{false}; // written, not yet handed to the GPU
  };

  Deko3dGpu* gpu{nullptr};
  Deko3dMemory::Allocation code;
  Deko3dMemory::Allocation uniforms;
  Deko3dMemory::Allocation descriptors; // one image, then one sampler
  Deko3dMemory::Allocation image_memory;
  dk::Image image;
  std::array<dk::Shader, kShaders> shaders;

  std::mutex mutex;
  std::array<Slot, kSlots> slots;
  std::array<std::size_t, kQueued> queue{};
  std::size_t queued{0};
  PictureSize size{PictureSize::pixel_perfect};
  PictureLook look{PictureLook::sharp};
  std::uint32_t crop{0};
  float level{1.0F};
  bool visible{false};
  bool filled{false}; // the GPU image holds a picture
  PictureStatistics statistics;

  auto build(Deko3dGpu& on) -> std::string;
  struct Placed {
    DkViewport shown; // on the screen
    float whole[4];   // where the whole picture would be, the hidden columns too
  };
  auto place(std::uint32_t width, std::uint32_t height) const -> Placed;
  void draw(dk::CmdBuf& commands, const Deko3dGpu::FrameTarget& target,
            const FrameInfo& info);
};

auto GamePicture::State::build(Deko3dGpu& on) -> std::string {
  gpu = &on;
  auto& memory = on.memory();
  const std::array<std::span<const std::uint8_t>, kShaders> sources{
      PictureShaders::vertex(), PictureShaders::sharp(),
      PictureShaders::smooth(), PictureShaders::crt()};
  std::array<std::uint32_t, kShaders> offsets{};
  std::uint64_t total = 0;
  for (std::size_t i = 0; i < kShaders; ++i) {
    total = Deko3dMemory::align_up(total, DK_SHADER_CODE_ALIGNMENT);
    offsets[i] = static_cast<std::uint32_t>(total);
    total += sources[i].size();
  }

  dk::ImageLayout layout;
  dk::ImageLayoutMaker{on.device()}
      .setFlags(DkImageFlags_Usage2DEngine)
      .setFormat(DkImageFormat_RGBA8_Unorm)
      .setDimensions(kWidth, kHeight)
      .initialize(layout);

  auto code_memory =
      memory.allocate(Deko3dMemoryKind::code, static_cast<std::uint32_t>(total),
                      DK_SHADER_CODE_ALIGNMENT);
  auto uniform_memory = memory.allocate(
      Deko3dMemoryKind::data, DK_UNIFORM_BUF_ALIGNMENT, DK_UNIFORM_BUF_ALIGNMENT);
  auto descriptor_memory = memory.allocate(
      Deko3dMemoryKind::data,
      sizeof(dk::ImageDescriptor) + sizeof(dk::SamplerDescriptor),
      DK_IMAGE_DESCRIPTOR_ALIGNMENT);
  auto picture_memory = memory.allocate(
      Deko3dMemoryKind::image, static_cast<std::uint32_t>(layout.getSize()),
      layout.getAlignment());
  if (!code_memory || !uniform_memory || !descriptor_memory || !picture_memory) {
    return "no GPU memory for the game picture";
  }
  code = std::move(*code_memory);
  uniforms = std::move(*uniform_memory);
  descriptors = std::move(*descriptor_memory);
  image_memory = std::move(*picture_memory);
  for (Slot& slot : slots) {
    auto pixels = memory.allocate(Deko3dMemoryKind::data, kPictureBytes, 256);
    if (!pixels) {
      return "no GPU memory for the game's pixels";
    }
    slot.pixels = std::move(*pixels);
  }

  for (std::size_t i = 0; i < kShaders; ++i) {
    std::memcpy(code.cpu_bytes().data() + offsets[i], sources[i].data(),
                sources[i].size());
    dk::ShaderMaker{code.memblock(), code.offset() + offsets[i]}.initialize(
        shaders[i]);
    if (!shaders[i].isValid()) {
      return "a picture shader could not be loaded";
    }
  }

  image.initialize(layout, image_memory.memblock(), image_memory.offset());
  dk::ImageDescriptor image_descriptor;
  image_descriptor.initialize(dk::ImageView{image});
  dk::SamplerDescriptor sampler_descriptor;
  sampler_descriptor.initialize(
      dk::Sampler{}
          .setFilter(DkFilter_Linear, DkFilter_Linear)
          .setWrapMode(DkWrapMode_ClampToEdge, DkWrapMode_ClampToEdge,
                       DkWrapMode_ClampToEdge));
  std::byte* out = descriptors.cpu_bytes().data();
  std::memcpy(out, &image_descriptor, sizeof(image_descriptor));
  std::memcpy(out + sizeof(image_descriptor), &sampler_descriptor,
              sizeof(sampler_descriptor));
  return {};
}

auto GamePicture::State::place(std::uint32_t width, std::uint32_t height) const
    -> Placed {
  const std::uint32_t columns = kWidth - (2u * crop);
  std::uint32_t w = width;
  std::uint32_t h = height;
  if (size == PictureSize::pixel_perfect) {
    const std::uint32_t times =
        std::max(1u, std::min(width / columns, height / kHeight));
    w = columns * times;
    h = kHeight * times;
  } else if (size == PictureSize::television) {
    w = std::min(width, height * 4u * columns / (3u * kWidth));
  }
  // (whole screen pixels, or a pixel-perfect picture would not be)
  const auto x = static_cast<float>((width - w) / 2u);
  const auto y = static_cast<float>((height - h) / 2u);
  const float column = static_cast<float>(w) / static_cast<float>(columns);
  return Placed{
      .shown = {x, y, static_cast<float>(w), static_cast<float>(h), 0.0F, 1.0F},
      .whole = {x - (static_cast<float>(crop) * column), y,
                static_cast<float>(kWidth) * column, static_cast<float>(h)}};
}

// On the render thread: records only
void GamePicture::State::draw(dk::CmdBuf& commands,
                              const Deko3dGpu::FrameTarget& target,
                              const FrameInfo& info) {
  const std::scoped_lock lock{mutex};
  if (!visible) {
    return;
  }

  commands.bindRenderTargets(&target.view);
  commands.setScissors(0, DkScissor{0, 0, target.width, target.height});
  commands.bindColorWriteState(dk::ColorWriteState{});
  commands.clearColor(0, DkColorMask_RGBA, 0.0F, 0.0F, 0.0F, 1.0F);

  if (!info.replay && queued > 0) {
    Slot& slot = slots[queue[0]];
    std::copy(queue.begin() + 1, queue.end(), queue.begin());
    --queued;
    commands.barrier(DkBarrier_Fragments, 0); // (the frame before may still read it)
    commands.copyBufferToImage(DkCopyBuf{slot.pixels.gpu_address(), 0, 0},
                               dk::ImageView{image},
                               DkImageRect{0, 0, 0, kWidth, kHeight, 1});
    commands.barrier(DkBarrier_Full, DkInvalidateFlags_Image);
    slot.used_by = info.serial;
    slot.busy = false;
    filled = true;
    ++statistics.shown;
  } else {
    ++statistics.repeated;
  }
  if (!filled) {
    return;
  }

  const Placed placed = place(target.width, target.height);
  const DkViewport& at = placed.shown;
  const Params params{
      .rect = {placed.whole[0], placed.whole[1], placed.whole[2],
               placed.whole[3]},
      .size = {static_cast<float>(kWidth), static_cast<float>(kHeight),
               1.0F / static_cast<float>(kWidth),
               1.0F / static_cast<float>(kHeight)},
      .level = {level, 0.0F, 0.0F, 0.0F}};

  commands.setViewports(0, at);
  commands.setScissors(0, DkScissor{static_cast<std::uint32_t>(at.x),
                                    static_cast<std::uint32_t>(at.y),
                                    static_cast<std::uint32_t>(at.width),
                                    static_cast<std::uint32_t>(at.height)});
  commands.bindShaders(
      DkStageFlag_GraphicsMask,
      {&shaders[0], &shaders[1 + static_cast<std::size_t>(look)]});
  commands.bindRasterizerState(dk::RasterizerState{}.setCullMode(DkFace_None));
  commands.bindColorState(dk::ColorState{}.setBlendEnable(0, false));
  commands.bindDepthStencilState(
      dk::DepthStencilState{}.setDepthTestEnable(false).setDepthWriteEnable(
          false));
  commands.bindVtxAttribState(nullptr);
  commands.bindVtxBufferState(nullptr);
  commands.bindUniformBuffer(DkStage_Fragment, 0, uniforms.gpu_address(),
                             uniforms.size());
  commands.pushConstants(uniforms.gpu_address(), uniforms.size(), 0,
                         sizeof(params), &params);
  // Arisa's descriptors and these share the GPU's cache: emptied on the way in and on the way out
  commands.bindImageDescriptorSet(descriptors.gpu_address(), 1);
  commands.bindSamplerDescriptorSet(
      descriptors.gpu_address() + sizeof(dk::ImageDescriptor), 1);
  commands.barrier(DkBarrier_None, DkInvalidateFlags_Descriptors);
  commands.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(0, 0));
  commands.draw(DkPrimitive_Triangles, 3, 1, 0, 0);
  commands.barrier(DkBarrier_Fragments, DkInvalidateFlags_Descriptors);
}

GamePicture::GamePicture(Deko3dGpu& gpu, std::shared_ptr<State> state,
                         arisa::provider::FrameHook hook) noexcept
    : gpu_(&gpu), state_(std::move(state)), hook_(std::move(hook)) {}

GamePicture::GamePicture(GamePicture&&) noexcept = default;
auto GamePicture::operator=(GamePicture&&) noexcept -> GamePicture& = default;

GamePicture::~GamePicture() {
  if (state_ != nullptr) {
    { arisa::provider::FrameHook ended = std::move(hook_); }
    dk::Queue{gpu_->queue()}.waitIdle(); // (before its memory goes)
  }
}

auto GamePicture::create(Deko3dGpu& gpu)
    -> std::expected<GamePicture, std::string> {
  auto state = std::make_shared<State>();
  if (std::string failed = state->build(gpu); !failed.empty()) {
    return std::unexpected(std::move(failed));
  }
  auto hook = gpu.add_frame_hook(
      FrameStage::before_ui,
      [state](dk::CmdBuf& commands, const Deko3dGpu::FrameTarget& target,
              const FrameInfo& info) { state->draw(commands, target, info); });
  return GamePicture{gpu, std::move(state), std::move(hook)};
}

void GamePicture::push(const std::uint32_t* rgba) {
  State& s = *state_;
  std::size_t free = kSlots;
  {
    const std::scoped_lock lock{s.mutex};
    for (std::size_t i = 0; i < kSlots; ++i) {
      State::Slot& slot = s.slots[i];
      if (!slot.busy && (!slot.used_by || gpu_->completed(*slot.used_by))) {
        free = i;
        break;
      }
    }
    if (free == kSlots) {
      ++s.statistics.dropped;
      return;
    }
    s.slots[free].busy = true;
  }
  std::memcpy(s.slots[free].pixels.cpu_bytes().data(), rgba, kPictureBytes);
  const std::scoped_lock lock{s.mutex};
  if (s.queued == kQueued) {
    s.slots[s.queue[0]].busy = false;
    std::copy(s.queue.begin() + 1, s.queue.end(), s.queue.begin());
    --s.queued;
    ++s.statistics.dropped;
  }
  s.queue[s.queued++] = free;
}

void GamePicture::set_style(PictureSize size, PictureLook look) {
  {
    const std::scoped_lock lock{state_->mutex};
    state_->size = size;
    state_->look = look;
  }
  hook_.request_frame();
}

void GamePicture::set_side_crop(std::uint32_t columns) {
  const std::scoped_lock lock{state_->mutex};
  state_->crop = std::min(columns, 16u);
}

void GamePicture::play() {
  {
    const std::scoped_lock lock{state_->mutex};
    state_->visible = true;
    state_->level = 1.0F;
  }
  hook_.set_drive(FrameDrive::continuous);
}

void GamePicture::pause() {
  {
    const std::scoped_lock lock{state_->mutex};
    state_->level = 0.45F;
  }
  hook_.set_drive(FrameDrive::on_demand);
  hook_.request_frame();
}

void GamePicture::hide() {
  {
    const std::scoped_lock lock{state_->mutex};
    state_->visible = false;
    state_->filled = false;
    for (; state_->queued > 0; --state_->queued) {
      state_->slots[state_->queue[state_->queued - 1]].busy = false;
    }
  }
  hook_.set_drive(FrameDrive::on_demand);
  hook_.request_frame();
}

auto GamePicture::statistics() const -> PictureStatistics {
  const std::scoped_lock lock{state_->mutex};
  return state_->statistics;
}

void GamePicture::reset_statistics() {
  const std::scoped_lock lock{state_->mutex};
  state_->statistics = {};
}

auto GamePicture::missed_vsyncs() const noexcept -> std::uint64_t {
  return gpu_->missed_vsyncs();
}

auto GamePicture::capture_bmp(const char* path) -> bool {
  if (!gpu_ || !path) {
    return false;
  }
  auto img = gpu_->capture();
  if (!img.has_value()) {
    return false;
  }
  const std::uint32_t w = img->width();
  const std::uint32_t h = img->height();
  const auto px = img->pixels();
  if (w == 0 || h == 0 || px.size() < static_cast<std::size_t>(w) * h * 4u) {
    return false;
  }
  FILE* f = std::fopen(path, "wb");
  if (!f) {
    return false;
  }
  const std::uint32_t row = w * 3u;
  const std::uint32_t img_size = row * h;
  const std::uint32_t file_size = 54u + img_size;
  std::vector<std::uint8_t> out(file_size, 0);
  out[0] = 'B';
  out[1] = 'M';
  auto put32 = [&](std::size_t off, std::uint32_t v) {
    std::memcpy(out.data() + off, &v, 4);
  };
  put32(2, file_size);
  put32(10, 54);
  put32(14, 40);
  put32(18, w);
  put32(22, h);
  out[26] = 1;
  out[28] = 24;
  put32(34, img_size);
  const auto* rgba = reinterpret_cast<const std::uint8_t*>(px.data());
  std::uint8_t* dst = out.data() + 54;
  for (std::uint32_t y = 0; y < h; ++y) {
    const std::uint8_t* src =
        rgba + static_cast<std::size_t>(h - 1u - y) * w * 4u;
    for (std::uint32_t x = 0; x < w; ++x) {
      dst[x * 3u + 0u] = src[x * 4u + 2u];
      dst[x * 3u + 1u] = src[x * 4u + 1u];
      dst[x * 3u + 2u] = src[x * 4u + 0u];
    }
    dst += row;
  }
  std::fwrite(out.data(), 1, file_size, f);
  std::fclose(f);
  return true;
}

} // namespace gunrun_nx
