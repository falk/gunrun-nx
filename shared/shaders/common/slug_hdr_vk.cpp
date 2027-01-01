// SPDX-License-Identifier: GPL-3.0-only
// slug_hdr.h's presenter: a Vulkan swapchain of 10 bits a colour in VK_COLOR_SPACE_HDR10_ST2084_EXT, copied into and
// shown.
//
// The same on Windows (a driver lists that colour space while HDR is on for the screen), under Proton (gamescope's
// layer lists it for a window that fills the screen, while the screen's HDR is on) and later natively on Linux (the
// same layer; Mesa from 25.1 on Wayland desktops). DXVK_HDR has no part in it: that is DXVK's, for Direct3D games. Only
// what is between the lines marked OS is another there: the library's name, the surface, and Offered. vulkan-1.dll is
// opened when HDR is first shown, never otherwise.
#include "slug_hdr.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// ---- OS
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define VK_USE_PLATFORM_WIN32_KHR
#endif
// ---- /OS
#define VK_NO_PROTOTYPES
#include "../../../lib/vulkan/vulkan/vulkan.h"
#ifdef __linux__
#include "slug_vk_linux.h"
#elif defined(__APPLE__)
#include "slug_vk_mac.h"
#endif

namespace slughdr {
namespace {
#ifdef SLUG_HDR_TEST // tests only, SLUG_HDR_TEST=yes, off, no or try: whatever the screen is; refuse: tried, and it
                     // can't
const char *Pretend() { return getenv("SLUG_HDR_TEST"); }
#else
const char *Pretend() { return nullptr; }
#endif
} // namespace

// ---- OS
#ifdef _WIN32
namespace {
constexpr const char *kSurfaceExtension = VK_KHR_WIN32_SURFACE_EXTENSION_NAME;

PFN_vkGetInstanceProcAddr Library() {
    static const HMODULE library = LoadLibraryW(L"vulkan-1.dll");
    return library ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(
                         reinterpret_cast<void *>(GetProcAddress(library, "vkGetInstanceProcAddr")))
                   : nullptr;
}

VkResult MakeSurface(PFN_vkGetInstanceProcAddr get, VkInstance instance, void *window, VkSurfaceKHR *surface) {
    const auto make = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(get(instance, "vkCreateWin32SurfaceKHR"));
    VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    info.hinstance = GetModuleHandleW(nullptr);
    info.hwnd = static_cast<HWND>(window);
    return make ? make(instance, &info, nullptr, surface) : VK_ERROR_EXTENSION_NOT_PRESENT;
}

bool Wine() {
    static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    return wine;
}

HMONITOR askedOf = nullptr; // The screen Offered was last asked of
bool wasInFront = true;

Offer OfferedBy(HMONITOR monitor) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof info;
    UINT32 paths = 0, modes = 0;
    if (!GetMonitorInfoW(monitor, &info) ||
        GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) != ERROR_SUCCESS) {
        return Offer::Unknown;
    }
    std::vector<DISPLAYCONFIG_PATH_INFO> path(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> mode(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr) != ERROR_SUCCESS) {
        return Offer::Unknown;
    }
    Offer best = Offer::No;
    for (UINT32 i = 0; i < paths; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof name, path[i].sourceInfo.adapterId,
            path[i].sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS ||
            wcscmp(name.viewGdiDeviceName, info.szDevice) != 0) {
            continue;
        }

        // Windows 11 24H2's question first: the older one's "supported" is also yes for a screen with wide colour alone
        struct Two {
            DISPLAYCONFIG_DEVICE_INFO_HEADER header;
            UINT32 value, encoding, bits, active;
        } two{};

        struct One {
            DISPLAYCONFIG_DEVICE_INFO_HEADER header;
            UINT32 value, encoding, bits;
        } one{};

        two.header = {static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(15), sizeof two, path[i].targetInfo.adapterId,
            path[i].targetInfo.id};
        one.header = {static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(9), sizeof one, path[i].targetInfo.adapterId,
            path[i].targetInfo.id};
        bool can = false, on = false;
        if (DisplayConfigGetDeviceInfo(&two.header) == ERROR_SUCCESS) {
            can = two.value >> 4 & 1; // highDynamicRangeSupported
            on = two.active == 2;     // DISPLAYCONFIG_ADVANCED_COLOR_MODE_HDR
        } else if (DisplayConfigGetDeviceInfo(&one.header) == ERROR_SUCCESS) {
            can = one.value & 1;
            on = one.value >> 1 & 1;
        }
        best = on ? Offer::Yes : can && best == Offer::No ? Offer::SwitchedOff : best;
    }
    return best;
}
} // namespace

Offer Offered(void *window) {
    if (const char *as = Pretend()) {
        return !strcmp(as, "yes") ? Offer::Yes
            : !strcmp(as, "off")  ? Offer::SwitchedOff
            : !strcmp(as, "no")   ? Offer::No
                                  : Offer::Unknown;
    }
    if (Wine()) {
        return Offer::Unknown; // Windows' questions have no true answer there; the surface itself knows: Open
    }
    askedOf = MonitorFromWindow(static_cast<HWND>(window), MONITOR_DEFAULTTONEAREST);
    return OfferedBy(askedOf);
}

// gamescope's --hdr-sdr-content-nits as it comes
float UsualPaper() { return Wine() || (Pretend() && !strcmp(Pretend(), "try")) ? 400.0f : 200.0f; }

bool OfferStale(void *window) {
    if (Pretend() || Wine()) {
        return false;
    }
    // On another screen; or in front again: HDR is switched in Windows' own settings, or with its keys
    const bool inFront = GetForegroundWindow() == static_cast<HWND>(window), back = inFront && !wasInFront;
    wasInFront = inFront;
    return back || MonitorFromWindow(static_cast<HWND>(window), MONITOR_DEFAULTTONEAREST) != askedOf;
}
#elif defined(__linux__)
namespace {
#define kSurfaceExtension slugvk::SurfaceExtension(window)

PFN_vkGetInstanceProcAddr Library() { return slugvk::Entry(); }

using slugvk::MakeSurface;
} // namespace

// As under Proton: only the surface itself knows, gamescope's in Game Mode or the desktop's
Offer Offered(void *) {
    const char *as = Pretend();
#ifdef __ANDROID__ // The app asks the phone's screen (GameScreen.java)
    const char *app = getenv("SLUG_HDR");
    if (!as) return app && !strcmp(app, "1") ? Offer::Yes : Offer::No;
#endif
    return !as               ? Offer::Unknown
        : !strcmp(as, "yes") ? Offer::Yes
        : !strcmp(as, "off") ? Offer::SwitchedOff
        : !strcmp(as, "no")  ? Offer::No
                             : Offer::Unknown;
}

// gamescope's --hdr-sdr-content-nits as it comes
#ifdef __ANDROID__
float UsualPaper() { return 200.0f; }
#else
float UsualPaper() { return 400.0f; }
#endif

bool OfferStale(void *) { return false; }
#elif defined(__APPLE__)
namespace {
constexpr const char *kSurfaceExtension = slugvk::kMetalSurface;

PFN_vkGetInstanceProcAddr Library() { return slugvk::Entry(); }

using slugvk::MakeSurface;
Offer said = Offer::Unknown; // Offered's last answer
} // namespace

Offer Offered(void *) { return said = slugvk::Headroom() > 1.05f ? Offer::Yes : Offer::No; }

// What macOS shows as bright as every other window's white: measured with both in one window (not ITU-R BT.2408's 203)
float UsualPaper() { return 100.0f; }

bool OfferStale(void *) { return (slugvk::Headroom() > 1.05f ? Offer::Yes : Offer::No) != said; }

// macOS cuts off what is brighter than the screen can be. Strong wants half as much again above white (Numbers): with less, bright
// skies would be one white, and it is Subtle, which ends as the normal picture when there is no room at all
Look Fits(Look look) {
    static bool little = false;
    const float room = slugvk::Room();
    little = room < (little ? 1.55f : 1.45f);
    look.peak = std::min(look.peak, UsualPaper() * room);
    look.subtle = look.subtle || little;
    return look;
}
#else
namespace {
constexpr const char *kSurfaceExtension = VK_KHR_SURFACE_EXTENSION_NAME;

PFN_vkGetInstanceProcAddr Library() { return nullptr; }

VkResult MakeSurface(PFN_vkGetInstanceProcAddr, VkInstance, void *, VkSurfaceKHR *) {
    return VK_ERROR_EXTENSION_NOT_PRESENT;
}
} // namespace

Offer Offered(void *) { return Offer::No; }

float UsualPaper() { return 200.0f; }

bool OfferStale(void *) { return false; }
#endif
// ---- /OS

namespace {
// The calls used, found in the instance or the device
#define SLUG_VK_INSTANCE(X)                                                                                            \
    X(DestroyInstance)                                                                                                 \
    X(DestroySurfaceKHR)                                                                                               \
    X(EnumeratePhysicalDevices) X(GetPhysicalDeviceQueueFamilyProperties) X(GetPhysicalDeviceSurfaceSupportKHR)        \
        X(GetPhysicalDeviceSurfaceFormatsKHR) X(GetPhysicalDeviceSurfaceCapabilitiesKHR)                               \
            X(GetPhysicalDeviceSurfacePresentModesKHR) X(GetPhysicalDeviceMemoryProperties)                            \
                X(EnumerateDeviceExtensionProperties) X(CreateDevice) X(GetDeviceProcAddr)
#define SLUG_VK_DEVICE(X)                                                                                              \
    X(DestroyDevice)                                                                                                   \
    X(GetDeviceQueue)                                                                                                  \
    X(DeviceWaitIdle) X(CreateSwapchainKHR) X(DestroySwapchainKHR) X(GetSwapchainImagesKHR) X(AcquireNextImageKHR)     \
        X(QueuePresentKHR) X(QueueSubmit) X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers)         \
            X(BeginCommandBuffer) X(EndCommandBuffer) X(CmdPipelineBarrier) X(CmdCopyBufferToImage)                    \
                X(CmdCopyImageToBuffer) X(CmdClearColorImage) X(CreateFence) X(DestroyFence) X(WaitForFences)          \
                    X(ResetFences) X(CreateSemaphore) X(DestroySemaphore) X(CreateBuffer) X(DestroyBuffer)             \
                        X(GetBufferMemoryRequirements) X(AllocateMemory) X(FreeMemory) X(BindBufferMemory)             \
                            X(MapMemory)
constexpr VkFormat kFormat = VK_FORMAT_A2B10G10R10_UNORM_PACK32; // red in the lowest bits

class Vulkan : public Presenter {
public:
    bool Open(void *window, std::string &why) override {
        why = "this system has no Vulkan";
        const PFN_vkGetInstanceProcAddr get = Library();
        const auto createInstance =
            get ? reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance")) : nullptr;
        if (!createInstance) {
            return false;
        }
        const char *const wanted[] = {
            VK_KHR_SURFACE_EXTENSION_NAME, kSurfaceExtension, VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME};
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        info.enabledExtensionCount = 3;
        info.ppEnabledExtensionNames = wanted;
        why = "this system's Vulkan has no HDR";
        if (createInstance(&info, nullptr, &instance_) != VK_SUCCESS) {
            instance_ = VK_NULL_HANDLE;
            return false;
        }
        bool all = true;
#define X(name) all = (name = reinterpret_cast<PFN_vk##name>(get(instance_, "vk" #name))) && all;
        SLUG_VK_INSTANCE(X)
#undef X
        if (!all || MakeSurface(get, instance_, window, &surface_) != VK_SUCCESS) {
            return false;
        }
        why = "this screen or system doesn't offer it";
        if (!Choose()) {
            return false;
        }
        why = "the graphics driver couldn't start it";
        if (!MakeDevice() || !MakeChain()) {
            return false;
        }
        why.clear();
        return true;
    }

    ~Vulkan() override {
        if (device_) {
            if (DeviceWaitIdle) {
                DeviceWaitIdle(device_);
            }
            for (const VkSemaphore s : done_) {
                DestroySemaphore(device_, s, nullptr);
            }
            if (chain_) {
                DestroySwapchainKHR(device_, chain_, nullptr);
            }
            DropBuffer();
            if (free_) {
                DestroySemaphore(device_, free_, nullptr);
            }
            if (fence_) {
                DestroyFence(device_, fence_, nullptr);
            }
            if (pool_) {
                DestroyCommandPool(device_, pool_, nullptr);
            }
            if (DestroyDevice) {
                DestroyDevice(device_, nullptr);
            }
        }
        if (surface_) {
            DestroySurfaceKHR(instance_, surface_, nullptr);
#ifdef __APPLE__
            slugvk::Gone(surface_);
#endif
        }
        if (instance_ && DestroyInstance) {
            DestroyInstance(instance_, nullptr);
        }
    }

    uint32_t *Begin(int width, int height) override {
        if (lost || width < 1 || height < 1) {
            return nullptr;
        }
        if (WaitForFences(device_, 1, &fence_, VK_TRUE, 2'000'000'000) !=
            VK_SUCCESS) { // The picture before this one is out of the buffer
            lost = true;
            return nullptr;
        }
        if (vsync != vsynced_ && !MakeChain()) {
            lost = true;
            return nullptr;
        }
        if (static_cast<size_t>(width) * height != pixels_ && !MakeBuffer(static_cast<size_t>(width) * height)) {
            lost = true;
            return nullptr;
        }
        width_ = width;
        height_ = height;
        return mapped_;
    }

    void End(const Look &look) override {
        uint32_t image = 0;
        VkResult result = VK_ERROR_OUT_OF_DATE_KHR;
        for (int i = 0; i < 3 && (result == VK_ERROR_OUT_OF_DATE_KHR || !chain_); i++) {
            // The window has another size: a new chain for it
            if (chain_ && i == 0 && madeWidth_ == width_ && madeHeight_ == height_ && (!keep || readable_)) {
            } else if (!MakeChain()) {
                lost = true;
                return;
            }
            if (!chain_) {
                return; // minimised
            }
            result = AcquireNextImageKHR(device_, chain_, 1'000'000'000, free_, VK_NULL_HANDLE, &image);
        }
        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
            lost = result != VK_TIMEOUT && result != VK_NOT_READY && result != VK_ERROR_OUT_OF_DATE_KHR;
            return;
        }
        Metadata(look);
        const bool read = keep && readable_;
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        BeginCommandBuffer(commands_, &begin);
        const VkImage to = images_[image];
        Turn(to, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy part{};
        part.bufferRowLength = static_cast<uint32_t>(width_);
        part.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        part.imageExtent = {std::min(extent_.width, static_cast<uint32_t>(width_)),
            std::min(extent_.height, static_cast<uint32_t>(height_)), 1};
        if (part.imageExtent.width < extent_.width || part.imageExtent.height < extent_.height) {
            const VkClearColorValue black{};
            const VkImageSubresourceRange whole{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            CmdClearColorImage(commands_, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &whole);
            Turn(to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        }
        CmdCopyBufferToImage(commands_, buffer_, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &part);
        if (read) {
            Turn(to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
            VkBufferMemoryBarrier wait{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
            wait.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            wait.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            wait.srcQueueFamilyIndex = wait.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            wait.buffer = buffer_;
            wait.size = VK_WHOLE_SIZE;
            CmdPipelineBarrier(commands_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr,
                1, &wait, 0, nullptr);
            CmdCopyImageToBuffer(commands_, to, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer_, 1, &part);
            wait.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            wait.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            CmdPipelineBarrier(commands_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1,
                &wait, 0, nullptr);
        }
        Turn(to, read ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, read ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_TRANSFER_WRITE_BIT, 0);
        EndCommandBuffer(commands_);
        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = submit.commandBufferCount = submit.signalSemaphoreCount = 1;
        submit.pWaitSemaphores = &free_;
        submit.pWaitDstStageMask = &stage;
        submit.pCommandBuffers = &commands_;
        submit.pSignalSemaphores = &done_[image];
        ResetFences(device_, 1, &fence_);
        if (QueueSubmit(queue_, 1, &submit, fence_) != VK_SUCCESS) {
            lost = true;
            return;
        }
        if (read && WaitForFences(device_, 1, &fence_, VK_TRUE, 2'000'000'000) == VK_SUCCESS) {
            keptWidth = static_cast<int>(part.imageExtent.width);
            keptHeight = static_cast<int>(part.imageExtent.height);
            kept.resize(static_cast<size_t>(keptWidth) * keptHeight);
            for (int y = 0; y < keptHeight; y++) {
                std::memcpy(&kept[static_cast<size_t>(y) * keptWidth], mapped_ + static_cast<size_t>(y) * width_,
                    static_cast<size_t>(keptWidth) * 4);
            }
        }
        VkPresentInfoKHR show{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        show.waitSemaphoreCount = show.swapchainCount = 1;
        show.pWaitSemaphores = &done_[image];
        show.pSwapchains = &chain_;
        show.pImageIndices = &image;
        result = QueuePresentKHR(queue_, &show);
        // Out of date: the next picture makes the chain again
        lost = result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR && result != VK_ERROR_OUT_OF_DATE_KHR;
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            madeWidth_ = 0;
        }
    }

private:
#define X(name) PFN_vk##name name = nullptr;
    SLUG_VK_INSTANCE(X)
    SLUG_VK_DEVICE(X)
#undef X
    PFN_vkSetHdrMetadataEXT SetHdrMetadataEXT = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice card_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t family_ = 0;
    VkColorSpaceKHR space_ = VK_COLOR_SPACE_HDR10_ST2084_EXT;
    VkSwapchainKHR chain_ = VK_NULL_HANDLE;
    std::vector<VkImage> images_;
    std::vector<VkSemaphore> done_; // One an image
    VkExtent2D extent_{};
    bool readable_ = false, vsynced_ = false;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkCommandBuffer commands_ = VK_NULL_HANDLE;
    VkFence fence_ = VK_NULL_HANDLE;
    VkSemaphore free_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    uint32_t *mapped_ = nullptr;
    size_t pixels_ = 0;
    int width_ = 0, height_ = 0, madeWidth_ = 0, madeHeight_ = 0; // The picture's size; the one the chain was made for
    float saidPeak_ = 0, saidPaper_ = 0;

    // The surface has it on this card
    bool Lists(VkPhysicalDevice card, VkColorSpaceKHR space) {
        uint32_t n = 0;
        if (GetPhysicalDeviceSurfaceFormatsKHR(card, surface_, &n, nullptr) != VK_SUCCESS || !n) {
            return false;
        }
        std::vector<VkSurfaceFormatKHR> list(n);
        GetPhysicalDeviceSurfaceFormatsKHR(card, surface_, &n, list.data());
        return std::any_of(list.begin(), list.end(),
            [&](const VkSurfaceFormatKHR &format) { return format.format == kFormat && format.colorSpace == space; });
    }

    bool Choose() {
        if (const char *as = Pretend()) { // tests: the same numbers on a plain 10 bit surface
            if (!strcmp(as, "refuse")) {
                return false;
            }
            space_ = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        }
        uint32_t n = 0;
        EnumeratePhysicalDevices(instance_, &n, nullptr);
        std::vector<VkPhysicalDevice> cards(n);
        EnumeratePhysicalDevices(instance_, &n, cards.data());
        for (const VkPhysicalDevice card : cards) {
            uint32_t families = 0;
            GetPhysicalDeviceQueueFamilyProperties(card, &families, nullptr);
            std::vector<VkQueueFamilyProperties> list(families);
            GetPhysicalDeviceQueueFamilyProperties(card, &families, list.data());
            for (uint32_t f = 0; f < families; f++) {
                VkBool32 shows = VK_FALSE;
                if ((list[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                    GetPhysicalDeviceSurfaceSupportKHR(card, f, surface_, &shows) == VK_SUCCESS && shows &&
                    Lists(card, space_)) {
                    card_ = card;
                    family_ = f;
                    return true;
                }
            }
        }
        return false;
    }

    bool MakeDevice() {
        uint32_t n = 0;
        EnumerateDeviceExtensionProperties(card_, nullptr, &n, nullptr);
        std::vector<VkExtensionProperties> list(n);
        EnumerateDeviceExtensionProperties(card_, nullptr, &n, list.data());
        const bool metadata = std::any_of(list.begin(), list.end(), [](const VkExtensionProperties &extension) {
            return !strcmp(extension.extensionName, VK_EXT_HDR_METADATA_EXTENSION_NAME);
        });
        const char *const wanted[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_EXT_HDR_METADATA_EXTENSION_NAME};
        const float first = 1;
        VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queue.queueFamilyIndex = family_;
        queue.queueCount = 1;
        queue.pQueuePriorities = &first;
        VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        info.queueCreateInfoCount = 1;
        info.pQueueCreateInfos = &queue;
        info.enabledExtensionCount = metadata ? 2 : 1;
        info.ppEnabledExtensionNames = wanted;
        if (CreateDevice(card_, &info, nullptr, &device_) != VK_SUCCESS) {
            device_ = VK_NULL_HANDLE;
            return false;
        }
        bool all = true;
#define X(name) all = (name = reinterpret_cast<PFN_vk##name>(GetDeviceProcAddr(device_, "vk" #name))) && all;
        SLUG_VK_DEVICE(X)
#undef X
        if (!all) {
            return false;
        }
        if (metadata) {
            SetHdrMetadataEXT =
                reinterpret_cast<PFN_vkSetHdrMetadataEXT>(GetDeviceProcAddr(device_, "vkSetHdrMetadataEXT"));
        }
        GetDeviceQueue(device_, family_, 0, &queue_);
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool.queueFamilyIndex = family_;
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        const VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (CreateCommandPool(device_, &pool, nullptr, &pool_) != VK_SUCCESS ||
            CreateFence(device_, &fence, nullptr, &fence_) != VK_SUCCESS ||
            CreateSemaphore(device_, &semaphore, nullptr, &free_) != VK_SUCCESS) {
            return false;
        }
        VkCommandBufferAllocateInfo commands{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        commands.commandPool = pool_;
        commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        commands.commandBufferCount = 1;
        return AllocateCommandBuffers(device_, &commands, &commands_) == VK_SUCCESS;
    }

    // The swapchain, for the window's size now. True without one: the window has none (minimised)
    bool MakeChain() {
        DeviceWaitIdle(device_);
        for (const VkSemaphore s : done_) {
            DestroySemaphore(device_, s, nullptr);
        }
        done_.clear();
        const VkSwapchainKHR old = chain_;
        chain_ = VK_NULL_HANDLE;
        const auto end = [&](bool fine) {
            if (old) {
                DestroySwapchainKHR(device_, old, nullptr);
            }
            return fine;
        };
        VkSurfaceCapabilitiesKHR can{};
        if (GetPhysicalDeviceSurfaceCapabilitiesKHR(card_, surface_, &can) != VK_SUCCESS || !Lists(card_, space_) ||
            !(can.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
            return end(false); // HDR was switched off, or the window is on a screen without it
        }
        extent_ = can.currentExtent;
        madeWidth_ = width_;
        madeHeight_ = height_;
        if (extent_.width == UINT32_MAX) { // Wayland: what we say
            extent_ = {static_cast<uint32_t>(std::max(width_, 1)), static_cast<uint32_t>(std::max(height_, 1))};
        }
        if (!extent_.width || !extent_.height) {
            return end(true);
        }
        uint32_t n = 0;
        GetPhysicalDeviceSurfacePresentModesKHR(card_, surface_, &n, nullptr);
        std::vector<VkPresentModeKHR> modes(n);
        GetPhysicalDeviceSurfacePresentModesKHR(card_, surface_, &n, modes.data());
        const auto has = [&](VkPresentModeKHR mode) {
            return std::find(modes.begin(), modes.end(), mode) != modes.end();
        };
        readable_ = can.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface_;
        info.minImageCount = std::max(can.minImageCount, can.maxImageCount ? std::min(3u, can.maxImageCount) : 3u);
        info.imageFormat = kFormat;
        info.imageColorSpace = space_;
        info.imageExtent = extent_;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | (keep && readable_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u);
        readable_ = readable_ && keep;
        info.preTransform = can.currentTransform;
        info.compositeAlpha = can.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
            ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
            : static_cast<VkCompositeAlphaFlagBitsKHR>(
                  can.supportedCompositeAlpha & (0u - can.supportedCompositeAlpha));
        // As the other ways show a picture: the moment it is done, the newest one
        info.presentMode = vsync                 ? VK_PRESENT_MODE_FIFO_KHR
            : has(VK_PRESENT_MODE_MAILBOX_KHR)   ? VK_PRESENT_MODE_MAILBOX_KHR
            : has(VK_PRESENT_MODE_IMMEDIATE_KHR) ? VK_PRESENT_MODE_IMMEDIATE_KHR
                                                 : VK_PRESENT_MODE_FIFO_KHR;
        info.clipped = VK_TRUE;
        info.oldSwapchain = old;
        if (CreateSwapchainKHR(device_, &info, nullptr, &chain_) != VK_SUCCESS) {
            chain_ = VK_NULL_HANDLE;
            return end(false);
        }
        GetSwapchainImagesKHR(device_, chain_, &n, nullptr);
        images_.resize(n);
        GetSwapchainImagesKHR(device_, chain_, &n, images_.data());
        const VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (uint32_t i = 0; i < n; i++) {
            VkSemaphore s = VK_NULL_HANDLE;
            if (CreateSemaphore(device_, &semaphore, nullptr, &s) != VK_SUCCESS) {
                return end(false);
            }
            done_.push_back(s);
        }
        vsynced_ = vsync;
        saidPeak_ = 0;
        return end(true);
    }

    void DropBuffer() {
        if (buffer_) {
            DestroyBuffer(device_, buffer_, nullptr);
        }
        if (memory_) {
            FreeMemory(device_, memory_, nullptr);
        }
        buffer_ = VK_NULL_HANDLE;
        memory_ = VK_NULL_HANDLE;
        mapped_ = nullptr;
        pixels_ = 0;
    }

    bool MakeBuffer(size_t pixels) { // The picture before is done with it: Begin has waited
        DropBuffer();
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = pixels * 4;
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if (CreateBuffer(device_, &info, nullptr, &buffer_) != VK_SUCCESS) {
            buffer_ = VK_NULL_HANDLE;
            return false;
        }
        VkMemoryRequirements needs{};
        GetBufferMemoryRequirements(device_, buffer_, &needs);
        VkPhysicalDeviceMemoryProperties has{};
        GetPhysicalDeviceMemoryProperties(card_, &has);
        const VkMemoryPropertyFlags all = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        // cached first: OpenGL's driver may write it any way it likes
        for (const VkMemoryPropertyFlags want : {all | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, all}) {
            for (uint32_t i = 0; i < has.memoryTypeCount; i++) {
                if (!(needs.memoryTypeBits >> i & 1) || (has.memoryTypes[i].propertyFlags & want) != want) {
                    continue;
                }
                VkMemoryAllocateInfo take{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                take.allocationSize = needs.size;
                take.memoryTypeIndex = i;
                void *at = nullptr;
                if (AllocateMemory(device_, &take, nullptr, &memory_) == VK_SUCCESS) {
                    if (BindBufferMemory(device_, buffer_, memory_, 0) == VK_SUCCESS &&
                        MapMemory(device_, memory_, 0, VK_WHOLE_SIZE, 0, &at) == VK_SUCCESS) {
                        mapped_ = static_cast<uint32_t *>(at);
                        pixels_ = pixels;
                        return true;
                    }
                    FreeMemory(device_, memory_, nullptr);
                }
                memory_ = VK_NULL_HANDLE;
            }
        }
        return false;
    }

    void Turn(VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags before, VkAccessFlags after) {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.srcAccessMask = before;
        barrier.dstAccessMask = after;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        CmdPipelineBarrier(commands_, VK_PIPELINE_STAGE_TRANSFER_BIT,
            after ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1,
            &barrier);
    }

    void Metadata(const Look &look) { // What the screen, or gamescope, may fit to itself
#ifdef __APPLE__
        return; // (macOS would fit the picture to the screen a second time: Fits)
#endif
        if (!SetHdrMetadataEXT || space_ != VK_COLOR_SPACE_HDR10_ST2084_EXT ||
            (look.peak == saidPeak_ && look.paper == saidPaper_)) {
            return;
        }
        saidPeak_ = look.peak;
        saidPaper_ = look.paper;
        VkHdrMetadataEXT metadata{VK_STRUCTURE_TYPE_HDR_METADATA_EXT};
        metadata.displayPrimaryRed = {0.708f, 0.292f};
        metadata.displayPrimaryGreen = {0.170f, 0.797f};
        metadata.displayPrimaryBlue = {0.131f, 0.046f};
        metadata.whitePoint = {0.3127f, 0.3290f};
        metadata.maxLuminance = metadata.maxContentLightLevel = look.peak;
        metadata.maxFrameAverageLightLevel = std::min(look.paper, look.peak);
        SetHdrMetadataEXT(device_, 1, &chain_, &metadata);
    }
};
} // namespace

std::unique_ptr<Presenter> MakePresenter() { return std::make_unique<Vulkan>(); }

std::vector<uint32_t> Preview(const std::vector<uint32_t> &pq, float paper) {
    static std::vector<float> nits; // Of each of the 1024 numbers
    if (nits.empty()) {
        for (int i = 0; i < 1024; i++) {
            const double e = std::pow(i / 1023.0, 1 / 78.84375);
            nits.push_back(static_cast<float>(
                10000 * std::pow(std::max(e - 0.8359375, 0.0) / (18.8515625 - 18.6875 * e), 1 / 0.1593017578125)));
        }
    }
    std::vector<uint32_t> out(pq.size());
    for (size_t i = 0; i < pq.size(); i++) {
        const float r = nits[pq[i] & 1023] / paper, g = nits[pq[i] >> 10 & 1023] / paper,
                    b = nits[pq[i] >> 20 & 1023] / paper;
        const float c[3] = {1.660491f * r - 0.587641f * g - 0.072850f * b,
            -0.124550f * r + 1.132900f * g - 0.008349f * b, -0.018151f * r - 0.100579f * g + 1.118730f * b};
        out[i] = 0xFF000000u;
        for (int k = 0; k < 3; k++) {
            out[i] |= static_cast<uint32_t>(std::lround(255 * std::pow(std::clamp(c[k], 0.0f, 1.0f), 1 / 2.2f)))
                << (8 * k);
        }
    }
    return out;
}
} // namespace slughdr
