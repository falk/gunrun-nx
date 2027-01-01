#include <rex/ui/vulkan/shade.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <functional>
#include <mutex>
#include <tuple>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/options.h>
#include <rex/ui/shades.h>
#include <rex/ui/slug_shade_library.h>
#include <rex/ui/vulkan/hdr.h>
#include <rex/ui/vulkan/instance.h>
#include <rex/ui/vulkan/util.h>

#define LIBRA_RUNTIME_VULKAN
#include <rex/ui/d3d12/librashader.h>

#include "layer_spirv.h"
#include "tell.h"

namespace rex::ui {
namespace {
std::mutex g_lock;
std::condition_variable g_there;
std::atomic<bool> g_wanted{false};
std::vector<uint8_t> g_pixels;
uint32_t g_width = 0, g_height = 0;
bool g_done = false;

std::mutex g_list_lock;
std::vector<Shade> g_list;
std::vector<ShadeState> g_states;
std::vector<std::tuple<std::string, std::string, float>> g_values;  // to be set
uint32_t g_number = 0, g_made = 0;
bool g_again = false;
PicturePlace g_place;
std::vector<uint32_t> g_layers[2];  // the game's scene, everything else
int g_layer_width = 0, g_layer_height = 0;
uint32_t g_layer_number = 0;
}  // namespace
uint32_t SetShades(std::vector<Shade> shades, bool again) {
  std::lock_guard lock(g_list_lock);
  g_list = std::move(shades);
  g_again |= again;
  g_values.clear();
  return ++g_number;
}
bool ShadesDone(uint32_t number, std::vector<ShadeState>& states) {
  std::lock_guard lock(g_list_lock);
  if (g_made != number) return false;
  states = g_states;
  return true;
}
void SetShadeValue(const std::string& key, const std::string& name, float value) {
  std::lock_guard lock(g_list_lock);
  g_values.emplace_back(key, name, value);
}
bool ShownPlace(PicturePlace& place) {
  std::lock_guard lock(g_list_lock);
  place = g_place;
  return place.width > 0;
}
void SetWindowLayers(std::vector<uint32_t> scene, std::vector<uint32_t> other, int width, int height) {
  std::lock_guard lock(g_list_lock);
  g_layers[0] = std::move(scene);
  g_layers[1] = std::move(other);
  g_layer_width = width;
  g_layer_height = height;
  ++g_layer_number;
}
bool CaptureShaded(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height) {
  std::unique_lock lock(g_lock);
  g_done = false;
  g_wanted = true;
  const bool got = g_there.wait_for(lock, std::chrono::seconds(5), [] { return g_done; });
  g_wanted = false;
  if (!got) return false;
  pixels.swap(g_pixels);
  width = g_width;
  height = g_height;
  return true;
}
}  // namespace rex::ui

namespace rex::ui::vulkan {
namespace {
#ifdef _WIN32
constexpr char kLibrary[] = "librashader.dll";
void* Load() {
  wchar_t exe[MAX_PATH] = L"";
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  return reinterpret_cast<void*>(LoadLibraryW((std::filesystem::path(exe).parent_path() / L"librashader.dll").c_str()));
}
void* Symbol(void* library, const char* name) { return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name)); }
#else
#ifdef __APPLE__
constexpr char kLibrary[] = "librashader.dylib";
#elif defined(__ANDROID__)
constexpr char kLibrary[] = "liblibrashader.so";
#else
constexpr char kLibrary[] = "librashader.so";
#endif
void* Load() {
#ifdef __ANDROID__
  const std::filesystem::path exe = "/";  // (one of the app's own libraries: found by its name)
  void* library = dlopen(kLibrary, RTLD_NOW | RTLD_LOCAL);
#else
#ifdef __APPLE__
  const auto exe = rex::filesystem::GetExecutablePath();
#else
  std::error_code none;
  const auto exe = std::filesystem::read_symlink("/proc/self/exe", none);
#endif
  void* library = dlopen((exe.parent_path() / kLibrary).c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
  if (!library) {
    const char* why = dlerror();  // (an older system than it was made for, as a rule)
    REXLOG_ERROR("shader: {}", why ? why : "?");
    std::string text = why ? why : "can't be loaded";  // (without the player's folders)
    const std::string folder = exe.parent_path().string() + "/";
    for (size_t at; (at = text.find(folder)) != std::string::npos;) text.erase(at, folder.size());
    Report("shader library: " + text);
  }
  return library;
}
void* Symbol(void* library, const char* name) { return dlsym(library, name); }
#endif

struct Library {
  PFN_libra_instance_abi_version abi_version = nullptr;
  PFN_libra_preset_create preset_create = nullptr;
  PFN_libra_preset_get_runtime_params params_get = nullptr;
  PFN_libra_preset_free_runtime_params params_free = nullptr;
  PFN_libra_vk_filter_chain_set_param set_param = nullptr;
  PFN_libra_vk_filter_chain_get_param get_param = nullptr;
  PFN_libra_vk_filter_chain_create chain_create = nullptr;
  PFN_libra_vk_filter_chain_frame chain_frame = nullptr;
  PFN_libra_vk_filter_chain_free chain_free = nullptr;
  PFN_libra_error_write error_write = nullptr;
  PFN_libra_error_free_string error_free_string = nullptr;
  PFN_libra_error_free error_free = nullptr;
};
const Library* Open() {
  static const Library* const library = []() -> const Library* {
    static Library l;
    void* const from = Load();
    if (!from) {
      REXLOG_ERROR("shader: {} beside the game can't be used", kLibrary);
      return nullptr;
    }
    bool all = true;
    const auto take = [&](auto& f, const char* name) {
      f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(Symbol(from, name));
      all &= f != nullptr;
    };
    take(l.abi_version, "libra_instance_abi_version");
    take(l.preset_create, "libra_preset_create");
    take(l.params_get, "libra_preset_get_runtime_params");
    take(l.params_free, "libra_preset_free_runtime_params");
    take(l.set_param, "libra_vk_filter_chain_set_param");
    take(l.get_param, "libra_vk_filter_chain_get_param");
    take(l.chain_create, "libra_vk_filter_chain_create");
    take(l.chain_frame, "libra_vk_filter_chain_frame");
    take(l.chain_free, "libra_vk_filter_chain_free");
    take(l.error_write, "libra_error_write");
    take(l.error_free_string, "libra_error_free_string");
    take(l.error_free, "libra_error_free");
    if (!all || l.abi_version() != LIBRASHADER_CURRENT_ABI) {
      REXLOG_ERROR("shader: {} is another version, or has no Vulkan", kLibrary);
      Report("shader library: another version, or without Vulkan");
      return nullptr;
    }
    Report("shader library: loaded");
    return &l;
  }();
  return library;
}
std::string Message(const Library& l, libra_error_t error) {  // "" = no error; frees it
  if (!error) return "";
  char* text = nullptr;
  std::string s = l.error_write(error, &text) == 0 && text ? text : "failed";
  if (text) l.error_free_string(&text);
  l.error_free(&error);
  return s;
}
constexpr VkFormat kFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkImageSubresourceRange kWhole = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
}  // namespace
}  // namespace rex::ui::vulkan
namespace rex::ui {
bool ShadesAvailable(std::string& why) {
  if (vulkan::Open()) return true;
#ifdef _WIN32
  wchar_t exe[MAX_PATH] = L"";
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  why = slug::WhyNoShaderLibrary((std::filesystem::path(exe).parent_path() / L"").wstring());
#elif defined(__APPLE__)
  why = "Shaders need a newer macOS than this one, or librashader.dylib is missing beside the game.";
#elif defined(__ANDROID__)
  why = "This phone can't load the shader library.";
#else
  why = "Shaders need a newer Linux than this one, or librashader.so is missing beside the game.";
#endif
  return false;
}
}  // namespace rex::ui

namespace rex::ui::vulkan {
struct VulkanShade::Impl {
  struct Picture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint32_t width = 0, height = 0;
  };
  struct Link {
    Shade shade;
    std::string problem;
    libra_vk_filter_chain_t chain = nullptr;
    size_t frames = 0;
    std::vector<ShadeParameter> parameters;
    Picture picture;  // what it draws into, all but the last
  };
  const VulkanDevice* device;
  const VulkanDevice::Functions& dfn;
  VkDescriptorSetLayout image_layout;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkPipelineLayout layer_layout = VK_NULL_HANDLE;
  VkShaderModule layer_vs = VK_NULL_HANDLE, layer_fs = VK_NULL_HANDLE;
  VkPipeline layer_pipeline = VK_NULL_HANDLE;
  VkRenderPass layer_pass = VK_NULL_HANDLE;
  std::vector<Link> links;
  uint32_t number = 0;
  Picture small, large, layers[2];
  uint32_t layer_number = 0;
  int layer_width = 0, layer_height = 0;
  std::vector<std::pair<uint64_t, std::function<void()>>> old;  // in use on the graphics card until then
  VkBuffer readback = VK_NULL_HANDLE;
  VkDeviceMemory readback_memory = VK_NULL_HANDLE;
  uint32_t copy_w = 0, copy_h = 0;
  bool copied = false, copy_swapped = false;

  Impl(const VulkanDevice* d, VkDescriptorSetLayout layout) : device(d), dfn(d->functions()), image_layout(layout) {}
  ~Impl() {
    for (Link& link : links) Free(link, 0), Drop(link.picture, 0);
    Drop(small, 0);
    Drop(large, 0);
    for (Picture& l : layers) Drop(l, 0);
    if (layer_pipeline) dfn.vkDestroyPipeline(device->device(), layer_pipeline, nullptr);
    Clear(~uint64_t(0));
    if (readback) dfn.vkDestroyBuffer(device->device(), readback, nullptr);
    if (readback_memory) dfn.vkFreeMemory(device->device(), readback_memory, nullptr);
    if (layer_vs) dfn.vkDestroyShaderModule(device->device(), layer_vs, nullptr);
    if (layer_fs) dfn.vkDestroyShaderModule(device->device(), layer_fs, nullptr);
    if (layer_layout) dfn.vkDestroyPipelineLayout(device->device(), layer_layout, nullptr);
    if (pool) dfn.vkDestroyDescriptorPool(device->device(), pool, nullptr);
  }
  void Clear(uint64_t completed) {
    std::erase_if(old, [&](const auto& o) {
      if (o.first > completed) return false;
      o.second();
      return true;
    });
  }
  void Free(Link& link, uint64_t submission) {
    if (link.chain) old.emplace_back(submission, [chain = link.chain]() mutable { Message(*Open(), Open()->chain_free(&chain)); });
    link.chain = nullptr;
  }
  void Drop(Picture& p, uint64_t submission) {
    if (p.image) {
      old.emplace_back(submission, [this, p] {
        if (p.set) dfn.vkFreeDescriptorSets(device->device(), pool, 1, &p.set);
        if (p.view) dfn.vkDestroyImageView(device->device(), p.view, nullptr);
        dfn.vkDestroyImage(device->device(), p.image, nullptr);
        dfn.vkFreeMemory(device->device(), p.memory, nullptr);
      });
    }
    p = {};
  }
  bool Any() const { return std::any_of(links.begin(), links.end(), [](const Link& l) { return l.chain != nullptr; }); }

  bool Make(Picture& p, uint32_t w, uint32_t h, VkImageUsageFlags usage, uint64_t submission) {
    if (p.image && p.width == w && p.height == h) return true;
    Drop(p, submission);
    if (!pool) {
      const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 64}, {VK_DESCRIPTOR_TYPE_SAMPLER, 64}};  // (all the layout has: RADV counts)
      VkDescriptorPoolCreateInfo c{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
      c.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
      c.maxSets = 64;
      c.poolSizeCount = 2;
      c.pPoolSizes = sizes;
      if (dfn.vkCreateDescriptorPool(device->device(), &c, nullptr, &pool) != VK_SUCCESS) return false;
    }
    VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    i.imageType = VK_IMAGE_TYPE_2D;
    i.format = kFormat;
    i.extent = {w, h, 1};
    i.mipLevels = i.arrayLayers = 1;
    i.samples = VK_SAMPLE_COUNT_1_BIT;
    i.usage = usage | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!util::CreateDedicatedAllocationImage(device, i, util::MemoryPurpose::kDeviceLocal, p.image, p.memory)) {
      p = {};
      return false;
    }
    p.width = w;
    p.height = h;
    VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    v.image = p.image;
    v.viewType = VK_IMAGE_VIEW_TYPE_2D;
    v.format = kFormat;
    v.subresourceRange = kWhole;
    VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    a.descriptorPool = pool;
    a.descriptorSetCount = 1;
    a.pSetLayouts = &image_layout;
    if (dfn.vkCreateImageView(device->device(), &v, nullptr, &p.view) != VK_SUCCESS ||
        dfn.vkAllocateDescriptorSets(device->device(), &a, &p.set) != VK_SUCCESS) {
      p.set = VK_NULL_HANDLE;
      Drop(p, 0);
      return false;
    }
    const VkDescriptorImageInfo image{VK_NULL_HANDLE, p.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = p.set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    write.pImageInfo = &image;
    dfn.vkUpdateDescriptorSets(device->device(), 1, &write, 0, nullptr);
    return true;
  }
  // Waits for everything before it; what is behind it waits for it. Seldom enough (a few a picture) that it needs no finer words.
  void Turn(VkCommandBuffer list, VkImage image, VkImageLayout from, VkImageLayout to) const {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = kWhole;
    dfn.vkCmdPipelineBarrier(list, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
  }
  void Turn(VkCommandBuffer list, Picture& p, VkImageLayout to, bool keep = true) const {
    Turn(list, p.image, keep ? p.layout : VK_IMAGE_LAYOUT_UNDEFINED, to);
    p.layout = to;
  }

  void Load(Link& link) {
    const Library* l = Open();
    if (!l) {
      link.problem = std::string(kLibrary) + " is missing or can't be used here";
      return;
    }
    libra_shader_preset_t preset = nullptr;
    link.problem = Message(*l, l->preset_create(link.shade.file.c_str(), &preset));
    if (!link.problem.empty()) return;
    libra_preset_param_list_t list{};
    if (Message(*l, l->params_get(&preset, &list)).empty()) {
      for (uint64_t i = 0; i < list.length; ++i) {
        const auto& p = list.parameters[i];
        if (!p.name || std::any_of(link.parameters.begin(), link.parameters.end(), [&](const ShadeParameter& had) { return had.name == p.name; })) continue;
        link.parameters.push_back({p.name, p.description ? p.description : "", p.initial, p.minimum, p.maximum, p.step});
      }
      l->params_free(list);
    }
    filter_chain_vk_opt_t o{};
    o.version = LIBRASHADER_CURRENT_VERSION;
    o.frames_in_flight = 8;  // (more than there can be pictures waiting)
    {
      const VulkanDevice::Queue::Acquisition queue = device->AcquireQueue(device->queue_family_graphics_compute(), 0);  // (it sends work of its own)
      const libra_device_vk_t on{device->physical_device(), device->vulkan_instance()->instance(), device->device(), queue.queue(),
                                 device->vulkan_instance()->functions().vkGetInstanceProcAddr};
      link.problem = Message(*l, l->chain_create(&preset, on, &o, &link.chain));
    }
    if (!link.problem.empty()) {
      link.chain = nullptr;
      link.parameters.clear();
      REXLOG_ERROR("shader: {}: {}", link.shade.file, link.problem);
      return;
    }
    for (ShadeParameter& p : link.parameters) {
      float v = p.initial;
      if (Message(*l, l->get_param(&link.chain, p.name.c_str(), &v)).empty()) p.initial = v;
    }
    REXLOG_INFO("shader: {}", link.shade.file);
    Report(std::string("shader: drawn by Vulkan on ") + device->properties().deviceName + (HdrShown() ? ", in HDR" : ""));
  }
  // A new list, and new values
  void Follow(uint64_t submission) {
    std::vector<Shade> want;
    std::vector<std::tuple<std::string, std::string, float>> values;
    bool again = false;
    uint32_t now;
    {
      std::lock_guard lock(g_list_lock);
      now = g_number;
      if (now != number) want = g_list, again = std::exchange(g_again, false);
      else values.swap(g_values);
    }
    if (now != number) {
      std::vector<Link> old_links;
      old_links.swap(links);
      for (const Shade& shade : want) {
        const auto had = std::find_if(old_links.begin(), old_links.end(), [&](const Link& l) { return l.shade.key == shade.key && l.shade.file == shade.file; });
        if (!again && had != old_links.end()) {
          links.push_back(std::move(*had));
          old_links.erase(had);
        } else {
          links.emplace_back();
        }
        links.back().shade = shade;
      }
      for (Link& link : old_links) Free(link, submission), Drop(link.picture, submission);
      for (Link& link : links) if (!link.chain && link.problem.empty()) Load(link);
      number = now;
      Tell();
    }
    for (const auto& [key, name, value] : values)
      for (Link& link : links)
        if (link.chain && link.shade.key == key)
          if (const std::string why = Message(*Open(), Open()->set_param(&link.chain, name.c_str(), value)); !why.empty()) REXLOG_WARN("shader: {} = {}: {}", name, value, why);
  }
  void Tell() {
    std::lock_guard lock(g_list_lock);
    g_states.clear();
    for (const Link& link : links) g_states.push_back({link.shade.key, link.shade.file, link.problem, link.parameters});
    g_made = number;
  }

  bool Pipeline(VkRenderPass pass, uint64_t submission) {
    if (layer_pipeline && layer_pass == pass) return true;
    if (layer_pipeline) old.emplace_back(submission, [this, p = layer_pipeline] { dfn.vkDestroyPipeline(device->device(), p, nullptr); });
    layer_pipeline = VK_NULL_HANDLE;
    if (!layer_layout) {
      VkPipelineLayoutCreateInfo c{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
      c.setLayoutCount = 1;
      c.pSetLayouts = &image_layout;
      if (dfn.vkCreatePipelineLayout(device->device(), &c, nullptr, &layer_layout) != VK_SUCCESS) return false;
    }
    if (!layer_vs) layer_vs = util::CreateShaderModule(device, kFullWindow, sizeof kFullWindow);
    if (!layer_fs) layer_fs = util::CreateShaderModule(device, kLayer, sizeof kLayer);
    if (!layer_vs || !layer_fs) return false;
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = layer_vs;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = layer_fs;
    stages[0].pName = stages[1].pName = "main";
    const VkPipelineVertexInputStateCreateInfo vertices{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo blends{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blends.attachmentCount = 1;
    blends.pAttachments = &blend;
    const VkDynamicState changing[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = changing;
    VkGraphicsPipelineCreateInfo p{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    p.stageCount = 2;
    p.pStages = stages;
    p.pVertexInputState = &vertices;
    p.pInputAssemblyState = &assembly;
    p.pViewportState = &viewport;
    p.pRasterizationState = &raster;
    p.pMultisampleState = &samples;
    p.pColorBlendState = &blends;
    p.pDynamicState = &dynamic;
    p.layout = layer_layout;
    p.renderPass = pass;
    p.basePipelineIndex = -1;
    if (dfn.vkCreateGraphicsPipelines(device->device(), VK_NULL_HANDLE, 1, &p, nullptr, &layer_pipeline) != VK_SUCCESS) {
      layer_pipeline = VK_NULL_HANDLE;
      return false;
    }
    layer_pass = pass;
    return true;
  }
};

VulkanShade::VulkanShade(const VulkanDevice* device, VkDescriptorSetLayout image_layout) : impl_(std::make_unique<Impl>(device, image_layout)) {}
VulkanShade::~VulkanShade() = default;
bool VulkanShade::WantsPicture() const { return impl_->copied; }

VkDescriptorSet VulkanShade::Draw(VkCommandBuffer list, VkImage guest, uint32_t guest_width, uint32_t guest_height, uint32_t width,
                                  uint32_t height, uint64_t submission, uint64_t completed) {
  Impl& s = *impl_;
  s.Clear(completed);
  s.Follow(submission);
  if (!s.Any() || !width || !height || guest_height != 720) return VK_NULL_HANDLE;
  const Library* l = Open();
  // The scene is drawn three times as large. The menus are drawn in finer lines: 360 of them, each out of two
  const bool scene = rex::options::scene;
  const uint32_t part = scene ? 3 : 2, w = guest_width / part, h = guest_height / part;
  if (!s.Make(s.small, w, h, VK_IMAGE_USAGE_TRANSFER_DST_BIT, submission) ||
      !s.Make(s.large, width, height, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, submission)) return VK_NULL_HANDLE;
  // The scene's own pixels: the middle one of each three. 1280 wide they begin at column 1,
  // its middle 1152 (16:10) at column 0.
  s.Turn(list, guest, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  s.Turn(list, s.small, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, false);
  const int32_t left = scene && guest_width % 3 ? 1 : 0;
  VkImageBlit pick{};
  pick.srcSubresource = pick.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  pick.srcOffsets[0] = {left, 0, 0};
  pick.srcOffsets[1] = {left + int32_t(w * part), int32_t(h * part), 1};
  pick.dstOffsets[1] = {int32_t(w), int32_t(h), 1};
  s.dfn.vkCmdBlitImage(list, guest, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s.small.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &pick, scene ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
  s.Turn(list, guest, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  s.Turn(list, s.small, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  // the shaders
  size_t last = 0;
  for (size_t i = 0; i < s.links.size(); ++i) if (s.links[i].chain) last = i;
  const Impl::Picture* in = &s.small;
  bool drawn = false, bad = false;
  for (size_t i = 0; i <= last; ++i) {
    Impl::Link& link = s.links[i];
    if (!link.chain) continue;
    // (the last one draws at the size shown; one before it at a whole multiple of what it is given)
    uint32_t to_w = width, to_h = height;
    if (i != last && link.shade.size >= 0) {
      int times = link.shade.size ? link.shade.size : std::max(link.shade.natural, 1);
      while (times > 1 && (in->width * times > 4096 || in->height * times > 4096 || (!link.shade.size && in->height * times > std::max(height, h * 2)))) --times;
      to_w = in->width * uint32_t(times);
      to_h = in->height * uint32_t(times);
    }
    if (i != last && !s.Make(link.picture, to_w, to_h, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, submission)) continue;
    Impl::Picture& to = i == last ? s.large : link.picture;
    s.Turn(list, to, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, false);
    const libra_viewport_t place{0, 0, to_w, to_h};
    frame_vk_opt_t o{};
    o.version = LIBRASHADER_CURRENT_VERSION;
    o.clear_history = link.frames == 0;
    o.frame_direction = 1;
    o.total_subframes = o.current_subframe = 1;
    o.frames_per_second = 60;
    o.frametime_delta = 16;
    o.brightness_nits = 200;
    const std::string why = Message(*l, l->chain_frame(&link.chain, list, link.frames++, {in->image, kFormat, in->width, in->height},
                                                       {to.image, kFormat, to_w, to_h}, &place, nullptr, &o));
    s.Turn(list, to, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!why.empty()) {
      REXLOG_ERROR("shader: {}: {}", link.shade.file, why);
      link.problem = why;
      s.Free(link, submission);
      bad = true;
      continue;
    }
    drawn = i == last;
    in = &to;
  }
  if (bad) s.Tell();
  return drawn ? s.large.set : VK_NULL_HANDLE;
}

void VulkanShade::Upload(VkCommandBuffer list, uint32_t width, uint32_t height, int32_t x, int32_t y, uint32_t picture_width,
                         uint32_t picture_height, uint64_t submission, uint64_t completed) {
  Impl& s = *impl_;
  std::vector<uint32_t> fresh[2];
  {
    std::lock_guard lock(g_list_lock);
    g_place = {x, y, int(picture_width), int(picture_height), int(width), int(height)};
    if (s.layer_number == g_layer_number) return;
    s.layer_number = g_layer_number;
    s.layer_width = g_layer_width;
    s.layer_height = g_layer_height;
    for (int i = 0; i < 2; ++i) fresh[i] = std::move(g_layers[i]);
  }
  s.Clear(completed);
  for (int i = 0; i < 2; ++i) {
    s.Drop(s.layers[i], submission);
    const size_t bytes = size_t(s.layer_width) * size_t(s.layer_height) * 4;
    if (fresh[i].empty() || fresh[i].size() * 4 != bytes) continue;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint32_t type = 0;
    void* to = nullptr;
    if (!util::CreateDedicatedAllocationBuffer(s.device, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, util::MemoryPurpose::kUpload, buffer, memory, &type)) continue;
    s.old.emplace_back(submission, [&s, buffer, memory] {
      s.dfn.vkDestroyBuffer(s.device->device(), buffer, nullptr);
      s.dfn.vkFreeMemory(s.device->device(), memory, nullptr);
    });
    if (s.dfn.vkMapMemory(s.device->device(), memory, 0, VK_WHOLE_SIZE, 0, &to) != VK_SUCCESS) continue;
    std::memcpy(to, fresh[i].data(), bytes);
    util::FlushMappedMemoryRange(s.device, memory, type);
    s.dfn.vkUnmapMemory(s.device->device(), memory);
    if (!s.Make(s.layers[i], uint32_t(s.layer_width), uint32_t(s.layer_height), VK_IMAGE_USAGE_TRANSFER_DST_BIT, submission)) continue;
    s.Turn(list, s.layers[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, false);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {uint32_t(s.layer_width), uint32_t(s.layer_height), 1};
    s.dfn.vkCmdCopyBufferToImage(list, buffer, s.layers[i].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    s.Turn(list, s.layers[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
}

void VulkanShade::Layer(VkCommandBuffer list, VkRenderPass pass, uint32_t width, uint32_t height, uint64_t submission) {
  Impl& s = *impl_;
  const Impl::Picture& layer = s.layers[rex::options::scene ? 0 : 1];
  if (!layer.image || layer.width != width || layer.height != height || !s.Pipeline(pass, submission)) return;
  const VkViewport viewport{0, 0, float(width), float(height), 0, 1};
  const VkRect2D scissor{{0, 0}, {width, height}};
  s.dfn.vkCmdSetViewport(list, 0, 1, &viewport);
  s.dfn.vkCmdSetScissor(list, 0, 1, &scissor);
  s.dfn.vkCmdBindPipeline(list, VK_PIPELINE_BIND_POINT_GRAPHICS, s.layer_pipeline);
  s.dfn.vkCmdBindDescriptorSets(list, VK_PIPELINE_BIND_POINT_GRAPHICS, s.layer_layout, 0, 1, &layer.set, 0, nullptr);
  s.dfn.vkCmdDraw(list, 3, 1, 0, 0);
}

void VulkanShade::Copy(VkCommandBuffer list, VkImage window, VkFormat format, uint32_t width, uint32_t height, uint64_t submission,
                       VkImageLayout layout) {
  Impl& s = *impl_;
  if (!g_wanted.exchange(false)) return;
  if (s.readback) s.old.emplace_back(submission, [&s, buffer = s.readback, memory = s.readback_memory] {
    s.dfn.vkDestroyBuffer(s.device->device(), buffer, nullptr);
    s.dfn.vkFreeMemory(s.device->device(), memory, nullptr);
  });
  s.readback = VK_NULL_HANDLE;
  s.readback_memory = VK_NULL_HANDLE;
  if (!util::CreateDedicatedAllocationBuffer(s.device, VkDeviceSize(width) * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, util::MemoryPurpose::kReadback,
                                             s.readback, s.readback_memory)) return;
  s.Turn(list, window, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {width, height, 1};
  s.dfn.vkCmdCopyImageToBuffer(list, window, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s.readback, 1, &copy);
  s.Turn(list, window, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, layout);
  s.copy_w = width;
  s.copy_h = height;
  s.copy_swapped = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB;
  s.copied = true;
}

void VulkanShade::TakePicture() {
  Impl& s = *impl_;
  s.copied = false;
  void* from = nullptr;
  if (s.dfn.vkMapMemory(s.device->device(), s.readback_memory, 0, VK_WHOLE_SIZE, 0, &from) != VK_SUCCESS) return;
  VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
  range.memory = s.readback_memory;
  range.size = VK_WHOLE_SIZE;
  s.dfn.vkInvalidateMappedMemoryRanges(s.device->device(), 1, &range);
  std::lock_guard lock(g_lock);
  g_width = s.copy_w;
  g_height = s.copy_h;
  g_pixels.resize(size_t(g_width) * g_height * 4);
  const uint8_t* c = static_cast<const uint8_t*>(from);
  for (size_t i = 0; i < g_pixels.size(); i += 4) {
    g_pixels[i] = c[i + (s.copy_swapped ? 2 : 0)];
    g_pixels[i + 1] = c[i + 1];
    g_pixels[i + 2] = c[i + (s.copy_swapped ? 0 : 2)];
    g_pixels[i + 3] = 255;
  }
  s.dfn.vkUnmapMemory(s.device->device(), s.readback_memory);
  g_done = true;
  g_there.notify_all();
}
}  // namespace rex::ui::vulkan
