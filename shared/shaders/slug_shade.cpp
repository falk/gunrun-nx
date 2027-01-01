#include <cstring>
// SPDX-License-Identifier: GPL-3.0-only
// slug_shade.h and slug_shader_menu.h, the way to 3, 4 and 5's own shader code for 1, 2 and X: port/shading.cpp draws
// (compiled as it is, on SDL 2 by recomp-common/sdl2 and sdl2more), and slug_shader_list.h has the player's list of
// shaders, its files, its settings and the menu's rows and pages for it.
#include "slug_shader_list.h"
#include "../slug_env.h"

#include "hud.h"
#include "slug_display_names.h"
#include "../slug_boss.h"
#include "../slug_crt.h"
#include "../training/slug_attack.h"
#include "slug_shade.h"
#include "../slug_tabs.h"
extern "C" { // slug_lag12.h
int lag_late(void);
const char *lag_words(void);
const char *lag_note(void);
extern int lag_speed_wanted;
extern int ng_screen_w;
void window_add_border(void); // (window.c, for the app)
}
#include "slug_shader_menu.h"

#include <algorithm>
#include <cmath>
#include <memory>

extern "C" const slugboss::Look &SlugBoss(); // slug_qol12.cpp

using namespace neogecomp;

namespace {
std::unique_ptr<port::Shading> shading;
bool keepShown = false;
std::vector<uint32_t> rgba, large;

SDL_Window *shown = nullptr;                 // shading's
bool layerThere = false, wordsThere = false; // given to shading

// Scaling and FPS counter, and the border
struct Display {
    std::string path;
    std::vector<recomp::FeatureInfo> features = SlugDisplayFeatures(recomp::layout::kDisplay);
    std::vector<int> values = std::vector<int>(features.size(), 0);
    Border border;
    port::Hud hud;
    Uint64 from = 0;
    unsigned frames = 0;
    double rate = 0;

    void Set(size_t at, int value) {
        values[at] = value;
        if (!path.empty()) {
            recomp::Ini ini(path);
            ini.load();
            recomp::SetFeature(ini, features, at, value);
            ini.save();
        }
    }
} display;

// The list, from the game's settings.ini: beside SLUG_SETTINGS (the launcher's player.ini); SLUG_SHADER_INI for another
ShaderList &Shaders() {
    static ShaderList list;
    static bool known = false;
    if (!known) {
        known = true;
        const auto *own = SLUG_ENV("SLUG_SHADER_INI"), *player = SLUG_ENV("SLUG_SETTINGS");
        list.open = [] { return shading.get(); };
        list.follow = [](bool again) { shade_follow(again); };
        display.path = own && *own ? recomp::shaders::Utf8(std::filesystem::absolute(own))
            : player && *player
            ? recomp::shaders::Utf8(std::filesystem::absolute(player).parent_path() / "settings.ini")
            : "";
        list.Read(display.path);
        display.border.Read(display.path);
        list.border = &display.border;
#ifdef __ANDROID__
        list.addBorder = window_add_border;
#endif
        list.hdr.window = [] { return port::Shading::Native(shown); };
        if (!display.path.empty()) {
            recomp::Ini ini(display.path);
            ini.load();
            display.values = recomp::FeatureValues(ini, display.features);
        }
    }
    return list;
}

void Bytes(const uint32_t *from, uint32_t *to, size_t n) { // red and blue change places, both ways
    for (size_t i = 0; i < n; i++) {
        const uint32_t c = from[i];
        to[i] = 0xFF000000u | (c & 0xFF00u) | (c >> 16 & 0xFFu) | (c & 0xFFu) << 16;
    }
}

std::vector<uint32_t> laid; // The training overlay with the FPS counter over it, for one picture
int laidW = 0, laidH = 0;
bool wasLaid = false;

int Show(const uint32_t *pixels, int w, int h, const SDL_Rect &where, bool shade, bool whole = false) {
    const SDL_FRect at{static_cast<float>(where.x), static_cast<float>(where.y), static_cast<float>(where.w),
        static_cast<float>(where.h)};
    shading->Wait();
    shading->keepLast = keepShown;
    int ow = 0, oh = 0, changed = 0, ww = 0, wh = 0;
    SDL_GL_GetDrawableSize(shown, &ow, &oh);
    if (!whole) {
        const uint32_t *layer = display_layer(&where, ow, oh, !shade, &changed);
        if (changed || (layer != nullptr) != layerThere) {
            shading->SetWindowLayer(layer, ow, oh, true);
            layerThere = layer != nullptr;
        }
        const uint32_t *words = shade ? display_words(w, &ww, &wh, &changed) : nullptr;
        if (shade && !laid.empty()) {
            if (words && ww == laidW) {
                for (size_t i = 0, n = static_cast<size_t>(ww) * std::min(wh, laidH); i < n; i++) {
                    if (words[i] >> 24) {
                        laid[i] = words[i];
                    }
                }
            }
            words = laid.data();
            ww = laidW;
            wh = laidH;
            wasLaid = true;
            changed = 1;
        } else if (shade && wasLaid) {
            wasLaid = false;
            changed = 1;
        }
        if (shade && (changed || (words != nullptr) != wordsThere)) {
            shading->SetOverlay(words, ww, wh);
            wordsThere = words != nullptr;
        }
    } else if (layerThere) { // The menu has it in its own picture
        shading->SetWindowLayer(nullptr, 0, 0, true);
        layerThere = false;
    }
    shading->Show(pixels, w, h, at, shade, 0, shade && wordsThere);
    return 1;
}
} // namespace

// ---- the window's
void shade_attributes(int on) {
    // SDL's own are 8 bits a colour at least 3, 3, 2, and two pictures: port/main.cpp's window has those
    SDL_GL_ResetAttributes();
    if (on) { // SDL 2 picks the window's pixels by these; the rest shading.cpp asks for itself
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
#ifdef __ANDROID__
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif
    }
}

int shade_wanted(void) { return slug_crt_on() ? 0 : Shaders().hdr.Use() ? 2 : !Shaders().Wanted() ? 0 : Shaders().Vulkan() ? 3 : 1; }

int shade_lines(void) {
    std::string why;
    if (!port::Shading::Available(why)) {
        return 0;
    }
    if (Shaders().Value() == 0) {
        for (int i = 1; i < kYourOwnShader; i++) {
            if (std::string(kSlugShaders[i].id) == "scanlines-dark") {
                Shaders().Choose(i, false);
            }
        }
    }
    return 1;
}

int shade_fine(void) { return shading && !Shaders().Another(*shading); }

void shade_poll(void) {
    ShaderList &list = Shaders();
    if (list.hdr.On() && list.hdr.Poll(shading && shading->Broken())) {
        shade_follow(0);
        list.stale = true;
    } else if (list.Poll(shading.get())) {
        shade_follow(0);
    }
}

void shade_under(const uint32_t *argb, int w, int h, const SDL_Rect *where, const uint32_t *out, int ow, int oh) {
    if (shading && shading->Hdr()) {
        rgba.resize(static_cast<size_t>(w) * h);
        Bytes(argb, rgba.data(), rgba.size());
        shading->SetUnder(out, ow, oh, rgba.data(), w, h,
            {static_cast<float>(where->x), static_cast<float>(where->y), static_cast<float>(where->w),
                static_cast<float>(where->h)});
    }
}

int shade_open(SDL_Window *window, int hdr) {
    shade_close();
    auto made = std::make_unique<port::Shading>();
    std::string why;
    const bool vulkan = Shaders().Vulkan();
    if (!made->Open(window, why, hdr ? &Shaders().hdr.look : nullptr, vulkan)) {
        if (vulkan && !hdr) { // shade_wanted: OpenGL's window next
            Shaders().RefuseVulkan(why);
            return 0;
        }
        if (hdr) {
            Shaders().hdr.Refuse(why);
            return 0;
        }
        fprintf(stderr, "shader: %s; the picture is drawn without it\n", why.c_str());
        Shaders().problem = recomp::i18n::TrFormat("No shader: {}", {why});
        return 0;
    }
    made->framesPerSecond = 59.185606f; // The board's: port/hw_neogeo.h's kFrameTime
    if (hdr) {
        Shaders().Opened(*made);
    }
    shading = std::move(made);
    shown = window;
    layerThere = wordsThere = false;
    return 1;
}

void shade_close(void) { shading.reset(); }

void shade_vsync(int on) {
    if (shading) shading->SetVsync(on != 0);
}

int shade_load(int again) { return shading && Shaders().LoadInto(*shading, again != 0); }

int shade_show(const uint32_t *argb, int w, int h, const SDL_Rect *where, int shade) {
    if (!shading) {
        return 0;
    }
    const size_t n = static_cast<size_t>(w) * h;
    rgba.resize(n);
    Bytes(argb, rgba.data(), n);
    if (shade) {
        return Show(rgba.data(), w, h, *where, true);
    }
    // Made larger sharply first: the window's smoothing then touches the edges of its pixels alone
    const int k = std::clamp(static_cast<int>(std::lround(static_cast<double>(where->h) / h)), 1, 16), lw = w * k;
    large.resize(n * static_cast<size_t>(k) * k);
    for (int y = 0; y < h * k; y++) {
        for (int x = 0; x < lw; x++) {
            large[static_cast<size_t>(y) * lw + x] = rgba[static_cast<size_t>(y / k) * w + x / k];
        }
    }
    return Show(large.data(), lw, h * k, *where, false);
}

int shade_through(const uint32_t *argb, int w, int h, const SDL_Rect *where, uint32_t *out, int ow, int oh) {
    if (!shading || where->x < 0 || where->y < 0 || where->x + where->w > ow || where->y + where->h > oh) {
        return 0;
    }
    rgba.resize(static_cast<size_t>(w) * h);
    Bytes(argb, rgba.data(), rgba.size());
    if (!shading->Through(rgba.data(), w, h, where->w, where->h, large)) {
        return 0;
    }
    std::fill_n(out, static_cast<size_t>(ow) * oh, 0xFF000000u);
    for (int y = 0; y < where->h; y++) {
        std::copy_n(&large[static_cast<size_t>(y) * where->w], where->w,
            out + static_cast<size_t>(where->y + y) * ow + where->x);
    }
    Shaders().Drawn();
    return 1;
}

int shade_show_window(const uint32_t *pixels, int w, int h) {
    return shading ? Show(pixels, w, h, SDL_Rect{0, 0, w, h}, false, true) : 0;
}

// ---- Integer scale, FPS counter and Border
int display_width(void) {
    Shaders();
    return ng_screen_w != 320 ? ng_screen_w : display.values[2] || slug_crt_on() ? 320 : 304;
}

const uint32_t *display_crop(const uint32_t *argb, int *w) {
    static uint32_t part[304 * 224];
    if (*w != 320 || display_width() == 320) {
        return argb;
    }
    for (int y = 0; y < 224; y++) {
        std::memcpy(part + y * 304, argb + y * 320 + 8, 304 * 4);
    }
    *w = 304;
    return part;
}

void shade_overlay(const uint32_t *rgba, int w, int h) {
    laid.clear();
    if (!rgba) {
        return;
    }
    const int side = w == 960 && display_width() == 304 ? 24 : 0; // 4:3: the outer 8 pixels
    laidW = w - 2 * side;
    laidH = h;
    laid.resize(static_cast<size_t>(laidW) * h);
    for (int y = 0; y < h; y++) {
        std::memcpy(laid.data() + static_cast<size_t>(y) * laidW, rgba + static_cast<size_t>(y) * w + side,
            static_cast<size_t>(laidW) * 4);
    }
}

void display_place(int ow, int oh, int w, int stretch, SDL_Rect *at) {
    Shaders();
    if (slug_crt_on()) {
        slug_crt_place(ow, oh, 224, &at->x, &at->y, &at->w, &at->h);
        return;
    }
    const bool wide = w == 360 || w == 400;
    const int aw = wide ? 16 : 4, ah = w == 400 ? 9 : w == 360 ? 10 : 3; // 4:3: the cabinet's shape
    const bool integer = display.values[0] != 0; // As in 3, 4 and 5: the place is in games345/main.cpp
    if (stretch) {
        at->w = ow;
        at->h = oh;
    } else if (!integer) {
        const bool across = static_cast<int64_t>(ow) * ah > static_cast<int64_t>(oh) * aw;
        at->w = across ? oh * aw / ah : ow;
        at->h = across ? oh : ow * ah / aw;
    } else {
        const int ph = wide ? w * ah / aw : 224, whole = std::max(1, std::min(ow / w, oh / ph));
        at->w = w * whole;
        at->h = ph * whole;
    }
    at->x = (ow - at->w) / 2;
    at->y = (oh - at->h) / 2;
    // A border only then: slug_border.h
    if (const bool fits = !integer && (!wide || Border::Beside(static_cast<float>(at->x), ow)); fits != display.border.fits) {
        display.border.fits = fits;
        Shaders().stale = true;
    }
}

static bool layerNew = false; // Not given by display_layer yet

const uint32_t *display_layer(const SDL_Rect *at, int ow, int oh, int cut, int *changed) {
    Shaders();
    Border &border = display.border;
    if (slug_crt_on()) {
        *changed = 0;
        return nullptr;
    }
    layerNew |= border.Frame(static_cast<float>(at->x), static_cast<float>(at->y), static_cast<float>(at->w),
        static_cast<float>(at->h), ow, oh, cut != 0);
    *changed = layerNew;
    layerNew = false;
    return border.pixels.empty() ? nullptr : border.pixels.data();
}

int display_from, display_to;
static bool wordsMissed; // The renderer's own texture wasn't kept up: a shader had the words

const uint32_t *display_words(int screen, int *w, int *h, int *changed) {
    Shaders();
    *changed = 0;
    const char *const lag = lag_words(); // The input lag readout: slug_lag12.cpp
    const char *const note = lag_note(); // An option turned itself down
    lag_speed_wanted = display.values[1] == 2;
    const std::string clock = slugattack::Clock();
    const slugboss::Look &boss = SlugBoss();
    if (!display.values[1] && !lag && !note && clock.empty() && !boss.fight) {
        display.from = 0;
        return nullptr;
    }
    const Uint64 now = SDL_GetPerformanceCounter(), second = SDL_GetPerformanceFrequency();
    if (!display.from || now - display.from > second * 2) { // switched on now, or back from the menu
        display.from = now;
        display.frames = 0;
    } else if (++display.frames; now - display.from >= second / 2) {
        display.rate = display.frames * static_cast<double>(second) / static_cast<double>(now - display.from);
        display.from = now;
        display.frames = 0;
    }
    *w = screen * port::Hud::kScale;
    *h = (screen == 400 || screen == 360 ? 225 : 224) * port::Hud::kScale;
    display.hud.Begin(*w, *h);
    slugboss::DrawBar(boss, [w, h](float x0, float y0, float x1, float y1, uint32_t fill, uint32_t edge) {
        const float across = static_cast<float>(*w), down = static_cast<float>(*h);
        display.hud.Mark(static_cast<int>(x0 * across), static_cast<int>(y0 * down), static_cast<int>(x1 * across),
            static_cast<int>(y1 * down), fill, edge);
    }, [](float x, float y, const char *words) { display.hud.Text(x, y, 0, words); });
    if (display.values[1]) {
        display.hud.Text(0.985f, 0.015f, 1, slug::SpeedWords(display.values[1], display.rate, lag_late()));
    }
    if (lag) {
        display.hud.Line(lag);
    }
    if (!clock.empty()) {
        display.hud.Text(0.985f, slugtimer::kPlace, 1, clock, slugattack::ClockColor());
    }
    if (note) {
        display.hud.Note(note);
    }
    *changed = display.hud.Changed();
    display_from = display.hud.changedFrom, display_to = display.hud.changedTo;
    if (shading) {
        wordsMissed |= *changed != 0;
    } else if (wordsMissed) {
        display_from = 0, display_to = *h, *changed = 1, wordsMissed = false;
    }
    if (static const char *const shot = std::getenv("SLUG_WORDS_SHOT");
        shot && *changed) { // A check's: the words as last drawn: width, height, ARGB
        if (std::FILE *file = std::fopen(shot, "wb")) {
            std::fwrite(w, 4, 1, file), std::fwrite(h, 4, 1, file),
                std::fwrite(display.hud.pixels.data(), 4, display.hud.pixels.size(), file), std::fclose(file);
        }
    }
    return display.hud.pixels.data();
}

int display_under(uint32_t *to, int ow, int oh, const SDL_Rect *at) {
    int changed = 0;
    const uint32_t *layer = display_layer(at, ow, oh, 1, &changed);
    layerNew |= changed != 0; // For the window's own
    for (size_t i = 0, n = layer ? static_cast<size_t>(ow) * oh : 0; i < n; i++) {
        const uint32_t c = layer[i], a = c >> 24;
        if (a) {
            uint32_t out = 0xFF000000u;
            for (int k = 0; k < 24; k += 8) {
                out |= ((c >> k & 0xFF) * a + (to[i] >> k & 0xFF) * (255 - a) + 127) / 255 << k;
            }
            to[i] = out;
        }
    }
    return layer != nullptr;
}

const char *shade_problem(void) { return Shaders().problem.c_str(); }

void shade_keep(int on) { keepShown = on != 0; }

int shade_read(uint32_t *argb, int w, int h) {
    std::vector<uint32_t> pixels;
    int gotW = 0, gotH = 0;
    if (!shading || !shading->ReadBack(pixels, gotW, gotH) || gotW != w || gotH != h) {
        return 0;
    }
    Bytes(pixels.data(), argb, pixels.size());
    return 1;
}

// ---- the menu's
namespace slug {
void AddShaderRows(recomp::MenuConfig &mc, recomp::Menu &menu) {
    // first on the Display page, as in 3, 4 and 5; the glue's own numbers stay as they were
    const auto at = std::find_if(mc.features.begin(), mc.features.end(),
        [](const recomp::MenuFeature &feature) { return feature.category == recomp::layout::kDisplay; });
    const size_t row = static_cast<size_t>(at - mc.features.begin());
    const recomp::FeatureInfo feature = SlugShaderFeature(recomp::layout::kDisplay);
    Shaders();
    std::vector<recomp::MenuFeature> ours{{feature.category, feature.title, feature.description, feature.choices}};
    for (const recomp::FeatureInfo &d : display.features) {
        const bool absent = d.name == "overscan" && ng_screen_w != 320; // 4:3 only
        ours.push_back({absent ? kAbsent : d.category, d.title, d.description, d.choices});
    }
    const size_t count = ours.size();
    // Stretch to fill or Integer scale, never both: slug_either.h
    const size_t stretch = static_cast<size_t>(
        std::find_if(mc.features.begin(), mc.features.end(),
            [](const recomp::MenuFeature &feature) { return feature.title == std::string(SLUG_SIZE); }) -
        mc.features.begin());
    const size_t whole = row + 1; // Integer scale: the first of the display features
    const bool both = stretch < mc.features.size() && !display.features.empty() &&
        display.features[0].name == std::string("integer_scale");
    mc.features.insert(at, ours.begin(), ours.end());
    const auto theirs = [row, count](size_t i) { return i < row ? i : i - count; };
    // Scaling, FPS counter; the Shader's own: Rows
    const auto mine = [row, count](size_t i) { return i > row && i < row + count; };
    mc.value = [=, value = std::move(mc.value)](
                   size_t i) { return mine(i) ? display.values[i - row - 1] : value(theirs(i)); };
    mc.setValue = [=, setValue = std::move(mc.setValue)](size_t i, int v) {
        if (mine(i)) {
            display.Set(i - row - 1, v);
            if (both && v && i == whole) setValue(stretch, 0);
        } else {
            if (both && v && theirs(i) == stretch && display.values[0]) display.Set(0, 0);
            setValue(theirs(i), v);
        }
    };
    mc.defaultValue = [=, defaultValue = std::move(mc.defaultValue)](
                          size_t i) { return mine(i) || !defaultValue ? 0 : defaultValue(theirs(i)); };
    if (mc.offered) {
        mc.offered = [=, offered = std::move(mc.offered)](
                         size_t i, int choice) { return mine(i) || offered(theirs(i), choice); };
    }
    Shaders().Pages(mc);
    Shaders().Rows(mc, menu, row);
    Shaders().Refresh(mc, true);
}

bool RefreshShaderRows(recomp::MenuConfig &mc, bool opening) {
    if (!opening && !Shaders().stale) {
        return false;
    }
    Shaders().Refresh(mc, opening);
    return true;
}

bool ShaderCommand(int command) { return Shaders().Command(command); }

void NoteShader() {
    Shaders().Note("");
    Shaders().problem.clear();
}

void ResetShader() {
    Shaders().Reset();
    for (size_t i = 0; i < display.values.size(); i++) {
        display.Set(i, 0);
    }
}

void DrawMenu(const recomp::Menu &menu, uint32_t *pixels, int width, int height) {
    DrawMenuBeside(menu, pixels, width, height);
}
} // namespace slug
