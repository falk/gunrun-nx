// SPDX-License-Identifier: GPL-3.0-only
// crt_mode.h with Switchres (lib/switchres, GPL-2.0-or-later). Its own setting files are not read: what a monitor takes is
// only decided by the player's choice.
#include "crt_mode.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <X11/extensions/Xrandr.h>
#include <cstdlib>
#include <dlfcn.h>
#endif
#include "switchres.h"

namespace crt {

static std::unique_ptr<switchres_manager> s_manager;
static display_manager *s_display;
static modeline *s_mode;
static Screen s_screen;

#ifdef _WIN32
static BOOL CALLBACK OneMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM list) {
    MONITORINFOEXA info = {};
    info.cbSize = sizeof info;
    if (GetMonitorInfoA(monitor, &info)) {
        const RECT &at = info.rcMonitor;
        const bool main = info.dwFlags & MONITORINFOF_PRIMARY;
        std::vector<Screen> &all = *reinterpret_cast<std::vector<Screen> *>(list);
        // The size that is really sent: the one above is scaled for programs like this one.
        DEVMODEA mode = {};
        mode.dmSize = sizeof mode;
        const bool known = EnumDisplaySettingsA(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);
        all.insert(main ? all.begin() : all.end(),
            {info.szDevice, static_cast<int>(at.left), static_cast<int>(at.top),
                known ? static_cast<int>(mode.dmPelsWidth) : static_cast<int>(at.right - at.left),
                known ? static_cast<int>(mode.dmPelsHeight) : static_cast<int>(at.bottom - at.top), main});
    }
    return TRUE;
}

std::vector<Screen> Screens(std::string &) {
    std::vector<Screen> all;
    EnumDisplayMonitors(nullptr, nullptr, OneMonitor, reinterpret_cast<LPARAM>(&all));
    return all;
}

// Switchres can time the pictures of Radeon cards only.
static bool Radeon(const std::string &screen) {
    DISPLAY_DEVICEA device = {};
    device.cb = sizeof device;
    for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &device, 0); i++)
        if (screen == device.DeviceName) return strstr(device.DeviceID, "VEN_1002") != nullptr;
    return false;
}
#else
// The few functions of X11, from the system's own libraries
struct X {
    void *x11 = dlopen("libX11.so.6", RTLD_NOW), *randr = dlopen("libXrandr.so.2", RTLD_NOW);
    template <class F> F *Get(void *library, const char *name) {
        return library ? reinterpret_cast<F *>(dlsym(library, name)) : nullptr;
    }
#define FROM(library, name) decltype(::name) *name = Get<decltype(::name)>(library, #name)
    FROM(x11, XOpenDisplay);
    FROM(x11, XCloseDisplay);
    FROM(x11, XSetErrorHandler);
    FROM(randr, XRRGetScreenResourcesCurrent);
    FROM(randr, XRRFreeScreenResources);
    FROM(randr, XRRGetOutputInfo);
    FROM(randr, XRRFreeOutputInfo);
    FROM(randr, XRRGetCrtcInfo);
    FROM(randr, XRRFreeCrtcInfo);
    FROM(randr, XRRGetOutputPrimary);
#undef FROM
    bool Whole() const {
        return XOpenDisplay && XCloseDisplay && XSetErrorHandler && XRRGetScreenResourcesCurrent &&
            XRRFreeScreenResources && XRRGetOutputInfo && XRRFreeOutputInfo && XRRGetCrtcInfo && XRRFreeCrtcInfo &&
            XRRGetOutputPrimary;
    }
};

static X &Functions() {
    static X functions;
    return functions;
}

// Without this, X11 ends the program at the first mode the driver refuses, with the screen half switched.
static int Refused(Display *, XErrorEvent *event) {
    fprintf(stderr, "X11 refused request %d.%d, error %d\n", event->request_code, event->minor_code, event->error_code);
    return 0;
}

std::vector<Screen> Screens(std::string &why) {
    std::vector<Screen> all;
    X &x = Functions();
    // Under Wayland X11 is only imitated, and no program may make modes.
    Display *display = getenv("WAYLAND_DISPLAY") || !x.Whole() ? nullptr : x.XOpenDisplay(nullptr);
    if (!display) {
        why = "CRT output needs an X11 desktop on Linux.";
        return all;
    }
    x.XSetErrorHandler(Refused);
    const Window root = DefaultRootWindow(display);
    const RROutput primary = x.XRRGetOutputPrimary(display, root);
    if (XRRScreenResources *resources = x.XRRGetScreenResourcesCurrent(display, root)) {
        for (int i = 0; i < resources->noutput; i++) {
            XRROutputInfo *output = x.XRRGetOutputInfo(display, resources, resources->outputs[i]);
            if (!output) continue;
            XRRCrtcInfo *crtc = output->connection == RR_Connected && output->crtc
                ? x.XRRGetCrtcInfo(display, resources, output->crtc)
                : nullptr;
            if (crtc) {
                const bool main = resources->outputs[i] == primary;
                all.insert(main ? all.begin() : all.end(),
                    {output->name, crtc->x, crtc->y, static_cast<int>(crtc->width), static_cast<int>(crtc->height),
                        main});
                x.XRRFreeCrtcInfo(crtc);
            }
            x.XRRFreeOutputInfo(output);
        }
        x.XRRFreeScreenResources(resources);
    }
    x.XCloseDisplay(display);
    return all;
}
#endif

static void Say(const char *format, ...) {
    va_list args;
    va_start(args, format);
    fputs("switchres: ", stderr);
    vfprintf(stderr, format, args);
    va_end(args);
}

bool Open(const Screen &screen, const char *preset, bool interlaced, std::string &why) {
    Close();
#ifdef _WIN32
    if (!Radeon(screen.name)) {
        why = "CRT output needs a Radeon card with the CRT Emudriver driver.";
        return false;
    }
#endif
    s_screen = screen;
    s_manager = std::make_unique<switchres_manager>();
    s_manager->set_log_info_fn(reinterpret_cast<void *>(&Say));
    s_manager->set_log_error_fn(reinterpret_cast<void *>(&Say));
    s_manager->set_log_verbose_fn(reinterpret_cast<void *>(&Say));
    display_manager *factory = s_manager->display_factory();
    factory->set_monitor(preset);
    factory->set_screen(screen.name.c_str());
    factory->set_interlace(interlaced);
    factory->set_doublescan(false);
    factory->set_keep_changes(false);
    // The mode is added for now and taken out again, so nobody has to install modes beforehand.
    factory->set_allow_hardware_refresh(true);
    // Made here, not with add_display, which would read a display0.ini with ranges of its own.
    s_display = factory->make(&factory->m_ds);
    if (s_display) s_display->parse_options();
    // Without a way to set the timings, Switchres would still go on with the system's modes.
    if (!s_display || !s_display->init() || !s_display->video() ||
        !(s_display->caps() & (CUSTOM_VIDEO_CAPS_ADD | CUSTOM_VIDEO_CAPS_UPDATE))) {
        why = "Your graphics driver doesn't let programs make modes for a CRT.";
        return false;
    }
    return true;
}

bool Plan(int width, int height, double rate, bool interlaced, Mode &mode) {
    s_mode = nullptr;
    if (!s_display) return false;
    modeline *found = s_display->get_mode(width, height, static_cast<float>(rate), interlaced ? SR_MODE_INTERLACED : 0);
    if (!found) return false;
    const int id = found->id;
    if (!s_display->flush_modes()) return false;
    for (modeline &one : s_display->video_modes)
        if (one.id == id) s_mode = &one;
    if (!s_mode) return false;
    modeline is = *s_mode;
    const int system = CUSTOM_VIDEO_TIMING_SYSTEM;
#ifdef _WIN32
    // What the driver made of it
    if (!s_display->video()->get_timing(&is)) return false;
#endif
    const double lines = is.htotal > 0 ? static_cast<double>(is.pclock) / is.htotal : 0;
    mode = {is.hactive, is.vactive, lines, is.vtotal > 0 ? lines / is.vtotal * (is.interlace ? 2 : 1) : 0,
        is.interlace != 0, is.doublescan != 0,
        (is.type & CUSTOM_VIDEO_TIMING_MASK & ~system) != 0 && !(is.type & (system | MODE_ERROR))};
    return true;
}

bool Show(Screen &now) {
    if (!s_display || !s_mode || !s_display->set_mode(s_mode)) return false;
    std::string why;
    for (const Screen &one : Screens(why))
        if (one.name == s_screen.name) {
            now = one;
            // Really in that mode?
            return one.width == s_mode->hactive && one.height == s_mode->vactive;
        }
    return false;
}

void Close() {
    s_mode = nullptr;
    delete s_display; // Puts the desktop's mode back and takes ours out
    s_display = nullptr;
    s_manager.reset();
}

} // namespace crt
