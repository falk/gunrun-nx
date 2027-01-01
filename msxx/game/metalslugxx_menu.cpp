// The in-game menu shared with the other games (../menu, recomp-common, GPL-3.0): Esc, the left stick's click, or Start
// and Back together. The game's own thread runs it: the game stands still in OnSwap (metalslugxx_options.cpp) while it is
// open. The window's thread only shows the finished picture and hands over the mouse.
// Settings changed here (or in the launcher) are kept in options.txt in the player's folder: name = value, one a line.
// A setting given on the command line goes before the file's.
#include "slug_crt.h"
#include "metalslugxx_menu.h"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/graphics/graphics_system.h>
#include <rex/input/input_system.h>
#include <rex/logging/macros.h>
#include <rex/options.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/presenter.h>

#include "../menu/menu.h"
#include "../menu/menu_buttons.h"
#include "metalslugxx_pads.h"
#include "metalslugxx_attack.h"
#include "../attack/slug_attack.h"
#include "../attack/slug_boss_late.h"
#include "metalslugxx_extras.h"
#include "metalslugxx_capture.h"
#include "metalslugxx_rows.h"
#include "metalslugxx_screenshot.h"
#include "metalslugxx_settings.h"
#include "metalslugxx_shade.h"
#ifdef __ANDROID__
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_version.h>
#include "slug_app.h"
#include "slug_finger.h"
#endif

REXCVAR_DEFINE_INT32(resume_countdown, 0, "Options", "Countdown after the menu, in seconds").range(0, 5);

namespace rex::ui { std::string HdrTrouble(); bool HdrShown(); }  // (d3d12_hdr.h)
namespace recomp { void MenuUsesPad(bool pad, bool select); }  // (menu.cpp)
namespace neogecomp { void DrawMenuBesideOf(const recomp::Menu& menu, uint32_t* pixels, int width, int height); }  // (metalslugxx_shade.cpp)
const char* msxx_makers_open();  // metalslugxx_own.cpp
namespace metalslugxx {
namespace {
using recomp::MenuRow;

MenuHost g_host;
int g_shape_next = kShape169;      // Screen shape for the next start (metalslugxx.ini)
std::atomic<bool> g_open{false};   // read by the window's thread
int g_makers = -1;  // "Open debug menu" among the commands
std::atomic<int> g_again{0};       // 1 start again, 2 start again for a Score attack, 3 at the soldier select, 4 for a Speedrun, 5 for a Boss Rush, 6 on for one against Mission 1's boss, 2's ...
bool g_box = false;                // the box at the end of a Score attack instead of the menu
std::map<std::string, std::string> g_kept;  // options.txt, with lines that are not ours

std::string Get(const Row& r) {
  if (!std::strcmp(r.setting, "widescreen")) return ShapeWord(g_shape_next);
  if (!std::strcmp(r.setting, "preset")) {
    const auto on = [](const char* name, const char* value) { return rex::cvar::GetFlagByName(name) == value; };
    if (!on("present_letterbox", "true")) return "4";
    if (g_shape_next == kShape43) return on("fps60", "true") ? "4" : "3";
    if (on("play_area", "1")) return on("fps60", "true") ? "4" : "2";
    return on("fps60", "true") ? "1" : "0";
  }
  if (!std::strcmp(r.setting, "picture_size"))
    return rex::cvar::GetFlagByName("present_letterbox") != "true" ? "1" : rex::cvar::GetFlagByName("present_integer_lines") != "0" ? "2" : "0";
  return rex::cvar::GetFlagByName(r.setting);
}
int Now(size_t i) {
  const Row& r = Rows()[i];
  const std::string v = Get(r);
  for (size_t k = 0; k < r.values.size(); ++k) if (r.values[k] == v) return int(k);
  return 0;
}
size_t RowAt(const char* setting) {
  size_t i = 0;
  while (i < Rows().size() && std::strcmp(Rows()[i].setting, setting)) ++i;
  return i;
}
void Keep() { WriteOptionsFile("options.txt", g_kept); }
void Set(size_t i, int value) {
  const Row& r = Rows()[i];
  if (!std::strcmp(r.setting, "shader")) return;  // (metalslugxx_shade.cpp)
  const std::string& v = r.values[size_t(value) < r.values.size() ? size_t(value) : 0];
  if (!std::strcmp(r.setting, "preset")) {
    if (value > 3) return;
    const auto put = [](const char* name, int choice) { if (Now(RowAt(name)) != choice) Set(RowAt(name), choice); };
    if (value == 3) put("widescreen", 2);
    else if (g_shape_next == kShape43) put("widescreen", GetSystemMetrics(SM_CXSCREEN) * 100 <= GetSystemMetrics(SM_CYSCREEN) * 168 ? 1 : 0);  // (what fits the screen)
    if (value < 3) put("play_area", value == 2);
    put("present_letterbox", 0);
    put("fps60", value == 1);
    return;
  }
  if (!std::strcmp(r.setting, "picture_size")) {
    Set(RowAt("present_letterbox"), value == 1);
    Set(RowAt("present_integer_lines"), value == 2);
    return;
  }
  // Stretch to fill or Integer scale, never both (the rule of all the games: launcher/shared/slug_either.h)
  for (const auto& [one, other] : {std::pair{"present_letterbox", "present_integer_lines"}, std::pair{"present_integer_lines", "present_letterbox"}})
    if (value && !std::strcmp(r.setting, one) && Now(RowAt(other))) Set(RowAt(other), 0);
  const bool wide = !std::strcmp(r.setting, "widescreen");
  if (wide) g_shape_next = ShapeOf(v, g_shape_next);  // for the next start; in metalslugxx.ini too
  else rex::cvar::SetFlagByName(r.setting, v);
  if (!std::strcmp(r.setting, "fullscreen") && g_host.fullscreen) g_host.fullscreen(v == "true");
  for (const char* over : {"fps_counter", "input_lag", "input_display", "boss_health"}) if (!std::strcmp(r.setting, over) && g_host.fps_counter) g_host.fps_counter(value != 0);
  if (value || wide) g_kept[r.setting] = v; else g_kept.erase(r.setting);
  Keep();
}

// What the window's thread shows, and what its mouse did
std::mutex g_shared;
std::vector<uint32_t> g_picture;
std::atomic<bool> g_through{false};
uint32_t g_width = 0, g_height = 0, g_version = 0;
struct MouseEvent { recomp::MenuMouse what; float x, y; };
std::vector<MouseEvent> g_mouse;

#ifdef __ANDROID__
// A finger on the menu (slug_finger.h, as in the other games): a tap is a click, sliding goes through the rows
float g_place[5] = {0, 0, 0, 0, 1};  // the window's size, and where the menu's picture is in it and how large (g_shared)
void Finger(int what, long long finger, float x, float y) {
  if (!g_open) return;
  std::lock_guard lock(g_shared);
  const float u = (x * g_place[0] - g_place[2]) / g_place[4], v = (y * g_place[1] - g_place[3]) / g_place[4];
  slug_finger(what, finger, u, v, float(g_height), [](int does, float px, float py) {
    static_assert(int(recomp::MenuMouse::Click) == SLUG_FINGER_TAPS && int(recomp::MenuMouse::WheelUp) == SLUG_FINGER_ROW_BEFORE && int(recomp::MenuMouse::WheelDown) == SLUG_FINGER_ROW_AFTER);
    if (g_mouse.size() < 64) g_mouse.push_back({recomp::MenuMouse(does), px, py});
    return 0;
  });
}
// The rows that mean nothing on a phone: the app always fills the screen, and Android stops the game when another app is in front
bool NotHere(const std::string& title) {
  for (const char* one : {"Full screen", "V-Sync", "Pause when you switch away", "Mute in the background", "Esc closes the game"}) if (title == one) return true;
  return false;
}
// HDR is hidden where the phone's screen has none, unless it was turned on: then its row says why the picture is the normal one
bool NoHdrHere() {
  const char* has = std::getenv("SLUG_HDR");
  return !(has && *has == '1') && rex::cvar::GetFlagByName("hdr") == "false";
}
}  // namespace
void TellTools(bool fast, bool stopped) {
  static int told = 0;
  const int now = (fast ? SLUG_APP_FAST : 0) | (stopped ? SLUG_APP_STOPPED : 0);
  if (now == told || !g_host.ui) return;
  told = now;
  g_host.ui([now] { slug_app_tell(SLUG_APP_TOOLS, now); });
}
void TellAddBorder() {
  if (g_host.ui) g_host.ui([] { slug_app_tell(SLUG_APP_BORDER, 1); });
}
namespace {
void TellApp(bool open) { slug_app_tell(SLUG_APP_MENU, open); }  // (only on the window's thread)
#endif

class MenuView : public rex::ui::ImGuiDialog {
 public:
  explicit MenuView(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* maker) : ImGuiDialog(drawer), maker_(maker) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (!g_open) return;
    {
      std::lock_guard lock(g_shared);
      if (version_ != g_version && g_width) {
        texture_ = maker_->CreateTexture(g_width, g_height, rex::ui::ImmediateTextureFilter::kLinear, false,
                                         reinterpret_cast<const uint8_t*>(g_picture.data()));
        version_ = g_version;
        width_ = float(g_width);
        height_ = float(g_height);
      }
    }
    if (!texture_) return;
    const float s = std::min(io.DisplaySize.x / width_, io.DisplaySize.y / height_);
    const ImVec2 a((io.DisplaySize.x - width_ * s) / 2, (io.DisplaySize.y - height_ * s) / 2);
    auto* list = ImGui::GetForegroundDrawList();
    if (!g_through) list->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 255));
    list->AddImage(reinterpret_cast<ImTextureID>(texture_.get()), a, ImVec2(a.x + width_ * s, a.y + height_ * s));
    const float x = (io.MousePos.x - a.x) / s, y = (io.MousePos.y - a.y) / s;
    std::lock_guard lock(g_shared);
#ifdef __ANDROID__
    const float place[] = {io.DisplaySize.x, io.DisplaySize.y, a.x, a.y, s};
    std::copy(std::begin(place), std::end(place), g_place);
#endif
    const auto add = [&](recomp::MenuMouse what) { if (g_mouse.size() < 64) g_mouse.push_back({what, x, y}); };
    if (x != x_ || y != y_) add(recomp::MenuMouse::Move);
    x_ = x;
    y_ = y;
    if (ImGui::IsMouseClicked(0)) add(recomp::MenuMouse::Click);
    if (ImGui::IsMouseClicked(1)) add(recomp::MenuMouse::Back);
    if (io.MouseWheel > 0) add(recomp::MenuMouse::WheelUp);
    if (io.MouseWheel < 0) add(recomp::MenuMouse::WheelDown);
  }

 private:
  rex::ui::ImmediateDrawer* maker_;
  std::unique_ptr<rex::ui::ImmediateTexture> texture_;
  uint32_t version_ = 0;
  float width_ = 0, height_ = 0, x_ = 0, y_ = 0;
};
std::unique_ptr<MenuView> g_view;  // window's thread only

recomp::Menu g_menu;
std::vector<uint32_t> g_under;  // the game's picture as it was

int g_named = 0;  // the device the menu's last line speaks of
void Configure(bool opening = true) {
  recomp::MenuConfig c;
  for (const Row& r : Rows()) c.features.push_back({r.shown.section, r.shown.name, r.shown.words, r.shown.choices});
  for (size_t i = 0; i < Rows().size(); ++i)  // (why the picture is the normal one though it is on)
    if (const std::string why = rex::ui::HdrTrouble(); !why.empty() && !std::strcmp(Rows()[i].setting, "hdr")) c.features[i].description = why;
  c.commands = {
      {"Video", CaptureRecording() ? "Stop the video" : "Record video", "Starts a video of your game with its sound. Choose this again to stop and save it. The picture is the game's own, without menus, shaders or anything else drawn over it. Keys: Alt+F12."},
      {"Video", "Save the replay", "Saves the last 30 seconds you played as a video. Needs Instant replay turned on first. Keys: Alt+Shift+F12."},
      {"Video", "Take a screenshot", "Saves the picture as a PNG. Key: F12."},
      {"Video", "Open the folder", "Opens the folder with your videos and screenshots. To delete one, delete its file there."},
      {"Game", "Score attack", "Get the highest score you can on one credit. For one player, from Mission 1. No continues or cheats. It's always "
                               "on Normal, with the game's own lives. Your best scores are kept. This leaves the game you're in."},
      {"Controls", "Set up buttons", "Shows a picture of the controls. Press the button you want for each one as it lights up, then try them out. Start "
                                     "keeps them. The launcher's Controllers page has the same buttons. They count instead of the game's own Controls page."},
      {"Controls", "Reset buttons", "Puts every key and gamepad button back to the default, for both players. Press it twice."},
      {"Training", "Frame advance", "Lets you study the game one picture at a time. This pauses it. Then O goes on to the next picture, and P plays on, unless you changed those hotkeys."},
      {"Training", "Start there", "Starts a new game right now, at the place picked in Mission and Start from, after the soldier select. You'll leave the game you're in."}};
  c.commands.insert(c.commands.begin() + 5, {"Game", SLUG_RUN_TITLE, SLUG_RUN_WORDS});  // (below Score attack)
  c.commands.push_back({SLUG_RUSH_TITLE, SLUG_RUSH_ALL, SLUG_RUSH_WORDS});
  for (const std::string& boss : slugboss::BossNames(slugboss::kXx)) c.commands.push_back({SLUG_RUSH_TITLE, boss, SLUG_RUSH_ONE_WORDS});
  g_makers = int(c.commands.size());
  c.commands.push_back({"Debug", "Open debug menu", "Works during a mission. A chooses, B goes back. The first row closes it."});
#ifdef __ANDROID__
  const bool no_hdr = NoHdrHere();
  for (auto& f : c.features) if (NotHere(f.title) || (no_hdr && (f.title == "HDR" || f.category == "HDR settings"))) f.category = kHidden;
  for (auto& one : c.commands) if (NotHere(one.title)) one.category = kHidden;
#endif
  c.value = [](size_t i) { return Now(i); };
  c.setValue = [](size_t i, int v) { Set(i, v); };
  c.defaultValue = [](size_t) { return 0; };
  for (const char* p : {"Game", "Display", "Audio", "Controls", "System", "Training", "Cheats"}) c.pages.push_back({p, "", "", true, {MenuRow::ResetPage}});
  c.pages.push_back({SLUG_RUSH_TITLE, "Game", SLUG_RUSH_PAGE_WORDS, false});
  c.pages.push_back({"Hit boxes", "Training", "What can hit what.", false, {MenuRow::ResetPage}});
  c.pages.push_back({"Debug", "Training", "The makers' own tools for testing the game.", false, {MenuRow::ResetPage}});
#ifdef __ANDROID__
  if (!no_hdr)
#endif
  c.pages.push_back({"HDR settings", "Display", "How bright and strong the HDR picture is.", false, {MenuRow::ResetPage}});
  // The rows' order on a page, by name; those not named come after them, and Reset all is last, below a line
  for (recomp::MenuPage& p : c.pages) {
    p.resetLast = true;
    if (p.name == "Training") p.order = {"Mission", "Start from", "Start there", "Frame advance", "Fast forward",
                                         "Fast forward speed", "Sound while fast forwarding", "Input display", "Debug", "Hit boxes"};
  }
  c.pages.push_back({"Video", "", "", true});
  c.pages.back().order = {CaptureRecording() ? "Stop the video" : "Record video", "Take a screenshot", "Instant replay", "Save the replay", "Open the folder"};
  c.offered = [](size_t i, int choice) { return i >= Rows().size() || std::strcmp(Rows()[i].setting, "preset") || choice != 4; };  // (Custom is what other choices make)
  c.tabs = {{"Game", {"Game"}}, {"Display", {"Display"}}, {"Audio", {"Audio"}}, {"Controls", {"Controls"}},
            {"System", {"System"}, {{MenuRow::ResetOptions}}}, {"Training", {"Training"}}, {"Cheats", {"Cheats"}}, {"Capture", {"Video"}}};
  c.bar = {{MenuRow::Reset, 0, "", "Restarts the game. It has already saved what you finished."}, {MenuRow::Quit}};
  // (the pad's words by its own marks)
  const int device = g_named = rex::options::device;
  c.confirmName = device == 2 ? "Enter or Cross" : device == 3 ? "Enter or B" : device == 4 ? "Enter or Bottom button" : "Enter or A";
  c.backName = device == 2 ? "Backspace or Circle" : device == 3 ? "Backspace or A" : device == 4 ? "Backspace or Right button" : "Backspace or B";
  c.tabsName = device == 2 ? "Q/E or L1/R1" : device == 3 ? "Q/E or L/R" : "Q/E or LB/RB";
  c.closeName = "Esc";
  ShadePages(c);
  ShadeRows(c, g_menu, RowAt("shader"));
  ShadeRefresh(c, opening);
  g_menu.Configure(std::move(c));
}

void Paint() {
  static std::vector<uint32_t> pixels;
  pixels = g_under;
  if (g_box) AttackDraw(pixels.data(), int(g_width), int(g_height));
  else if (SetupOpen()) SetupDraw(pixels, int(g_width), int(g_height));
  else neogecomp::DrawMenuBesideOf(g_menu, pixels.data(), int(g_width), int(g_height));
  // In HDR, and with a shader or a border, the game itself shows where the menu draws nothing, with its own brightness (when both have the same place)
  const bool through = !g_box && (rex::ui::HdrShown() || ShadeShown()) && rex::cvar::GetFlagByName("present_letterbox") == "true" &&
                       rex::cvar::GetFlagByName("present_integer_lines") == "0" && g_under.size() == pixels.size();
  for (size_t i = 0; i < pixels.size(); ++i) pixels[i] = through && pixels[i] == g_under[i] ? 0 : pixels[i] | 0xFF000000u;
  g_through = through;
  std::lock_guard lock(g_shared);
  if (pixels == g_picture) return;
  g_picture.swap(pixels);
  ++g_version;
}

bool Down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

// Held now: the menu's bits, and whether what opens and closes it is held
unsigned Held(bool* opener) {
  static const bool swapped = recomp::MenuConfirmEastFromEnvironment();
  static bool pad_was = false;
  unsigned keys = 0, pads = 0;
  if (!rex::options::away) {
    const auto key = [&](int k, unsigned bit) { if (Down(k)) keys |= bit; };
    key(VK_UP, recomp::kMenuUp); key(VK_DOWN, recomp::kMenuDown); key(VK_LEFT, recomp::kMenuLeft); key(VK_RIGHT, recomp::kMenuRight);
    if (!Down(VK_MENU)) key(VK_RETURN, recomp::kMenuConfirm);  // (Alt+Enter is full screen)
    key(VK_SPACE, recomp::kMenuConfirm); key(VK_BACK, recomp::kMenuBack);
    key('Q', recomp::kMenuTabPrev); key('E', recomp::kMenuTabNext); key(VK_DELETE, recomp::kMenuDefault);
    *opener |= Down(VK_ESCAPE) || Down(0x70);  // (F1)
    auto* input = static_cast<rex::input::InputSystem*>(g_host.runtime()->input_system());
    for (uint32_t user = 0; input && user < 2; ++user) {
      rex::input::X_INPUT_STATE s{};
      if (input->GetState(user, &s) != 0) continue;
      const uint16_t b = s.gamepad.buttons;
      const int x = int16_t(s.gamepad.thumb_lx), y = int16_t(s.gamepad.thumb_ly);
      using namespace rex::input;
      if (b & X_INPUT_GAMEPAD_DPAD_UP || y > 16000) pads |= recomp::kMenuUp;
      if (b & X_INPUT_GAMEPAD_DPAD_DOWN || y < -16000) pads |= recomp::kMenuDown;
      if (b & X_INPUT_GAMEPAD_DPAD_LEFT || x < -16000) pads |= recomp::kMenuLeft;
      if (b & X_INPUT_GAMEPAD_DPAD_RIGHT || x > 16000) pads |= recomp::kMenuRight;
      if (b & X_INPUT_GAMEPAD_A) pads |= swapped ? recomp::kMenuBack : recomp::kMenuConfirm;
      if (b & X_INPUT_GAMEPAD_B) pads |= swapped ? recomp::kMenuConfirm : recomp::kMenuBack;
      if (b & X_INPUT_GAMEPAD_X) pads |= recomp::kMenuDefault;
      if (b & X_INPUT_GAMEPAD_LEFT_SHOULDER) pads |= recomp::kMenuTabPrev;
      if (b & X_INPUT_GAMEPAD_RIGHT_SHOULDER) pads |= recomp::kMenuTabNext;
      const uint16_t chord = X_INPUT_GAMEPAD_START | X_INPUT_GAMEPAD_BACK;
      *opener |= (b & chord) == chord;  // (the keyboard's; a pad's: PadsChord)
    }
  }
  *opener |= !rex::options::away && PadsChord();
  if (keys) pad_was = false, rex::options::device = 0; else if (pads) pad_was = true;
  recomp::MenuUsesPad(pad_was, PadsSelect());
  return keys | pads;
}

bool OpenMenu() {
  auto* gs = static_cast<rex::graphics::GraphicsSystem*>(g_host.runtime()->graphics_system());
  rex::ui::RawImage image;
  if (!gs || !gs->presenter() || !gs->presenter()->CaptureGuestOutput(image) || !image.width) return false;
  g_under.resize(size_t(image.width) * image.height);
  for (uint32_t y = 0; y < image.height; ++y) std::memcpy(&g_under[size_t(y) * image.width], &image.data[y * image.stride], size_t(image.width) * 4);
  {
    std::lock_guard lock(g_shared);
    g_width = image.width;
    g_height = image.height;
    g_picture.clear();
    g_mouse.clear();
  }
  if (!g_box) {
    Configure();
    g_menu.Open();
    if (const std::string trouble = ShadeTrouble(); !trouble.empty()) g_menu.Note(trouble);
  }
  // the keyboard's keys are the menu's now, not a pad's
  rex::cvar::SetFlagByName("keyboard_mode", "false");
  PadsRaw(true);
  Paint();
  g_open = true;
  if (g_host.pointer) g_host.pointer(true);
  g_host.ui([] {
#ifdef __ANDROID__
    TellApp(true);
#endif
    if (!g_view && g_host.drawer && g_host.maker()) g_view = std::make_unique<MenuView>(g_host.drawer, g_host.maker());
  });
  REXLOG_INFO("menu: open");
  return true;
}
}  // namespace

// On a CRT (slug_crt.h). The window's thread and the menu's both speak to the program that switches the screen.
std::mutex g_crt;
std::atomic<bool> g_crt_lost{false};
bool g_crt_left = false;

// Another window is in front: the desktop has its own picture back until the game is in front again.
void CrtFocus(void* window, bool here) {
  if (!slug_crt_on() || rex::options::closing) return;
#ifdef _WIN32
  const HWND w = static_cast<HWND>(window);
  if (!here && !g_crt_left) {
    g_crt_left = true;
    ShowWindow(w, SW_MINIMIZE);
    std::lock_guard lock(g_crt);
    slug_crt_away();
  } else if (here && g_crt_left) {
    g_crt_left = false;
    std::lock_guard lock(g_crt);
    if (!slug_crt_back()) {
      g_crt_lost = true;
      return;
    }
    int x, y, wide, high;
    slug_crt_screen(&x, &y, &wide, &high);
    ShowWindow(w, SW_RESTORE);
    SetWindowPos(w, HWND_TOP, x, y, wide, high, SWP_FRAMECHANGED);
  }
#else
  (void)window;
#endif
}

bool CrtStep() {  // true: the game is about to start again
  std::unique_lock lock(g_crt, std::try_to_lock);
  if (!lock) return false;
  if (!g_open && slug_crt_asks()) {
    if (!OpenMenu()) return false;
    slug_crt_ask();
  }
  if (!g_crt_lost && !slug_crt_restart(g_open)) return false;
  g_again = 1;
  g_host.close();
  return true;
}

bool MenuStep() {
  using Clock = std::chrono::steady_clock;
  static Clock::time_point next{};
  static bool opener_was = true, leaving = false, keyboard = true;
  static recomp::MenuRepeat repeat;
  if (!g_host.runtime || rex::options::closing) return false;
  if (CrtStep()) return false;
  static bool away = false;
  if (std::exchange(away, rex::options::away || SetupOpen()) && !rex::options::away && !SetupOpen() && ButtonsAgain(g_kept)) Keep();
  if (!g_open && !leaving && Clock::now() < next) return false;
  const bool open = g_open;
  if (open && Clock::now() < next) return true;
  next = Clock::now() + std::chrono::milliseconds(16);
  bool opener = false;
  unsigned held = Held(&opener);
  // F11 and Alt+Enter: full screen, or the window again, and the row goes along (the window does Alt+Enter itself on Windows)
  static bool full_was = true;
  const bool full = !rex::options::away && !slug_crt_on() && (Down(0x7A) || (Down(VK_MENU) && Down(VK_RETURN)));
  if (full && !std::exchange(full_was, full)) Set(RowAt("fullscreen"), !Now(RowAt("fullscreen")));
  full_was = full;
  const std::string test = g_host.test.exchange(0) ? g_host.test_keys() : "";
  const bool pressed = opener && !opener_was;
  opener_was = opener;
  if (!open) {
    if (leaving) {  // the press that closed it is not the game's
      leaving = held || opener || PadsStartOrBack();
      if (leaving) return true;
      rex::cvar::SetFlagByName("keyboard_mode", keyboard ? "true" : "false");
      PadsRaw(false);
      REXLOG_INFO("menu: closed");
      return false;
    }
    static const bool asked = [] { const char* v = std::getenv("RECOMP_ESC_QUITS"); return v && *v == '1'; }();  // (GunRun --esc-quits)
    const bool escape = (pressed && Down(VK_ESCAPE)) || test.find('X') != std::string::npos;  // (X: a test's Esc)
    if (escape && (asked || rex::cvar::GetFlagByName("esc_quits") == "true")) {
      g_host.close();
      return false;
    }
    g_box = AttackBox();
    if (!g_box && !pressed && test.find('o') == std::string::npos) return false;
    keyboard = rex::cvar::GetFlagByName("keyboard_mode") == "true";
    repeat = {};
    repeat.m_held = held;
    return OpenMenu();
  }
  if (g_box) {
    const auto bits = [](unsigned h) {
      return uint32_t((h & recomp::kMenuUp ? 1 : 0) | (h & recomp::kMenuDown ? 2 : 0) | (h & recomp::kMenuLeft ? 4 : 0) |
                      (h & recomp::kMenuRight ? 8 : 0) | (h & recomp::kMenuConfirm ? 16 : 0));
    };
    int answer = AttackButtons(bits(held));
    for (const char k : test) {
      const char* at = std::strchr("udlrc", k);
      if (at && !answer) answer = AttackButtons(1u << (at - "udlrc")), AttackButtons(0);
    }
#ifdef __ANDROID__
    {  // (its two buttons are side by side at the bottom: Play again, Back to the title)
      std::lock_guard lock(g_shared);
      for (const MouseEvent& m : std::exchange(g_mouse, {})) {
        if (answer || m.what != recomp::MenuMouse::Click || m.y < float(g_height) / 2) continue;
        AttackButtons(m.x < float(g_width) / 2 ? 4 : 8);
        AttackButtons(0);
        answer = AttackButtons(16);
        AttackButtons(0);
      }
    }
#endif
    if (answer) {
      g_again = answer != 1 ? 1 : AttackRush() ? 5 + AttackOnly() : AttackTimed() ? 4 : 2;
      REXLOG_INFO("score attack: {}", answer == 1 ? "play again" : "back to the title");
      g_host.close();
    }
    Paint();
    return true;
  }
  if (SetupOpen()) {
    std::vector<MouseEvent> mouse;
    {
      std::lock_guard lock(g_shared);
      mouse.swap(g_mouse);
    }
    for (const MouseEvent& m : mouse)
      if (m.what == recomp::MenuMouse::Move || m.what == recomp::MenuMouse::Click || m.what == recomp::MenuMouse::Back)
        SetupMouse(m.what != recomp::MenuMouse::Move, m.what == recomp::MenuMouse::Back, m.x, m.y);
    if (!SetupStep(g_kept)) {
      Keep();
      g_menu.Note(SetupChanged() ? "Your buttons are set." : "Your buttons are as they were.");
      repeat = {};
      repeat.m_held = held;
    }
    Paint();
    return true;
  }
  recomp::Menu::Chosen chosen = g_menu.Buttons(repeat.Step(held));
  const auto also = [&](const recomp::Menu::Chosen& c) { if (c.kind != recomp::Menu::Chosen::None) chosen = c; };
  for (const char k : test) {
    const char* at = std::strchr("udlrcbpnx", k);
    if (at) also(g_menu.Buttons(1u << (at - "udlrcbpnx")));
  }
  std::vector<MouseEvent> mouse;
  {
    std::lock_guard lock(g_shared);
    mouse.swap(g_mouse);
  }
  for (const MouseEvent& m : mouse) also(g_menu.Mouse(m.what, m.x, m.y));
  switch (chosen.kind) {
    case recomp::Menu::Chosen::Quit: g_host.close(); break;
    case recomp::Menu::Chosen::Command:
      if (ShadeCommand(chosen.id)) break;
      if (chosen.id == 6) { SetupButtons(); Paint(); return true; }
      if (chosen.id == 7) {
        static Clock::time_point asked{};
        if (Clock::now() - asked > std::chrono::seconds(5)) {
          asked = Clock::now();
          g_menu.Note("Press it again to put both players' buttons back.");
        } else {
          asked = {};
          ResetButtons(g_kept);
          Keep();
          g_menu.Note("Both players' buttons are back as they first were.");
        }
        Paint();
        return true;
      }
      if (chosen.id == 8) StartAdvance();
      if (chosen.id == 9) g_again = 3, g_host.close();
      if (int(chosen.id) == g_makers) {
        if (const char* no = msxx_makers_open()) {
          g_menu.Note(no);
          Paint();
          return true;
        }
      }
      if (chosen.id == 0) CaptureVideo();
      if (chosen.id == 1) CaptureLast();
      if (chosen.id == 2) CaptureShot();
      if (chosen.id == 4) g_again = 2, g_host.close();
      if (chosen.id == 5) g_again = 4, g_host.close();
      if (chosen.id >= 10 && int(chosen.id) != g_makers) g_again = 5 + chosen.id - 10, g_host.close();
#ifdef __ANDROID__
      if (chosen.id == 3) g_host.ui([] { slug_app_tell(SLUG_APP_GALLERY, 1); });  // (the phone's own app for pictures)
#else
      if (chosen.id == 3) CaptureFolder();
#endif
      else g_menu.Close();
      break;
    case recomp::Menu::Chosen::Reset: g_again = 1; g_host.close(); break;
    case recomp::Menu::Chosen::ResetOptions:
      for (size_t i = 0; i < Rows().size(); ++i) if (Now(i)) Set(i, 0);
      ShadeReset();
      break;
    default: break;
  }
  if (pressed) g_menu.Close();
  if (g_menu.IsOpen()) {
    if (ShadeStale() || g_named != rex::options::device) {
      Configure(false);
      if (const std::string trouble = ShadeTrouble(); !trouble.empty()) g_menu.Note(trouble);
    }
    Paint();
    return true;
  }
  g_open = false;
  leaving = true;
  if (const int s = REXCVAR_GET(resume_countdown); s && g_host.fps_counter) {
    StartCountdown(s);
    g_host.fps_counter(true);
  }
  g_host.ui([] {
#ifdef __ANDROID__
    TellApp(false);
#endif
    g_view.reset();
  });
  if (g_host.pointer) g_host.pointer(false);
  return true;
}

void StartMenu(MenuHost host, int shape) {
  g_host.runtime = host.runtime; g_host.ui = host.ui; g_host.close = host.close; g_host.maker = host.maker;
  g_host.fullscreen = host.fullscreen; g_host.fps_counter = host.fps_counter; g_host.pointer = host.pointer; g_host.drawer = host.drawer;
  if (g_host.pointer) g_host.pointer(false);
  g_shape_next = shape;
#ifdef __ANDROID__
  rex::options::on_finger = &Finger;
#endif
}
void EndMenu() { g_view.reset(); }
int MenuShape() { return g_shape_next; }
void MenuTest(const std::string& keys) { g_host.Test(keys); }
bool MenuShot(const std::string& file) {
  rex::ui::RawImage image;
  {
    std::lock_guard lock(g_shared);
    if (!g_open || g_picture.empty()) return false;
    image.width = g_width;
    image.height = g_height;
    image.stride = size_t(g_width) * 4;
    image.data.resize(g_picture.size() * 4);
    std::memcpy(image.data.data(), g_picture.data(), image.data.size());
  }
  return WritePicture(file, image);
}

void LoadOptions() {
  if (const char* begin = std::getenv("MSXX_BEGIN"); begin && *begin == '1') rex::cvar::SetFlagByName("to_select", "true");
  if (const char* attack = std::getenv("MSXX_ATTACK")) rex::cvar::SetFlagByName("score_attack", attack);
  if (const char* run = std::getenv("MSXX_SPEEDRUN")) rex::cvar::SetFlagByName("speedrun", run);
  if (const char* rush = std::getenv("MSXX_BOSSRUSH")) rex::cvar::SetFlagByName("boss_rush", rush);
  if (const char* one = std::getenv("MSXX_BOSS")) rex::cvar::SetFlagByName("boss_rush_mission", one);
  g_kept = ReadOptionsFile("options.txt");
  if (const auto fill = g_kept.find("present_letterbox"); fill != g_kept.end() && fill->second == "false") g_kept.erase("present_integer_lines");  // never both
  ReadPads(g_kept);
  if (const auto who = g_kept.find("pad_players"); who != g_kept.end()) rex::cvar::SetFlagByName("pad_players", who->second);
  if (const auto wide = g_kept.find("widescreen"); wide != g_kept.end()) {
    LoadConfig();
    SetShape(ShapeOf(wide->second, config().shape));
  }
  for (const auto& [name, value] : g_kept) {
    for (const Row& r : Rows()) {
      if (name != r.setting || !std::strcmp(r.setting, "widescreen") || !std::strcmp(r.setting, "shader") || !std::strcmp(r.setting, "preset") || !std::strcmp(r.setting, "picture_size")) continue;
      if (rex::cvar::GetFlagByName(name) == r.values[0]) rex::cvar::SetFlagByName(name, value);
    }
  }
}

// "Reset game": the launcher starts it again when it gave a file to say so in; without the launcher it starts itself.
void StartAgain() {
  if (!g_again) return;
  if (const char* file = std::getenv("MSXX_AGAIN_FILE"); file && *file) {
#ifdef __ANDROID__
    // (Setup.java: the number tells the first screen to start it again, the word below says how)
    if (const char* app = std::getenv("GUNRUN_AGAIN")) std::ofstream(app, std::ios::trunc) << (g_again == 2 ? 78 : g_again == 4 ? 80 : 77);
#endif
    if (g_again > 5) return void(std::ofstream(file, std::ios::trunc) << "bossrush" << g_again - 5 << "\n");
    std::ofstream(file, std::ios::trunc) << (g_again == 2 ? "attack\n" : g_again == 4 ? "speedrun\n" : g_again == 5 ? "bossrush\n" : g_again == 3 ? "begin\n" : "again\n");
    return;
  }
  SetEnvironmentVariableA("MSXX_BEGIN", g_again == 3 ? "1" : "0");
  SetEnvironmentVariableA("MSXX_SPEEDRUN", g_again == 4 ? "true" : "false");
  SetEnvironmentVariableA("MSXX_BOSSRUSH", g_again >= 5 ? "true" : "false");
  SetEnvironmentVariableA("MSXX_BOSS", std::to_string(std::max(g_again - 5, 0)).c_str());
  SetEnvironmentVariableA("MSXX_ATTACK", g_again == 2 ? "true" : "false");  // goes before the command line's
  SetEnvironmentVariableA("MSXX_WAIT", std::to_string(GetCurrentProcessId()).c_str());
  STARTUPINFOW start{sizeof start};
  PROCESS_INFORMATION made{};
  std::wstring line = GetCommandLineW();
  if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &made)) {
    CloseHandle(made.hThread);
    CloseHandle(made.hProcess);
  }
}
void WaitForOld() {
  const char* id = std::getenv("MSXX_WAIT");
  if (!id) return;
  if (HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, DWORD(std::atoi(id)))) {
    WaitForSingleObject(old, 15000);
    CloseHandle(old);
  }
  SetEnvironmentVariableA("MSXX_WAIT", nullptr);
}
}  // namespace metalslugxx
