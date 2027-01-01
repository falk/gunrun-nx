#include "metalslugxx_attack.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/logging/macros.h>
#include <rex/options.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include "../attack/hud.h"
#include "../attack/slug_attack.h"
#include "../attack/slug_boss_late.h"
#include "metalslugxx_settings.h"

REXCVAR_DECLARE(bool, rapid_fire);
REXCVAR_DECLARE(bool, boss_health);
REXCVAR_DECLARE(int32_t, play_area);
REXCVAR_DEFINE_BOOL(score_attack, false, "Options", "Score attack: the next game is a run for the best score");
REXCVAR_DEFINE_BOOL(speedrun, false, "Options", "Speedrun: the next game is a run against the clock");
REXCVAR_DEFINE_BOOL(boss_rush, false, "Options", "Boss Rush: the next game is the missions' bosses against the clock");
REXCVAR_DEFINE_INT32(boss_rush_mission, 0, "Options", "Boss Rush: against this mission's boss alone (0: all)").range(0, 7);
REXCVAR_DECLARE(int32_t, start_difficulty);
REXCVAR_DECLARE(int32_t, lives);

namespace metalslugxx {
namespace {
// kind of game: 1 = normal, 8 = attract demo, 0 = menus. Status of a player: 2 plays, 3 at the CONTINUE count, 5 out, 0 none.
constexpr uint32_t kKind = 0x82DD00E0, kStatus1 = 0x82CF1CFD, kStatus2 = 0x82CF1CFE, kReplay = 0x82D30330, kScore = 0x82D74770, kSteps = 0x82CF1954;
constexpr uint32_t kState1 = 0x82BD3E58 + 0xC0, kShell = 0x82D41B40;  // player 1's state (+0 the soldier); the game's settings (+657 its Auto Fire)

std::function<void(std::function<void()>)> g_ui;
rex::ui::ImGuiDrawer* g_drawer = nullptr;
bool g_two = false;

class Sign : public rex::ui::ImGuiDialog {  // "BEST 123,400", bottom left
 public:
  explicit Sign(rex::ui::ImGuiDrawer* d) : ImGuiDialog(d) {}
  std::string words;
  bool Passive() const override { return true; }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (words.empty()) return;
    const ImVec2 size = ImGui::CalcTextSize(words.c_str()), a(24, io.DisplaySize.y - size.y - 12);
    auto* list = ImGui::GetForegroundDrawList();
    list->AddRectFilled(ImVec2(a.x - 8, a.y - 5), ImVec2(a.x + size.x + 8, a.y + size.y + 5), IM_COL32(0, 0, 0, 150), 4);
    list->AddText(a, IM_COL32(255, 220, 90, 255), words.c_str());
  }
};
std::unique_ptr<Sign> g_sign;  // the window's thread

bool g_left = false;  // the game is at its main menu again
bool g_soldier_known = false;  // this run's (false: a new run)
uint32_t R32(const uint8_t* m, uint32_t a) { return uint32_t(m[a]) << 24 | m[a + 1] << 16 | m[a + 2] << 8 | m[a + 3]; }
uint32_t Score(const uint8_t* m) {  // two decimal digits a byte, the lowest first
  uint32_t v = 0;
  for (int i = 3; i >= 0; --i) v = v * 100 + (m[kScore + i] >> 4) * 10 + (m[kScore + i] & 15);
  return v;
}
std::mutex g_clock_lock;
std::string g_clock;
uint32_t g_clock_colour = 0;

// Boss health bar (slug_boss_late.h)
slugboss::Look g_boss;
void BossStep(const uint8_t* m) {
  static slugboss::LateFight fight;
  slugboss::Look now;
  if (slugattack::BossBar(REXCVAR_GET(boss_health)) && m[kKind] == 1 && !R32(m, kReplay))
    now = fight.Step(slugboss::kXx, m[0x82D29B77] + 1, 255, false, [m](int i, uint32_t& step, int& left) {
      const uint32_t o = 0x82D7D6A0 + uint32_t(i) * 196;
      step = R32(m, o + 8);
      left = int16_t(R32(m, o + 140) >> 16);
    });
  else
    fight.Lost();
  if (static const bool log = std::getenv("MSXX_LIFE"); log && (now.fight != g_boss.fight || now.full != g_boss.full))
    std::printf("LIFE BAR %u mission %d %s %d of %d\n", R32(m, kSteps), m[0x82D29B77] + 1, now.fight ? "on" : "off", now.health, now.full);
  std::lock_guard lock(g_clock_lock);
  g_boss = now;
}

// The clock of a Speedrun (slug_timer.h): what this moment is
slugtimer::Look LookAt(const uint8_t* m) {
  constexpr uint32_t kMission = 0x82D29B77, kPlayer = 0x82BD3E58;
  slugtimer::Look look;
  if (m[kKind] != 1 || m[kKind + 4] == 0xFF || R32(m, kReplay)) return look;
  look.plays = m[kStatus1] == 2;
  look.asked = m[kStatus1] == 3;
  // The mission's state, a byte 3 to 6 have too: bit 1 the player may act
  const uint32_t state = m[0x82D744AD];
  // (his +36, bit 7: his feet are on the ground)
  look.lands = m[kMission] == 0 && state & 2 && look.plays && m[kPlayer + 36] & 0x80;
  // The last boss, second form: the object with its own step has no health left and the game's mark for it
  for (uint32_t o = 0x82D7D6A0; m[kMission] == 6 && !look.beaten && o < 0x82D7D6A0 + 255 * 196; o += 196)
    look.beaten = R32(m, o + 8) == 0x823BCC40 && m[o + 37] & 0x80 && int16_t(R32(m, o + 140) >> 16) <= 0;
  return look;
}

// Tests: everything with 40 hit points or more, a line whenever it is new, loses some or goes
void LifeLog(const uint8_t* m) {
  static std::map<uint32_t, std::pair<uint32_t, int>> was;
  for (uint32_t o = 0x82D7D6A0; o < 0x82D7D6A0 + 255 * 196; o += 196) {
    const uint32_t name = R32(m, o + 8) ? 1 + R32(m, o + 8) / 0x4000 : 0;  // (what it is: about where its steps are)
    const int life = int16_t(R32(m, o + 140) >> 16);
    const auto w = was.find(o);
    const bool known = w != was.end() && w->second.first == name;
    if (!name || (!known && life < 40 && life >= -1)) {
      if (w != was.end()) std::printf("LIFE %u %08X gone at %d\n", R32(m, kSteps), o, w->second.second), was.erase(w);
      continue;
    }
    if (known && w->second.second == life) continue;
    std::printf("LIFE %u mission %d %08X kind %08X step %08X life %d flags %02X parent %08X\n", R32(m, kSteps), m[0x82D29B77] + 1, o, name, R32(m, o + 8), life, m[o + 37], R32(m, o + 4));
    was[o] = {name, life};
  }
  std::fflush(stdout);
}

void Show(const std::string& words) {
  static std::string shown;
  if (words == shown || !g_ui) return;
  shown = words;
  REXLOG_INFO("score attack: {}", words);
  g_ui([words] {
    if (words.empty()) return g_sign.reset();
    if (!g_sign) g_sign = std::make_unique<Sign>(g_drawer);
    g_sign->words = words;
  });
}
}  // namespace

void StartAttack(std::function<void(std::function<void()>)> ui, rex::ui::ImGuiDrawer* drawer) {
  g_ui = std::move(ui);
  g_drawer = drawer;
  const int run = REXCVAR_GET(boss_rush) ? slugattack::kBossRush + REXCVAR_GET(boss_rush_mission) : REXCVAR_GET(speedrun) ? slugattack::kSpeedrun : REXCVAR_GET(score_attack) ? slugattack::kScoreRun : -1;
  if (run < 0) return;
  _putenv_s("SLUG_ATTACK_KIND", config().shape == kShape43 ? "area=original shape=4:3" : (std::string(REXCVAR_GET(play_area) == 1 ? "area=original" : "area=full") + (config().shape == kShape1610 ? " shape=16:10" : " shape=16:9")).c_str());
  g_soldier_known = g_left = false;
  const int one = std::max(run - slugattack::kBossRush, 0);  // the boss's mission
  slugattack::Begin(".", run, one ? slugboss::BossNames(slugboss::kXx)[one - 1] : "");
  const int level = REXCVAR_GET(start_difficulty), lives = REXCVAR_GET(lives);
  slugattack::Rules(level == 1 ? "Beginner" : level == 2 ? "Hard" : "Normal", lives ? std::to_string(lives) : "The game's");
  g_sign = std::make_unique<Sign>(g_drawer);  // now: made during the very first picture, the window's and the drawing thread wait for each other
}
void EndAttack() {
  slugattack::Leave();  // (closed in the middle of a run: the score so far counts)
  g_sign.reset();
}
void AttackStep(const uint8_t* m) {
  if (static const bool log = std::getenv("MSXX_LIFE"); log) LifeLog(m);
  BossStep(m);
  if (!slugattack::On()) return;
  const int kind = m[kKind], one = m[kStatus1];
  const bool replay = m[kReplay] || m[kReplay + 1] || m[kReplay + 2] || m[kReplay + 3];
  if (kind == 1 && m[kStatus2] == 2) g_two = true;
  if (kind != 1) g_two = false;
  if (slugattack::Timed()) {
    slugattack::Time(R32(m, kSteps), LookAt(m), 30);
    slugattack::Fights(R32(m, kSteps), LookAt(m), BossNow(), m[0x82D29B77] + 1, 7, 30);
    std::lock_guard lock(g_clock_lock);
    g_clock = slugattack::Clock(), g_clock_colour = slugattack::ClockColor();
  }
  if (!slugattack::Over()) {
    const bool playing = !g_left && kind == 1 && one == 2 && !replay && !g_two;
    if (playing) {
      static const char* const names[] = {"Marco", "Tarma", "Eri", "Fio", "Ralf", "Clark", "Leona"};
      const uint32_t state = R32(m, kState1);
      // The one played for a second is the run's: the byte is 0 (Marco) for a moment at the start and after the last life
      static int who = -1, steps = 0;
      static bool settled = false;
      if (!g_soldier_known) who = -1, steps = 0, settled = false, g_soldier_known = true;
      if (const int now = state ? m[state] : 255; !settled && now < 7) {
        steps = std::exchange(who, now) == now ? steps + 1 : 0;
        slugattack::Soldier(names[now]);
        if (steps >= 30) {
          settled = true;
          REXLOG_INFO("score attack: soldier {}", names[now]);
        }
      }
      slugattack::Used(REXCVAR_GET(rapid_fire), false);
    }
    slugattack::Step(g_left ? 3 : one == 2 ? 1 : one == 3 ? 2 : 3, kind == 1 && !g_left ? 2 : 1, playing, Score(m), false);
  }
  const auto hold = slugattack::Held();
  rex::options::pads_off = (hold.start || hold.all ? 1 : 0) | 2;
  Show(slugattack::Over() ? std::string() : g_two ? slugattack::Rush() ? "A BOSS RUSH IS FOR ONE PLAYER" : slugattack::Timed() ? "A SPEEDRUN IS FOR ONE PLAYER" : "SCORE ATTACK IS FOR ONE PLAYER" : slugattack::Readout());
}
void AttackLeft() { g_left = true; }
bool AttackOn() { return slugattack::On(); }
bool AttackTimed() { return slugattack::Timed(); }
bool AttackRush() { return slugattack::Rush(); }
int AttackOnly() { return slugattack::Only(); }
slugboss::Look BossNow() {
  std::lock_guard lock(g_clock_lock);
  return g_boss;
}
std::string AttackClock(uint32_t& colour) {
  std::lock_guard lock(g_clock_lock);
  colour = g_clock_colour;
  return g_clock;
}
bool AttackBox() { return slugattack::Over(); }
void AttackDraw(uint32_t* pixels, int width, int height) {
  port::Hud hud{pixels, width, height};
  slugattack::Draw(hud);
}
int AttackButtons(uint32_t held) { return int(slugattack::Buttons(held)); }
}  // namespace metalslugxx
