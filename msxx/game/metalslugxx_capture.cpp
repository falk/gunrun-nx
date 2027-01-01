#include "metalslugxx_capture.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/graphics/graphics_system.h>
#include <rex/logging/macros.h>
#include <rex/options.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/presenter.h>

#include "../capture/slug_capture.h"

REXCVAR_DEFINE_BOOL(capture_keep, false, "Options", "Instant replay");
REXCVAR_DECLARE(int32_t, audio_filter_hz);
REXCVAR_DECLARE(int32_t, screenshot_key);
REXCVAR_DECLARE(int32_t, debug_key);
const char* msxx_makers_open();  // metalslugxx_own.cpp

namespace metalslugxx {
namespace {
using Clock = std::chrono::steady_clock;
constexpr size_t kBlock = 256, kFrame = 800;  // samples: one block of the console's, a 60th of a second
std::function<rex::Runtime*()> g_runtime;
std::function<void(std::function<void()>)> g_ui;
rex::ui::ImGuiDrawer* g_drawer = nullptr;

// The game plays through several outputs at once: they are added up, each block at its place in time.
std::mutex g_lock;
struct Output { const void* id; uint64_t at; Clock::time_point last; };
std::vector<Output> g_outputs;
std::vector<float> g_mix;   // from sample g_from on, two channels
uint64_t g_from = 0;

void Sound(const void* stream, const float* pcm) {
  std::lock_guard lock(g_lock);
  const auto now = Clock::now();
  uint64_t top = g_from;
  for (const Output& o : g_outputs) top = std::max(top, o.at);
  auto it = std::find_if(g_outputs.begin(), g_outputs.end(), [&](const Output& o) { return o.id == stream; });
  if (it == g_outputs.end()) it = g_outputs.insert(g_outputs.end(), {stream, top, now});
  if (it->at < g_from) it->at = g_from;
  it->last = now;
  const size_t at = size_t(it->at - g_from) * 2;
  if (at > 48000 * 2 * 4) return;  // nobody takes it
  if (g_mix.size() < at + kBlock * 2) g_mix.resize(at + kBlock * 2);
  if (pcm) for (size_t i = 0; i < kBlock * 2; ++i) g_mix[at + i] += pcm[i];
  it->at += kBlock;
}
// Whole 60ths of a second that every output has given
int Take(std::vector<int16_t>& out) {
  std::lock_guard lock(g_lock);
  const auto now = Clock::now();
  std::erase_if(g_outputs, [&](const Output& o) { return now - o.last > std::chrono::milliseconds(200); });
  if (g_outputs.empty()) return 0;
  uint64_t ready = ~uint64_t(0);
  for (const Output& o : g_outputs) ready = std::min(ready, o.at);
  if (ready < g_from + kFrame) return 0;
  const size_t n = size_t(ready - g_from) / kFrame, samples = n * kFrame * 2;
  out.resize(samples);
  for (size_t i = 0; i < samples; ++i) out[i] = int16_t(std::clamp(std::lround(g_mix[i] * 32767.0f), -32768l, 32767l));
  g_mix.erase(g_mix.begin(), g_mix.begin() + std::ptrdiff_t(samples));
  g_from += n * kFrame;
  return int(n);
}
bool Picture(rex::ui::RawImage& image) {
  auto* gs = static_cast<rex::graphics::GraphicsSystem*>(g_runtime()->graphics_system());
  return gs && gs->presenter() && gs->presenter()->CaptureGuestOutput(image) && image.width;
}

class Sign : public rex::ui::ImGuiDialog {  // "REC 0:12" and the notes; there only while there is something to say
 public:
  explicit Sign(rex::ui::ImGuiDrawer* d) : ImGuiDialog(d) {}
  std::string words;
  bool Passive() const override { return true; }

 protected:
  void OnDraw(ImGuiIO& io) override {
    std::string s = words;
    if (cap_recording()) {
      char t[32];
      std::snprintf(t, sizeof t, "REC %d:%02d", cap_seconds() / 60, cap_seconds() % 60);
      s = s.empty() ? t : std::string(t) + "   " + s;
    }
    if (s.empty()) return;
    const ImVec2 size = ImGui::CalcTextSize(s.c_str());
    auto* list = ImGui::GetForegroundDrawList();
    const ImVec2 a(io.DisplaySize.x - size.x - 24, 10);
    list->AddRectFilled(ImVec2(a.x - 8, a.y - 5), ImVec2(a.x + size.x + 8, a.y + size.y + 5), IM_COL32(0, 0, 0, 150), 4);
    list->AddText(a, cap_recording() ? IM_COL32(255, 110, 90, 255) : IM_COL32(255, 255, 255, 255), s.c_str());
  }
};
std::unique_ptr<Sign> g_sign;  // window's thread
}  // namespace

void StartCapture(std::function<rex::Runtime*()> runtime, std::function<void(std::function<void()>)> ui, rex::ui::ImGuiDrawer* drawer) {
  g_runtime = std::move(runtime);
  g_ui = std::move(ui);
  g_drawer = drawer;
  cap_init("Recordings", "Metal Slug XX", 1);
}

void CaptureStep() {
  if (!g_runtime) return;
  static bool sound = false;
  cap_keep(REXCVAR_GET(capture_keep));
  const bool on = !cap_idle();
  if (on != sound) {
    sound = on;
    std::lock_guard lock(g_lock);
    g_outputs.clear();
    g_mix.clear();
    rex::options::on_sound = on ? &Sound : nullptr;
  }
  if (on) {
    static std::vector<int16_t> pcm;
    static rex::ui::RawImage image;
    if (const int n = Take(pcm); n && Picture(image)) {
      const int hz = REXCVAR_GET(audio_filter_hz);
      cap_frame(reinterpret_cast<const uint32_t*>(image.data.data()), int(image.width), int(image.height), int(image.stride / 4),
                pcm.data(), size_t(n) * kFrame, n, hz >= 6500 ? 1 : hz >= 1000 ? 2 : 0);
    }
  }
  // the sign
  static std::string words;
  static Clock::time_point until{};
  static bool there = false;
  if (const char* note = cap_note()) {
    words = note;
    until = Clock::now() + std::chrono::seconds(3);
    REXLOG_INFO("capture: {}", words);
  } else if (!words.empty() && Clock::now() > until) {
    words.clear();
  }
  const bool want = cap_recording() || !words.empty();
  static std::string said;
  if (want != there || words != said) {
    there = want;
    said = words;
    g_ui([want, w = words] {
      if (!want) g_sign.reset();
      else if (!g_sign) g_sign = std::make_unique<Sign>(g_drawer);
      if (g_sign) g_sign->words = w;
    });
  }
}

void CaptureKeys() {
  static bool was = false;
  const auto down = [](int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; };
  const bool now = down(REXCVAR_GET(screenshot_key)) && !rex::options::away;
  if (now && !was) {
    if (!down(VK_MENU)) CaptureShot();
    else if (down(VK_SHIFT)) CaptureLast();
    else CaptureVideo();
  }
  was = now;
  // The Debug menu hotkey: as the row Open debug menu, or why not
  static bool makers_was = false;
  const int key = REXCVAR_GET(debug_key);
  const bool makers = key && down(key) && !rex::options::away;
  if (makers && !std::exchange(makers_was, makers))
    if (const char* no = msxx_makers_open()) cap_say(no);
  makers_was = makers;
}
void CaptureVideo() { cap_video(); }
void CaptureLast() { cap_last(); }
void CaptureShot() {
  rex::ui::RawImage image;
  if (Picture(image)) cap_shot(reinterpret_cast<const uint32_t*>(image.data.data()), int(image.width), int(image.height), int(image.stride / 4));
}
void CaptureFolder() {
  const std::string f = cap_folder();
  wchar_t w[MAX_PATH] = L"", full[MAX_PATH] = L"";
  MultiByteToWideChar(CP_UTF8, 0, f.c_str(), -1, w, MAX_PATH);
  GetFullPathNameW(w, MAX_PATH, full, nullptr);
  ShellExecuteW(nullptr, L"open", full, nullptr, nullptr, SW_SHOWNORMAL);
}
bool CaptureRecording() { return cap_recording() != 0; }
void EndCapture() {
  rex::options::on_sound = nullptr;
  g_sign.reset();
  cap_end();
}
}  // namespace metalslugxx
