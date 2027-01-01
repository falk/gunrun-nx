// SPDX-License-Identifier: GPL-3.0-only
// The Mac's side of HDR (slug_hdr_vk.cpp, slug_shade_vk.h), as slug_vk_linux.h is Linux's: the Vulkan library is MoltenVK, which
// Metal Slug XX has beside the program anyway; the surface is a Metal layer that SDL lays over the plain window; and macOS is
// asked how bright the screen can get, because MoltenVK lists HDR10 whatever the screen is. Only for HDR: without it OpenGL draws
// the shaders on a Mac, as before (slug_shader_list.h's Vulkan()).
#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <pthread.h>
#include <string>
#include <utility>
#include <vector>

namespace slugvk {
constexpr const char *kMetalSurface = "VK_EXT_metal_surface";

// VkMetalSurfaceCreateInfoEXT
struct MetalInfo {
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    const void *layer;
};

inline PFN_vkGetInstanceProcAddr Entry() {
    static void *const library = [] {
        const char *base = SDL_GetBasePath();
        void *l = dlopen((std::string(base ? base : "") + "libMoltenVK.dylib").c_str(), RTLD_NOW | RTLD_LOCAL);
        return l ? l : dlopen("libMoltenVK.dylib", RTLD_NOW | RTLD_LOCAL);
    }();
    return library ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr")) : nullptr;
}

// The views in use: each goes with its surface (Gone)
inline std::vector<std::pair<VkSurfaceKHR, SDL_MetalView>> views;

inline VkResult MakeSurface(PFN_vkGetInstanceProcAddr get, VkInstance instance, void *window, VkSurfaceKHR *surface) {
    const auto make = reinterpret_cast<VkResult(VKAPI_PTR *)(
        VkInstance, const MetalInfo *, const VkAllocationCallbacks *, VkSurfaceKHR *)>(get(instance, "vkCreateMetalSurfaceEXT"));
    const SDL_MetalView view = make && window ? SDL_Metal_CreateView(static_cast<SDL_Window *>(window)) : nullptr;
    if (!view) return VK_ERROR_EXTENSION_NOT_PRESENT;
    const MetalInfo info{static_cast<VkStructureType>(1000217000), nullptr, 0, SDL_Metal_GetLayer(view)};
    const VkResult result = make(instance, &info, nullptr, surface);
    if (result == VK_SUCCESS) views.emplace_back(*surface, view);
    else SDL_Metal_DestroyView(view);
    return result;
}

inline void Gone(VkSurfaceKHR surface) { // (after the surface itself)
    for (size_t i = 0; i < views.size(); i++) {
        if (views[i].first != surface) continue;
        SDL_Metal_DestroyView(views[i].second);
        views.erase(views.begin() + static_cast<std::ptrdiff_t>(i));
        return;
    }
}

// How many times brighter than an ordinary white the screen can get, 1: no HDR. macOS is asked on the main thread only: elsewhere
// it is the last answer
inline std::atomic<float> headroom{0};
inline std::atomic<float> roomNow{1}; // The same at this moment: less, the brighter the screen is set
inline void AskScreen(void *) { // [[NSScreen mainScreen] maximumPotential...]; the calls are looked up: SDL has loaded them
    const auto one = reinterpret_cast<void *(*)(const char *)>(dlsym(RTLD_DEFAULT, "objc_getClass"));
    const auto name = reinterpret_cast<void *(*)(const char *)>(dlsym(RTLD_DEFAULT, "sel_registerName"));
    void *const send = dlsym(RTLD_DEFAULT, "objc_msgSend");
    void *const screens = one && name && send ? one("NSScreen") : nullptr;
    void *const screen = screens ? reinterpret_cast<void *(*)(void *, void *)>(send)(screens, name("mainScreen")) : nullptr;
    headroom = screen ? static_cast<float>(reinterpret_cast<double (*)(void *, void *)>(send)(
                            screen, name("maximumPotentialExtendedDynamicRangeColorComponentValue")))
                      : 1.0f;
    if (screen) {
        roomNow = static_cast<float>(reinterpret_cast<double (*)(void *, void *)>(send)(
            screen, name("maximumExtendedDynamicRangeColorComponentValue")));
    }
}
inline float Headroom() {
    static std::atomic<int64_t> asked{0};
    if (pthread_main_np() && headroom == 0) AskScreen(nullptr);
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    int64_t last = asked;
    if (now - last >= 250 && asked.compare_exchange_strong(last, now)) dispatch_async_f(dispatch_get_main_queue(), nullptr, AskScreen);
    return headroom;
}

// For each picture: how far above an ordinary white it may go. macOS makes room only once an HDR window is seen, which takes it
// a moment: at first the most there can be, then what there is, gently. Never quite 1, or macOS might see nothing to make room for
inline float Room() {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point since{}, before{};
    static float room = 0;
    const float most = std::max(Headroom(), 1.1f);
    const auto now = Clock::now();
    if (room == 0 || now - before > std::chrono::seconds(1)) since = now, room = most; // (HDR has just been switched on)
    before = now;
    const float to = now - since < std::chrono::seconds(3) ? most : std::clamp(roomNow.load(), 1.1f, most);
    room += (to - room) * 0.05f;
    return room;
}
} // namespace slugvk
