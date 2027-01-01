#include "slug_crt.h"
#include "metalslugxx_shade.h"
#ifdef __ANDROID__
#include "metalslugxx_extras.h"
#endif

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

#include <rex/cvar.h>
#include <rex/logging.h>
#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
#include <windows.h>
#endif

// (the one thing the shared code asks SDL for)
static const char* ProgramFolder() {
  static const std::string folder = [] {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const auto u = (std::filesystem::path(exe).parent_path() / "").u8string();
    return std::string(u.begin(), u.end());
  }();
  return folder.c_str();
}
#define SDL_GetBasePath ProgramFolder
#include "../shade/slug_shader_list.h"
#undef SDL_GetBasePath

REXCVAR_DEFINE_STRING(shader, "", "MSXX", "Tests: this RetroArch preset (.slangp), whatever the player chose");
int msxx_shape();  // (metalslugxx_wide.cpp) 0 = 16:9, 1 = 16:10, 2 = 4:3

namespace port {
// How many times larger than its picture a preset draws when it isn't the last: what its passes come to when the last
// of them says so (ScaleFX: 3), else twice (one made for the window's own size: a CRT, xBRZ)
int NaturalSize(std::string file) {
    namespace fs = std::filesystem;
    for (int deep = 0; deep < 8; deep++) {
        std::ifstream in(recomp::shaders::PathOf(file), std::ios::binary);
        std::map<std::string, std::string> values;
        std::string reference;
        for (std::string line; std::getline(in, line);) {
            const auto bare = [](std::string s) {
                const auto dull = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '"'; };
                while (!s.empty() && dull(s.back())) s.pop_back();
                while (!s.empty() && dull(s.front())) s.erase(s.begin());
                return s;
            };
            if (const size_t at = line.find("#reference"); at != std::string::npos) {
                reference = reference.empty() ? bare(line.substr(at + 10)) : reference;
            } else if (const size_t equals = line.find('='); equals != std::string::npos) {
                values[bare(line.substr(0, equals))] = bare(line.substr(equals + 1));
            }
        }
        if (!values.count("shaders") && !reference.empty()) {
            file = recomp::shaders::Utf8(recomp::shaders::PathOf(file).parent_path() / recomp::shaders::PathOf(reference));
            continue;
        }
        const int passes = std::atoi(values["shaders"].c_str());
        double size = 1;
        for (int i = 0; i < passes; i++) {
            const std::string n = std::to_string(i);
            const auto of = [&](const char *a, const char *b) { return values.count(a + n) ? values[a + n] : values[b + n]; };
            const std::string type = of("scale_type_y", "scale_type"), scale = of("scale_y", "scale");
            if (type.empty() || type == "source") {
                size *= scale.empty() ? 1 : std::atof(scale.c_str());
            } else {
                size = 0; // (the window's, or a size of its own)
            }
            if (i == passes - 1 && type.empty() && scale.empty()) {
                size = 0; // (RetroArch: the last pass draws at the window's size unless it says another)
            }
        }
        return size >= 1.5 ? std::clamp(static_cast<int>(std::lround(size)), 2, 8) : 2;
    }
    return 2;
}
}  // namespace port

namespace neogecomp {
void DrawMenuBesideOf(const recomp::Menu& menu, uint32_t* pixels, int width, int height) { DrawMenuBeside(menu, pixels, width, height); }
}  // namespace neogecomp

namespace metalslugxx {
namespace {
port::Shading g_shading;
neogecomp::ShaderList g_list;
neogecomp::Border g_border;
bool g_ready = false, g_wanted = false;
std::string g_settings;

void Follow(bool again) {
  g_wanted = g_list.Wanted();
  if (slug_crt_on()) g_wanted = {};  // (no shader on a CRT)
  if (g_wanted) g_list.LoadInto(g_shading, again);
  else g_shading.LoadList({});
}
}  // namespace

// The rule of all the games: a border only with 4:3, or where a wide picture leaves over a fiftieth of the window free at each side, and Picture size on Normal (Stretch to fill leaves it nothing), otherwise plain black (the game's own: msxx_black_border)
bool BorderOff() {
  if (slug_crt_on()) return true;
  rex::ui::PicturePlace at;
  return rex::cvar::GetFlagByName("present_integer_lines") != "0" ||
         (msxx_shape() != 2 && !(rex::ui::ShownPlace(at) && int(at.x) * 50 > int(at.window_width)));
}

void BorderNow() {  // (also while our menu holds the game: the row's words)
  if (g_border.off == BorderOff()) return;
  g_border.off = !g_border.off;
  ++g_border.version;
  g_list.stale = true;
}

void ReadShades() {
  const char* given = std::getenv("MSXX_SETTINGS");
  std::error_code e;
  const std::filesystem::path file = given && *given ? recomp::shaders::PathOf(given) : std::filesystem::absolute("settings.ini", e);
  g_settings = recomp::shaders::Utf8(file);
  g_border.own = true;
  g_border.off = BorderOff();
  g_list.open = [] { return g_wanted ? &g_shading : nullptr; };
  g_list.follow = Follow;
  g_list.border = &g_border;
#ifdef __ANDROID__
  g_list.addBorder = &TellAddBorder;
#endif
  std::string only = REXCVAR_GET(shader);
  if (!only.empty() && recomp::shaders::PathOf(only).is_relative()) only = ProgramFolder() + only;
  g_list.Read(g_settings, only);
  g_border.Read(g_settings);
  g_ready = true;
  Follow(false);
  if (!g_list.problem.empty()) REXLOG_WARN("shader: {}", g_list.problem);
}
void ShadeOnly(const std::string& file) {
  std::string only = file;
  if (!only.empty() && recomp::shaders::PathOf(only).is_relative()) only = ProgramFolder() + only;
  g_list.Read(g_settings, only);
  Follow(false);
}

void ShadeStep() {
  if (!g_ready) return;
  if (g_shading.Done()) {
    if (g_wanted) g_list.LoadInto(g_shading);  // (what became of them, and their settings)
    g_list.stale = true;
    if (!g_list.problem.empty()) REXLOG_WARN("shader: {}", g_list.problem);
  }
  BorderNow();
  // The border: two layers, for the game's scene (at 4:3 its sides are the game's own border) and for the rest, which is as wide as
  // the picture in every shape
  static rex::ui::PicturePlace was{};
  static int version = -1, shape = -1;
  rex::ui::PicturePlace at;
  if (!rex::ui::ShownPlace(at) || (at == was && version == g_border.version && shape == msxx_shape())) return;
  const bool none = !g_border.Value() && (version < 0 || !was.width);
  was = at;
  version = g_border.version;
  shape = msxx_shape();
  if (none) return;
  const auto layer = [&](float x, float w) {
    g_border.Frame(x, float(at.y), w, float(at.height), at.window_width, at.window_height, false);
    return g_border.pixels;
  };
  const bool beside = shape == 2 && at.width * 5 > at.height * 7;  // (the 640x480 picture is 4:3 as a whole)
  std::vector<uint32_t> scene = beside ? layer(at.x + at.width / 8.0f, at.width * 0.75f) : std::vector<uint32_t>();
  std::vector<uint32_t> other = layer(float(at.x), float(at.width));
  if (!beside) scene = other;
  REXLOG_INFO("border: {} in {}x{}, the picture {}x{} at {},{}", scene.empty() ? "none" : "drawn", at.window_width, at.window_height, at.width, at.height, at.x, at.y);
  rex::ui::SetWindowLayers(std::move(scene), std::move(other), at.window_width, at.window_height);
}
bool ShadeShown() { return (g_wanted && g_shading.Loaded()) || (g_border.Value() && !g_border.off); }

void ShadePages(recomp::MenuConfig& c) { g_list.Pages(c); }
void ShadeRows(recomp::MenuConfig& c, recomp::Menu& menu, size_t shader_row) {
  const recomp::FeatureInfo f = neogecomp::SlugShaderFeature();
  c.features[shader_row].description = f.description;
  c.features[shader_row].choices = f.choices;
  g_list.Rows(c, menu, shader_row);
}
void ShadeRefresh(recomp::MenuConfig& c, bool opening) { g_list.Refresh(c, opening); }
bool ShadeStale() {
  if (g_ready) BorderNow();
  return g_list.stale;
}
bool ShadeCommand(int id) { return g_list.Command(id); }
void ShadeReset() { g_list.Reset(); }
std::string ShadeTrouble() { return std::exchange(g_list.problem, std::string()); }
}  // namespace metalslugxx
