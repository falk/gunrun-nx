// SPDX-License-Identifier: GPL-3.0-only
// Linux: the Vulkan library and the surface of SDL's window (slug_shade_vk.h, slug_hdr_vk.cpp). As on Windows, the
// window is a plain one: no SDL_WINDOW_VULKAN is asked for, the surface is made of what lies under it, Xlib's window
// (Game Mode: gamescope's layer sees that) or Wayland's. Their headers are not read: Xlib's macros would be in every
// name's way.
#pragma once
#include <SDL3/SDL.h>
#include <dlfcn.h>

#if SDL_MAJOR_VERSION == 2
extern "C" int slug_wm(void *sdl, void **display, void **surface, unsigned long *window); // slug_wm_linux.c
#endif

namespace slugvk {
// VkXlibSurfaceCreateInfoKHR
struct XlibInfo {
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    void *display;
    unsigned long window;
};

// VkWaylandSurfaceCreateInfoKHR
struct WaylandInfo {
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    void *display;
    void *surface;
};
template <class T>
using Make = VkResult(VKAPI_PTR *)(VkInstance, const T *, const VkAllocationCallbacks *, VkSurfaceKHR *);

#ifdef __ANDROID__
// VkAndroidSurfaceCreateInfoKHR
struct AndroidInfo {
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    void *window;
};
#endif

struct Under {
    void *display = nullptr, *surface = nullptr;
    unsigned long window = 0;
    bool wayland = false;

    explicit Under(void *sdl) {
        if (!sdl) return;
#if SDL_MAJOR_VERSION == 2
        wayland = slug_wm(sdl, &display, &surface, &window) == 2;
#else
        const SDL_PropertiesID p = SDL_GetWindowProperties(static_cast<SDL_Window *>(sdl));
#ifdef __ANDROID__
        surface = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr);
        return;
#endif
        surface = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
        wayland = surface != nullptr;
        display = SDL_GetPointerProperty(
            p, wayland ? SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER : SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
        window =
            wayland ? 0 : static_cast<unsigned long>(SDL_GetNumberProperty(p, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
#endif
    }
};

inline const char *SurfaceExtension(void *window) {
#ifdef __ANDROID__
    return "VK_KHR_android_surface";
#endif
    return Under(window).wayland ? "VK_KHR_wayland_surface" : "VK_KHR_xlib_surface";
}

inline PFN_vkGetInstanceProcAddr Entry() {
    static void *const library = [] {
        void *l = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
        return l ? l : dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    }();
    return library ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr")) : nullptr;
}

inline VkResult MakeSurface(PFN_vkGetInstanceProcAddr get, VkInstance instance, void *window, VkSurfaceKHR *surface) {
    const Under u(window);
#ifdef __ANDROID__
    const auto of = reinterpret_cast<Make<AndroidInfo>>(get(instance, "vkCreateAndroidSurfaceKHR"));
    const AndroidInfo app{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR, nullptr, 0, u.surface};
    return of && u.surface ? of(instance, &app, nullptr, surface) : VK_ERROR_EXTENSION_NOT_PRESENT;
#endif
    if (!u.display) return VK_ERROR_EXTENSION_NOT_PRESENT;
    if (u.wayland) {
        const auto make = reinterpret_cast<Make<WaylandInfo>>(get(instance, "vkCreateWaylandSurfaceKHR"));
        const WaylandInfo info{VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR, nullptr, 0, u.display, u.surface};
        return make ? make(instance, &info, nullptr, surface) : VK_ERROR_EXTENSION_NOT_PRESENT;
    }
    const auto make = reinterpret_cast<Make<XlibInfo>>(get(instance, "vkCreateXlibSurfaceKHR"));
    const XlibInfo info{VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR, nullptr, 0, u.display, u.window};
    return make && u.window ? make(instance, &info, nullptr, surface) : VK_ERROR_EXTENSION_NOT_PRESENT;
}
} // namespace slugvk
