// SPDX-License-Identifier: GPL-3.0-only
// HDR for all six games, the parts that know neither the menu nor SDL: the player's choices, the colour maths (GLSL,
// drawn by port/shading.cpp in the OpenGL it has for the shaders), and the presenter, which puts the finished numbers
// on the screen.
//
// The presenter is the thin part and Vulkan (slug_hdr_vk.cpp): the one way to an HDR10 surface that Windows, Proton and
// a native Linux build all have. It draws nothing: it is given the window's picture as the surface keeps it.
//
//   settings.ini   [features] hdr = 0 or 1
//                  [hdr] peak, paper_white (nits), contrast (0 to 10, 5 as made), wide (0 or 1)
#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace slughdr {

struct Look {
    float peak = 1000, paper = 200; // nits: the brightest, and what a plain white (the menu's) is
    int contrast = 5;               // 0 to 10; 5: the picture's own
    bool wide = false;              // stronger colours than the game's own
    bool subtle = false;            // only the brightest parts above paper white; else the whole bright half
};

// ---- the screen
// What the screen the window (Windows: its HWND) is on says. Unknown: only trying tells (Proton)
enum class Offer { Unknown, Yes, SwitchedOff, No };
Offer Offered(void *window);
// The screen, or what it offers, may be another than when Offered was last asked. Costs nothing to speak of
bool OfferStale(void *window);
// How bright the system shows an ordinary white while HDR is on, in nits: gamescope (a Steam Deck) 400, Windows about
// 200
float UsualPaper();
#ifdef __APPLE__
Look Fits(Look look); // For each picture: what the screen can show of it now
#endif

class Presenter {
public:
    virtual ~Presenter() = default;
    // Takes the window (a plain one, which nothing else has drawn to). False: with the reason
    virtual bool Open(void *window, std::string &why) = 0;
    // Where the next picture is to be written: width x height, the top row first, each pixel HDR10 (BT.2020, PQ, 10
    // bits a colour, red in the lowest). nullptr: not now (minimised), or `lost`
    virtual uint32_t *Begin(int width, int height) = 0;
    virtual void End(const Look &look) = 0; // shown
    // It can't be shown any more: the screen went or changed, HDR was switched off, the driver restarted
    bool lost = false;
    bool vsync = false; // Each picture waits for the screen
    // Tests: the surface as last shown, read back from it
    bool keep = false;
    std::vector<uint32_t> kept;
    int keptWidth = 0, keptHeight = 0;
};

std::unique_ptr<Presenter> MakePresenter();

// ---- the colours
// Every picture is one of these
enum Kind {
    kSdr = 0,   // The game's, or a plain shader's
    kHdr10 = 1, // A shader's own HDR: BT.2020, PQ
    kScRgb = 2, // The same, linear, 1.0 = 80 nits
};

// What the shader's `look` and `curve` are given
struct Numbers {
    // paper white; the game's own (far enough under the peak for its bright half to go somewhere)
    float paper, own, peak, gamma;
    float elbow, offset, wide;

    explicit Numbers(const Look &l) {
        peak = l.peak;
        paper = std::min(l.paper, peak);
        own = std::min(paper, peak / 1.5f);
        gamma = 2.2f * (1 + static_cast<float>(l.contrast - 5) * 0.06f);
        const float ratio = peak / own;
        elbow = ratio / (ratio - 1);
        offset = 1 - 0.5f * elbow / (elbow - 0.5f);
        wide = l.wide ? 1.0f : 0.0f;
        if (l.subtle) { // the picture as an SDR screen has it; a full white at this many times paper white (negative: subtle)
            own = paper;
            elbow = -(paper + (peak - paper) * 0.35f) / paper;
        }
    }
};

// The game's picture as RetroArch's HDR has it (its hdr shaders' inverse_tonemap.h and hdr10.h): dark to middle up to
// paper white, the bright half on to the peak. What is laid over it is plain: white = paper white, blended as an SDR
// screen would. Written the top row first (gl_FragCoord's y counts from the picture's top)
constexpr const char *kFragment = R"(
uniform sampler2D picture, overlay, layer, menu;
uniform vec4 at;     // the picture's place: x, y, width, height
uniform vec4 size;   // its size in its own pixels; its kind; 1: there is one
uniform vec4 has;    // overlay, layer, menu
uniform vec4 menuAt; // the menu's place
uniform vec4 look;   // paper white, the picture's own, peak, gamma
uniform vec4 curve;  // elbow (below 0: subtle, a full white's times paper white), offset, 1: stronger colours; 0
uniform vec4 screen; // the window's size
out vec4 colour;
const vec3 r2020 = vec3(0.6274040, 0.3292820, 0.0433136), g2020 = vec3(0.0690970, 0.9195400, 0.0113612), b2020 = vec3(0.0163916, 0.0880132, 0.8955950);
const vec3 gWide = vec3(0.0457456, 0.941777, 0.0124772), bWide = vec3(-0.00121055, 0.0176041, 0.983607);
const float m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
vec3 to2020(vec3 c) { return vec3(dot(c, r2020), dot(c, g2020), dot(c, b2020)); }
vec3 toWide(vec3 c) { return vec3(dot(c, r2020), dot(c, gWide), dot(c, bWide)); }
vec3 pq(vec3 nits) {
    vec3 y = pow(max(nits, vec3(0.0)) / 10000.0, vec3(m1));
    return pow((c1 + c2 * y) / (1.0 + c3 * y), vec3(m2));
}
vec3 nitsOf(vec3 e) {
    e = pow(max(e, vec3(0.0)), vec3(1.0 / m2));
    return 10000.0 * pow(max(e - c1, vec3(0.0)) / (c2 - c3 * e), vec3(1.0 / m1));
}
vec3 plain(vec3 c) { return to2020(pow(c, vec3(2.2))) * look.x; }
vec3 game(vec3 c) {
    vec3 lin = pow(clamp(c, 0.0, 1.0), vec3(look.w));
    float luma = dot(lin, vec3(0.2126, 0.7152, 0.0722));
    float s = clamp((luma - 0.35) / 0.65, 0.0, 1.0); // (subtle)
    lin *= curve.x < 0.0 ? 1.0 + (-curve.x - 1.0) * s * s : luma > 0.5 ? (curve.y + luma * curve.x / (curve.x - luma)) / luma : 1.0 / (1.0 - luma);
    vec3 nits = max(curve.z > 0.0 ? toWide(lin) : to2020(lin), vec3(0.0)) * look.y;
    float most = max(nits.r, max(nits.g, nits.b));
    return most > look.z ? nits * (look.z / most) : nits; // (its colour kept)
}
vec3 over(vec3 below, vec4 above) {
    if (above.a >= 1.0) return plain(above.rgb);
    return pow(mix(pow(max(below, vec3(0.0)), vec3(1.0 / 2.2)), pow(plain(above.rgb), vec3(1.0 / 2.2)), above.a), vec3(2.2));
}
void main() {
    vec3 nits = vec3(0.0), own = vec3(0.0);
    bool untouched = false; // (a shader's own numbers, kept to the last bit)
    vec2 uv = (gl_FragCoord.xy - at.xy) / at.zw;
    bool inside = uv.x >= 0.0 && uv.y >= 0.0 && uv.x < 1.0 && uv.y < 1.0;
    if (inside && size.w > 0.0) {
        // (sharp: the edge of a pixel is mixed over one of the window's, and a whole multiple is exact)
        vec2 t = uv * size.xy, seam = floor(t + 0.5);
        vec4 c = textureLod(picture, (seam + clamp((t - seam) * max(at.zw / size.xy, vec2(1.0)), -0.5, 0.5)) / size.xy, 0.0);
        if (size.z < 0.5) nits = game(c.rgb);
        else if (size.z < 1.5) { own = c.rgb; untouched = true; nits = nitsOf(own); }
        else nits = max(to2020(c.rgb * 80.0), vec3(0.0));
    }
    if (has.x > 0.0 && inside) {
        vec4 c = textureLod(overlay, uv, 0.0);
        if (c.a > 0.0) { nits = over(nits, c); untouched = false; }
    }
    if (has.y > 0.0) {
        vec4 c = textureLod(layer, gl_FragCoord.xy / screen.xy, 0.0);
        if (c.a > 0.0) { nits = over(nits, c); untouched = false; }
    }
    vec2 m = (gl_FragCoord.xy - menuAt.xy) / menuAt.zw;
    if (has.z > 0.0 && m.x >= 0.0 && m.y >= 0.0 && m.x < 1.0 && m.y < 1.0) {
        vec4 c = textureLod(menu, m, 0.0);
        if (c.a > 0.5) { nits = plain(c.rgb); untouched = false; } // (0: the game is to be seen there)
    }
    colour = vec4(untouched ? own : pq(nits), 1.0);
}
)";

// The surface's numbers as an SDR picture would have them, 8 bits a colour (to look at a test's picture on a plain
// screen)
std::vector<uint32_t> Preview(const std::vector<uint32_t> &pq, float paper);

} // namespace slughdr
