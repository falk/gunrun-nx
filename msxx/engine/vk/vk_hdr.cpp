#include <rex/ui/vulkan/hdr.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/vulkan/instance.h>
#include <rex/ui/vulkan/util.h>

#ifdef __ANDROID__
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_version.h>
#include "slug_app.h"
#endif
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#endif

#include "../hdr/slug_hdr.h"
#include "hdr_spirv.h"
#include "tell.h"

REXCVAR_DEFINE_STRING(hdr, "false", "UI/Presenter", "Show the picture in HDR10 if the screen can: false, subtle, true");
REXCVAR_DEFINE_INT32(hdr_peak, 1000, "UI/Presenter", "HDR: the brightest, in nits").range(100, 10000);
REXCVAR_DEFINE_INT32(hdr_paper, 0, "UI/Presenter", "HDR: a plain white, in nits; 0: what the system uses").range(0, 1000);
REXCVAR_DEFINE_INT32(hdr_contrast, 5, "UI/Presenter", "HDR: 0 to 10, 5 as made").range(0, 10);
REXCVAR_DEFINE_BOOL(hdr_wide, false, "UI/Presenter", "HDR: stronger colours");
static bool HdrOn() { return REXCVAR_GET(hdr) != "false"; }

namespace rex::ui {
namespace {
std::mutex g_lock;
std::string g_trouble, g_file;  // (g_file: a test's picture is wanted there)
std::atomic<bool> g_shown{false};
void Say(const std::string& what) {
  std::lock_guard guard(g_lock);
  if (g_trouble == what) return;
  g_trouble = what;
  if (!what.empty()) REXLOG_INFO("HDR: the normal picture: {}", what);
}
#ifdef _WIN32
// (the test build, on a screen without HDR: SLUG_HDR_TEST=yes or try: the same numbers on a plain 10 bit surface; no, off, refuse; fail: offered, but it can't be started)
constexpr float kUsualPaper = 200;
const char* Pretend() { return std::getenv("SLUG_HDR_TEST"); }
#elif defined(__ANDROID__)
constexpr float kUsualPaper = 200;
const char* Pretend() { return nullptr; }
#elif defined(__APPLE__)
constexpr float kUsualPaper = 100;  // (what macOS shows as bright as every other window's white: measured with both in one window; not ITU-R BT.2408's 203)
const char* Pretend() { return nullptr; }
// How many times brighter than an ordinary white the screen with our window can get, 1: no HDR. macOS has to be asked on the main thread: elsewhere the last answer
std::atomic<float> g_headroom{0}, g_room_now{1};  // (the second: at this moment; less, the brighter the screen is set)
void AskScreen(void*) {
  const id screen = reinterpret_cast<id (*)(Class, SEL)>(objc_msgSend)(objc_getClass("NSScreen"), sel_registerName("mainScreen"));
  const SEL most = sel_registerName("maximumPotentialExtendedDynamicRangeColorComponentValue");
  g_headroom = screen ? float(reinterpret_cast<double (*)(id, SEL)>(objc_msgSend)(screen, most)) : 1.0f;
  if (screen) g_room_now = float(reinterpret_cast<double (*)(id, SEL)>(objc_msgSend)(screen, sel_registerName("maximumExtendedDynamicRangeColorComponentValue")));
}
float Headroom() {
  static std::atomic<int64_t> asked{0};
  if (pthread_main_np() && !g_headroom) AskScreen(nullptr);
  const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  int64_t last = asked;
  if (now - last >= 250 && asked.compare_exchange_strong(last, now)) dispatch_async_f(dispatch_get_main_queue(), nullptr, AskScreen);  // (another screen, perhaps)
  return g_headroom;
}
bool ScreenHasHdr() { return Headroom() > 1.05f; }
// For each picture: how far above an ordinary white it may go (slug_vk_mac.h's Room, for the other games)
float Room() {
  using Clock = std::chrono::steady_clock;
  static Clock::time_point since{}, before{};
  static float room = 0;
  const float most = std::max(Headroom(), 1.1f);
  const auto now = Clock::now();
  if (room == 0 || now - before > std::chrono::seconds(1)) since = now, room = most;
  before = now;
  const float to = now - since < std::chrono::seconds(3) ? most : std::clamp(g_room_now.load(), 1.1f, most);
  room += (to - room) * 0.05f;
  return room;
}
#else
constexpr float kUsualPaper = 400;  // (gamescope's --hdr-sdr-content-nits as it comes)
const char* Pretend() { return nullptr; }
#endif
#ifdef __ANDROID__
// A driver may offer HDR10 whatever the screen is: the app has asked the screen itself (GameScreen.java)
bool ScreenHas() {
  static const bool has = [] { const char* s = std::getenv("SLUG_HDR"); return s && !std::strcmp(s, "1"); }();
  return has;
}
#endif
}  // namespace
std::string HdrTrouble() {
  std::lock_guard guard(g_lock);
  return HdrOn() ? g_trouble : std::string();
}
bool HdrShown() { return g_shown; }
bool CaptureHdr(std::string file) {
  if (!g_shown) return false;
  { std::lock_guard guard(g_lock); g_file = file; }
  for (int i = 0; i < 500; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::lock_guard guard(g_lock);
    if (g_file.empty()) return true;
  }
  return false;
}
}  // namespace rex::ui

namespace rex::ui::vulkan {
namespace {
using Clock = std::chrono::steady_clock;
constexpr VkFormat kFormat = VK_FORMAT_A2B10G10R10_UNORM_PACK32;  // (red in the lowest bits)
constexpr VkImageSubresourceRange kWhole = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
constexpr VkImageLayout kDrawn = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kRead = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
const VkSurfaceFormatKHR* Find(const std::vector<VkSurfaceFormatKHR>& formats) {
#ifdef __ANDROID__
  if (!ScreenHas()) return nullptr;
#endif
  const VkColorSpaceKHR space = Pretend() ? VK_COLOR_SPACE_SRGB_NONLINEAR_KHR : VK_COLOR_SPACE_HDR10_ST2084_EXT;
  const auto at = std::find_if(formats.begin(), formats.end(), [&](const VkSurfaceFormatKHR& f) { return f.format == kFormat && f.colorSpace == space; });
  return at == formats.end() || (Pretend() && !std::strcmp(Pretend(), "refuse")) ? nullptr : &*at;
}
}  // namespace

struct VulkanHdr::Impl {
  struct Picture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
  };
  const VulkanDevice* device;
  const VulkanDevice::Functions& dfn;
  VkDescriptorSetLayout image_layout;
  PFN_vkSetHdrMetadataEXT set_metadata = nullptr;
  // whether to try
  bool on = false, picked = false, open = false, refused = false, broken = false, told = false;
  Clock::time_point polled{};
  std::string why;
  // for good, once made
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkRenderPass paint_pass = VK_NULL_HANDLE, window_pass = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  // as large as the window
  Picture pictures[2];  // the game's with the border, the menu's
  uint32_t width = 0, height = 0;
  bool menu_drawn = false;
  VkSwapchainKHR told_chain = VK_NULL_HANDLE;
  float told_peak = 0, told_paper = 0;
  // tests
  VkBuffer readback = VK_NULL_HANDLE;
  VkDeviceMemory readback_memory = VK_NULL_HANDLE;
  bool copied = false, copied_menu = false;

  Impl(const VulkanDevice* d, VkDescriptorSetLayout l) : device(d), dfn(d->functions()), image_layout(l) {
    if (d->extensions().ext_EXT_hdr_metadata)
      set_metadata = reinterpret_cast<PFN_vkSetHdrMetadataEXT>(d->vulkan_instance()->functions().vkGetDeviceProcAddr(d->device(), "vkSetHdrMetadataEXT"));
  }
  ~Impl() {
    Drop();
    if (pipeline) dfn.vkDestroyPipeline(device->device(), pipeline, nullptr);
    if (window_pass) dfn.vkDestroyRenderPass(device->device(), window_pass, nullptr);
    if (paint_pass) dfn.vkDestroyRenderPass(device->device(), paint_pass, nullptr);
    if (layout) dfn.vkDestroyPipelineLayout(device->device(), layout, nullptr);
    if (pool) dfn.vkDestroyDescriptorPool(device->device(), pool, nullptr);
  }
  void Drop() {
    for (Picture& p : pictures) {
      if (p.framebuffer) dfn.vkDestroyFramebuffer(device->device(), p.framebuffer, nullptr);
      if (p.view) dfn.vkDestroyImageView(device->device(), p.view, nullptr);
      if (p.image) dfn.vkDestroyImage(device->device(), p.image, nullptr);
      if (p.memory) dfn.vkFreeMemory(device->device(), p.memory, nullptr);
      p.framebuffer = VK_NULL_HANDLE, p.view = VK_NULL_HANDLE, p.image = VK_NULL_HANDLE, p.memory = VK_NULL_HANDLE;  // (its set stays)
    }
    DropReadback();
    width = height = 0;
  }
  void DropReadback() {
    if (readback) dfn.vkDestroyBuffer(device->device(), readback, nullptr);
    if (readback_memory) dfn.vkFreeMemory(device->device(), readback_memory, nullptr);
    readback = VK_NULL_HANDLE;
    readback_memory = VK_NULL_HANDLE;
    copied = false;
  }
  slughdr::Look Look() const {
    slughdr::Look l;
    l.peak = float(REXCVAR_GET(hdr_peak));
    l.paper = REXCVAR_GET(hdr_paper) ? float(REXCVAR_GET(hdr_paper)) : kUsualPaper;
    l.contrast = REXCVAR_GET(hdr_contrast);
    l.wide = REXCVAR_GET(hdr_wide);
    l.subtle = REXCVAR_GET(hdr) == "subtle";
#ifdef __APPLE__
    // macOS cuts off what is brighter than the screen can be. With little room Strong is Subtle, or bright skies would be one white
    static bool little = false;
    const float room = Room();
    little = room < (little ? 1.55f : 1.45f);
    l.peak = std::min(l.peak, kUsualPaper * room);
    l.subtle = l.subtle || little;
#endif
    return l;
  }
  void Words() {  // for the menu's row
    const char* as = Pretend();
    if (!on || open) Say("");
    else if (as && !std::strcmp(as, "no")) Say("This screen has no HDR, so the picture is the normal one.");
    else if (as && !std::strcmp(as, "off")) Say("This screen has HDR, but it's switched off. Until it's on, the picture is the normal one.");
#ifdef __ANDROID__
    else if (!ScreenHas()) Say("This phone's screen has no HDR, so the picture is the normal one.");
#endif
#if defined(__ANDROID__) || defined(__APPLE__)
    else if (refused || broken) Say("HDR couldn't be used: " + why + ". The picture is the normal one.");
#else
    else if (refused || broken)
      Say("HDR couldn't be used: " + why + ". The picture is the normal one. On a Steam Deck it needs the OLED model, Game Mode, and HDR on in Steam's Display settings.");
#endif
  }

  static bool Did(VkResult result, const char* step) {  // (the log says which step a driver refused)
    if (result != VK_SUCCESS) REXLOG_WARN("HDR: {} refused, result {}", step, int(result));
    return result == VK_SUCCESS;
  }
  bool Pass(VkFormat format, bool window, const VkSubpassDependency (&dependencies)[2], VkRenderPass& pass) {
    VkAttachmentDescription a{};
    a.format = format;
    a.samples = VK_SAMPLE_COUNT_1_BIT;
    a.loadOp = window ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_CLEAR;
    a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a.initialLayout = window ? VK_IMAGE_LAYOUT_UNDEFINED : kDrawn;
    a.finalLayout = window ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : kDrawn;
    const VkAttachmentReference to{0, kDrawn};
    VkSubpassDescription s{};
    s.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    s.colorAttachmentCount = 1;
    s.pColorAttachments = &to;
    VkRenderPassCreateInfo c{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    c.attachmentCount = 1;
    c.pAttachments = &a;
    c.subpassCount = 1;
    c.pSubpasses = &s;
    c.dependencyCount = 2;
    c.pDependencies = dependencies;
    return Did(dfn.vkCreateRenderPass(device->device(), &c, nullptr, &pass), window ? "the window's render pass" : "the picture's render pass");
  }
  bool Pipeline() {
    VkShaderModule vs = util::CreateShaderModule(device, kHdrVertex, sizeof kHdrVertex), fs = util::CreateShaderModule(device, kHdrFragment, sizeof kHdrFragment);
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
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
    p.layout = layout;
    p.renderPass = window_pass;
    p.basePipelineIndex = -1;
    const bool made = Did(vs && fs ? VK_SUCCESS : VK_ERROR_INITIALIZATION_FAILED, "shaders") &&
                      Did(dfn.vkCreateGraphicsPipelines(device->device(), VK_NULL_HANDLE, 1, &p, nullptr, &pipeline), "pipeline");
    if (!made) pipeline = VK_NULL_HANDLE;
    if (vs) dfn.vkDestroyShaderModule(device->device(), vs, nullptr);
    if (fs) dfn.vkDestroyShaderModule(device->device(), fs, nullptr);
    return made;
  }
  // What every window needs, once
  bool Make(const VkSubpassDependency (&dependencies)[2]) {
    if (!pool) {
      // (all the layout has: RADV gives no set out of a pool that lacks its sampler)
      const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2}, {VK_DESCRIPTOR_TYPE_SAMPLER, 2}};
      VkDescriptorPoolCreateInfo c{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
      c.maxSets = 2;
      c.poolSizeCount = 2;
      c.pPoolSizes = sizes;
      if (!Did(dfn.vkCreateDescriptorPool(device->device(), &c, nullptr, &pool), "descriptor pool")) return false;
    }
    for (Picture& p : pictures) {
      if (p.set) continue;
      VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
      a.descriptorPool = pool;
      a.descriptorSetCount = 1;
      a.pSetLayouts = &image_layout;
      if (!Did(dfn.vkAllocateDescriptorSets(device->device(), &a, &p.set), "descriptor sets")) return false;
    }
    if (!layout) {
      const VkDescriptorSetLayout sets[2] = {image_layout, image_layout};
      const VkPushConstantRange numbers{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32};
      VkPipelineLayoutCreateInfo c{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
      c.setLayoutCount = 2;
      c.pSetLayouts = sets;
      c.pushConstantRangeCount = 1;
      c.pPushConstantRanges = &numbers;
      if (!Did(dfn.vkCreatePipelineLayout(device->device(), &c, nullptr, &layout), "pipeline layout")) return false;
    }
    if (!paint_pass && !Pass(kPaintFormat, false, dependencies, paint_pass)) return false;
    if (!window_pass && !Pass(kFormat, true, dependencies, window_pass)) return false;
    return pipeline || Pipeline();
  }
  bool Make(Picture& p, uint32_t w, uint32_t h) {
    VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    i.imageType = VK_IMAGE_TYPE_2D;
    i.format = kPaintFormat;
    i.extent = {w, h, 1};
    i.mipLevels = i.arrayLayers = 1;
    i.samples = VK_SAMPLE_COUNT_1_BIT;
    i.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (!util::CreateDedicatedAllocationImage(device, i, util::MemoryPurpose::kDeviceLocal, p.image, p.memory)) {
      p.image = VK_NULL_HANDLE, p.memory = VK_NULL_HANDLE;
      return Did(VK_ERROR_OUT_OF_DEVICE_MEMORY, "the picture's image");
    }
    VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    v.image = p.image;
    v.viewType = VK_IMAGE_VIEW_TYPE_2D;
    v.format = kPaintFormat;
    v.subresourceRange = kWhole;
    if (!Did(dfn.vkCreateImageView(device->device(), &v, nullptr, &p.view), "the picture's view")) return false;
    VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    f.renderPass = paint_pass;
    f.attachmentCount = 1;
    f.pAttachments = &p.view;
    f.width = w;
    f.height = h;
    f.layers = 1;
    if (!Did(dfn.vkCreateFramebuffer(device->device(), &f, nullptr, &p.framebuffer), "the picture's framebuffer")) return false;
    const VkDescriptorImageInfo image{VK_NULL_HANDLE, p.view, kRead};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = p.set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    write.pImageInfo = &image;
    dfn.vkUpdateDescriptorSets(device->device(), 1, &write, 0, nullptr);
    return true;
  }
  void Turn(VkCommandBuffer list, VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags before, VkAccessFlags wrote,
            VkPipelineStageFlags after, VkAccessFlags needs) const {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = wrote;
    b.dstAccessMask = needs;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = kWhole;
    dfn.vkCmdPipelineBarrier(list, before, after, 0, 0, nullptr, 0, nullptr, 1, &b);
  }
  // To be drawn on afresh: the picture before this one may still be reading it
  void Fresh(VkCommandBuffer list, const Picture& p) const {
    Turn(list, p.image, VK_IMAGE_LAYOUT_UNDEFINED, kDrawn, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
  }
  void Begin(VkRenderPassBeginInfo& b, const Picture& p) const {
    static constexpr VkClearValue kBlack{{{0, 0, 0, 1}}}, kNone{{{0, 0, 0, 0}}};
    b.renderPass = paint_pass;
    b.framebuffer = p.framebuffer;
    b.renderArea = {{0, 0}, {width, height}};
    b.clearValueCount = 1;
    b.pClearValues = &p == &pictures[1] ? &kNone : &kBlack;
  }
  void Metadata(VkSwapchainKHR swapchain, const slughdr::Look& look) {  // (what the screen, or gamescope, may fit to itself)
#ifdef __APPLE__
    return;  // (macOS would fit the picture to the screen a second time: Look has done it)
#endif
    if (!set_metadata || Pretend() || (swapchain == told_chain && look.peak == told_peak && look.paper == told_paper)) return;
    told_chain = swapchain;
    told_peak = look.peak;
    told_paper = look.paper;
    VkHdrMetadataEXT m{VK_STRUCTURE_TYPE_HDR_METADATA_EXT};
    m.displayPrimaryRed = {0.708f, 0.292f};
    m.displayPrimaryGreen = {0.170f, 0.797f};
    m.displayPrimaryBlue = {0.131f, 0.046f};
    m.whitePoint = {0.3127f, 0.3290f};
    m.maxLuminance = m.maxContentLightLevel = look.peak;
    m.maxFrameAverageLightLevel = std::min(look.paper, look.peak);
    set_metadata(device->device(), 1, &swapchain, &m);
  }
};

VulkanHdr::VulkanHdr(const VulkanDevice* device, VkDescriptorSetLayout image_layout) : impl_(std::make_unique<Impl>(device, image_layout)) {
#ifdef __ANDROID__
  Report(std::string("screen: Android, Vulkan ") + device->properties().deviceName);
#elif defined(__APPLE__)
  Report(std::string("screen: by Metal, Vulkan ") + device->properties().deviceName);
#else
  Report(std::string("screen: by x11, Vulkan ") + device->properties().deviceName);  // (main_posix.cpp asks GTK for x11, under Wayland too)
#endif
}
VulkanHdr::~VulkanHdr() { g_shown = false; }
bool VulkanHdr::IsOpen() const { return impl_->open; }
bool VulkanHdr::Picked() const { return impl_->picked; }
VkRenderPass VulkanHdr::window_pass() const { return impl_->window_pass; }
VkImage VulkanHdr::picture() const { return impl_->pictures[0].image; }

bool VulkanHdr::Wanted(VkSurfaceKHR surface) {
  Impl& m = *impl_;
#ifdef __APPLE__
  // MoltenVK offers HDR10 whatever the screen is: macOS is asked
  if (HdrOn() && !ScreenHasHdr()) {
    m.on = true;
    Say("This screen has no HDR, so the picture is the normal one.");
    return false;
  }
#endif
  const bool on = HdrOn();
  static int before = -1;  // for the check's lines: what the setting was
  if (before != int(on)) {
    Report(std::string("HDR: ") + (before < 0 ? on ? "on in the settings" : "off in the settings" : on ? "turned on in the menu" : "turned off in the menu"));
    before = on;
  }
  if (on != m.on) {
    m.on = on;
    m.refused = m.broken = false;
    m.why.clear();
    m.Words();
  }
  if (!on || m.broken) return false;
  if (!m.refused) return true;
  // Not offered: it may be by now (HDR switched on in Steam, the window filling the screen)
  const auto now = Clock::now();
  if (now - m.polled < std::chrono::seconds(3)) return false;
  m.polled = now;
  const auto ask = m.device->vulkan_instance()->functions().vkGetPhysicalDeviceSurfaceFormatsKHR;
  uint32_t n = 0;
  if (!surface || ask(m.device->physical_device(), surface, &n, nullptr) != VK_SUCCESS || !n) return false;
  std::vector<VkSurfaceFormatKHR> formats(n);
  if (ask(m.device->physical_device(), surface, &n, formats.data()) < 0) return false;
  formats.resize(n);
  if (!Find(formats)) return false;
  m.refused = false;
  return true;
}

bool VulkanHdr::Pick(VkPhysicalDevice card, const std::vector<VkSurfaceFormatKHR>& formats, VkSurfaceFormatKHR& format) {
  Impl& m = *impl_;
  m.picked = false;
#ifdef __APPLE__
  if (HdrOn() && !ScreenHasHdr()) return false;  // (see Wanted)
#endif
  if (!HdrOn() || (m.on && m.broken)) return false;
  m.on = true;
  if (!m.told) {  // (once, for the check on a Deck: who could offer it, and what is offered)
    m.told = true;
    std::string layers, spaces;
    uint32_t n = 0;
    const auto& ifn = m.device->vulkan_instance()->functions();
    if (ifn.vkEnumerateInstanceLayerProperties(&n, nullptr) == VK_SUCCESS && n) {
      std::vector<VkLayerProperties> list(n);
      ifn.vkEnumerateInstanceLayerProperties(&n, list.data());
      for (const auto& l : list)
        if (std::strstr(l.layerName, "gamescope") || std::strstr(l.layerName, "hdr") || std::strstr(l.layerName, "HDR")) layers += std::string(layers.empty() ? "" : ", ") + l.layerName;
    }
    for (const auto& f : formats)
      if (f.colorSpace != VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) spaces += (spaces.empty() ? "" : ", ") + std::to_string(int(f.format)) + "/" + std::to_string(int(f.colorSpace));
    const char* wsi = std::getenv("ENABLE_GAMESCOPE_WSI");
    REXLOG_INFO("HDR: layers {}; ENABLE_GAMESCOPE_WSI={}; offered beside sRGB (format/colour space): {}", layers.empty() ? "none" : layers, wsi ? wsi : "-",
                spaces.empty() ? "nothing" : spaces);
  }
  const VkSurfaceFormatKHR* at = Find(formats);
  Report(std::string("HDR: the screen ") + (at ? "offers" : "does not offer") + " HDR10 (" + std::to_string(formats.size()) + " formats)");
  // (drawn on by us, and the picture's copy on the card)
  VkFormatProperties can{};
  m.device->vulkan_instance()->functions().vkGetPhysicalDeviceFormatProperties(card, kPaintFormat, &can);
  constexpr VkFormatFeatureFlags needs = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
  if (!at || (can.optimalTilingFeatures & needs) != needs) {
    m.refused = true;
    m.polled = Clock::now();
    m.why = "this screen or system doesn't offer it";
    m.Words();
    return false;
  }
  format = *at;
  return m.picked = true;
}

bool VulkanHdr::Open(uint32_t width, uint32_t height, VkFormat window_format, const VkSubpassDependency (&dependencies)[2]) {
  Impl& m = *impl_;
  Close();
  const bool fail = Pretend() && !std::strcmp(Pretend(), "fail");
  if (fail || window_format != kFormat || !m.Make(dependencies) || !m.Make(m.pictures[0], width, height) || !m.Make(m.pictures[1], width, height)) {
    m.Drop();
    Refuse("the graphics driver couldn't start it");
    return false;
  }
  m.width = width;
  m.height = height;
  m.open = true;
  m.refused = false;
  g_shown = true;
  m.Words();
  REXLOG_INFO("HDR: the picture goes to the screen as HDR10{}, {}x{}", Pretend() ? " (a test: on a plain surface)" : "", width, height);
  Report("HDR: the picture goes to the screen as HDR10");
#ifdef __ANDROID__
  slug_app_tell(SLUG_APP_HDR, 1);  // (the app's window goes along: GameMenu.java)
#endif
  return true;
}
void VulkanHdr::Refuse(const char* why) {
  impl_->broken = true;
  impl_->picked = false;
  impl_->why = why;
  impl_->Words();
}
void VulkanHdr::Close() {
  Impl& m = *impl_;
  if (m.open) REXLOG_INFO("HDR: closed");
#ifdef __ANDROID__
  if (m.open) slug_app_tell(SLUG_APP_HDR, 0);
#endif
  m.Drop();
  m.open = m.picked = m.menu_drawn = false;
  m.told_chain = VK_NULL_HANDLE;
  g_shown = false;
}

void VulkanHdr::BeginPicture(VkCommandBuffer list, VkRenderPassBeginInfo& begin) {
  Impl& m = *impl_;
  m.menu_drawn = false;
  m.Fresh(list, m.pictures[0]);
  m.Begin(begin, m.pictures[0]);
}
void VulkanHdr::BeginMenu(VkCommandBuffer list) {
  Impl& m = *impl_;
  m.menu_drawn = true;
  m.Fresh(list, m.pictures[1]);
  VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  m.Begin(b, m.pictures[1]);
  m.dfn.vkCmdBeginRenderPass(list, &b, VK_SUBPASS_CONTENTS_INLINE);
}

void VulkanHdr::Convert(VkCommandBuffer list, VkSwapchainKHR swapchain, VkImage window, VkFramebuffer framebuffer) {
  Impl& m = *impl_;
  constexpr VkPipelineStageFlags kOut = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, kShade = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  // (without a menu the second image isn't read, but one has to be bound there)
  for (int i = 0; i < (m.menu_drawn ? 2 : 1); ++i)
    m.Turn(list, m.pictures[i].image, kDrawn, kRead, kOut | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, kShade, VK_ACCESS_SHADER_READ_BIT);
  VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  b.renderPass = m.window_pass;
  b.framebuffer = framebuffer;
  b.renderArea = {{0, 0}, {m.width, m.height}};
  m.dfn.vkCmdBeginRenderPass(list, &b, VK_SUBPASS_CONTENTS_INLINE);
  const VkViewport viewport{0, 0, float(m.width), float(m.height), 0, 1};
  m.dfn.vkCmdSetViewport(list, 0, 1, &viewport);
  m.dfn.vkCmdSetScissor(list, 0, 1, &b.renderArea);
  m.dfn.vkCmdBindPipeline(list, VK_PIPELINE_BIND_POINT_GRAPHICS, m.pipeline);
  const VkDescriptorSet sets[2] = {m.pictures[0].set, m.pictures[m.menu_drawn ? 1 : 0].set};
  m.dfn.vkCmdBindDescriptorSets(list, VK_PIPELINE_BIND_POINT_GRAPHICS, m.layout, 0, 2, sets, 0, nullptr);
  const slughdr::Look look = m.Look();
  const slughdr::Numbers n(look);
  const float numbers[8] = {n.paper, n.own, n.peak, n.gamma, n.elbow, n.offset, n.wide, m.menu_drawn ? 1.0f : 0.0f};
  m.dfn.vkCmdPushConstants(list, m.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof numbers, numbers);
  m.dfn.vkCmdDraw(list, 3, 1, 0, 0);
  m.dfn.vkCmdEndRenderPass(list);
  m.Metadata(swapchain, look);

  bool test;
  { std::lock_guard guard(g_lock); test = !g_file.empty(); }
  if (!test || m.copied) return;
  const VkDeviceSize one = VkDeviceSize(m.width) * m.height * 4;
  if (!m.readback && !util::CreateDedicatedAllocationBuffer(m.device, one * 3, VK_BUFFER_USAGE_TRANSFER_DST_BIT, util::MemoryPurpose::kReadback, m.readback, m.readback_memory)) return;
  constexpr VkPipelineStageFlags kAll = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, kCopy = VK_PIPELINE_STAGE_TRANSFER_BIT;
  const VkImage images[3] = {window, m.pictures[0].image, m.pictures[1].image};
  for (int i = 0; i < (m.menu_drawn ? 3 : 2); ++i) {
    const VkImageLayout was = i ? kRead : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    m.Turn(list, images[i], was, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kAll, VK_ACCESS_MEMORY_WRITE_BIT, kCopy, VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferImageCopy copy{};
    copy.bufferOffset = one * VkDeviceSize(i);
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {m.width, m.height, 1};
    m.dfn.vkCmdCopyImageToBuffer(list, images[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m.readback, 1, &copy);
    m.Turn(list, images[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, was, kCopy, 0, kAll, VK_ACCESS_MEMORY_READ_BIT);
  }
  m.copied = true;
  m.copied_menu = m.menu_drawn;
}

bool VulkanHdr::WantsFile() const { return impl_->copied; }
void VulkanHdr::WriteFile() {  // size, the numbers as the surface has them, the picture and the menu's layer before (scripts/hdrcheck.py)
  Impl& m = *impl_;
  std::string file;
  { std::lock_guard guard(g_lock); file = g_file; }
  void* from = nullptr;
  if (m.dfn.vkMapMemory(m.device->device(), m.readback_memory, 0, VK_WHOLE_SIZE, 0, &from) == VK_SUCCESS) {
    VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
    range.memory = m.readback_memory;
    range.size = VK_WHOLE_SIZE;
    m.dfn.vkInvalidateMappedMemoryRanges(m.device->device(), 1, &range);
    if (FILE* f = file.empty() ? nullptr : std::fopen(file.c_str(), "wb")) {
      const uint32_t size[2] = {m.width, m.height};
      std::fwrite(size, 4, 2, f);
      std::fwrite(from, size_t(m.width) * m.height * 4, m.copied_menu ? 3 : 2, f);
      std::fclose(f);
    }
    m.dfn.vkUnmapMemory(m.device->device(), m.readback_memory);
  }
  m.DropReadback();
  std::lock_guard guard(g_lock);
  g_file.clear();
}
}  // namespace rex::ui::vulkan
