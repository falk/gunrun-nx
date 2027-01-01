#include "gunrun_state.hpp"
#include "gameplay_script.hpp"

#include "neogeo_test_rom.h"
#include "neogeo.h"
#include "romset.h"
#include "state.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <sys/stat.h>

namespace gunrun_nx {
namespace {

constexpr const char* kBaseDir = "sdmc:/switch/gunrun";
constexpr const char* kRomsDir = "sdmc:/switch/gunrun/roms";
constexpr const char* kSavesDir = "sdmc:/switch/gunrun/saves";
constexpr const char* kSettingsIni = "sdmc:/switch/gunrun/gunrun.ini";
constexpr int kMostSpeed = 5; // (times the board's 12 MHz)
constexpr int kMaxTestSpeed = 10;
constexpr const char* kAutoTestIni = "sdmc:/switch/gunrun/autotest.ini";
constexpr const char* kLogFile = "sdmc:/switch/gunrun/gunrun.log";
constexpr std::int32_t kStickDeadzone = 10000;

FILE* g_log = nullptr;

void logf(const char* fmt, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) {
    return;
  }
  std::fputs(buf, stdout);
  std::fflush(stdout);
  if (g_log) {
    std::fputs(buf, g_log);
    std::fflush(g_log);
  }
  svcOutputDebugString(
      buf, static_cast<std::size_t>(
               std::min<int>(n, static_cast<int>(sizeof(buf) - 1))));
}

void make_dirs(const std::string& path) {
  std::string cur;
  std::size_t pos = 0;
  while (pos < path.size()) {
    const std::size_t slash = path.find('/', pos);
    if (slash == std::string::npos) {
      cur = path;
      pos = path.size();
    } else {
      cur = path.substr(0, slash);
      pos = slash + 1;
    }
    if (!cur.empty() && cur.back() != ':') {
      mkdir(cur.c_str(), 0777);
    }
  }
}

auto file_exists(const std::string& path) -> bool {
  struct stat st {};
  return stat(path.c_str(), &st) == 0;
}

auto save_dir_for(const std::string& game_id) -> std::string {
  return std::string{kSavesDir} + "/" + game_id;
}

} // namespace

GunRunController::GunRunController(GamePicture picture)
    : picture_(std::move(picture)),
      last_tick_(armGetSystemTick()),
      tick_freq_(static_cast<double>(armGetSystemTickFreq())) {
  make_dirs(kBaseDir);
  make_dirs(kRomsDir);
  make_dirs(kSavesDir);
#ifdef GUNRUN_SD_LOGGING
  if (!g_log) {
    g_log = std::fopen(kLogFile, "w");
  }
#endif
  logf("[gunrun-nx] starting GunRun Switch (Arisa UI + deko3d + audren, 720p 60fps)\n");

  padConfigureInput(2, HidNpadStyleSet_NpadStandard);
  padInitializeDefault(&pads_[0]);
  padInitialize(&pads_[1], HidNpadIdType_No2);

  load_settings();
  load_autotest();
  if (!audio_.Init()) {
    logf("[gunrun-nx] no sound output\n");
  }
  audio_.SetVolume(settings_.volume);

  for (const auto& entry : neogecomp::AllGames()) {
    GameEntry g;
    g.id = entry.id;
    g.cfg_text = entry.config;
    g.name = neogecomp::GameConfigValueIn(entry.config, "name");
    if (g.name.empty()) {
      g.name = g.id;
    }
    g.year = neogecomp::GameConfigValueIn(entry.config, "released");
    if (g.year.size() > 4) {
      g.year.resize(4);
    }
    games_.push_back(std::move(g));
  }
  games_.push_back(GameEntry{
      .id = "hwtest",
      .name = "Neo Geo Hardware Test",
      .year = "2026",
      .cfg_text = nullptr,
      .is_hw_test = true,
      .available = true,
      .status = "Ready (built-in)",
  });

  rescan_roms();
  picture_.set_style(settings_.size, settings_.look);
}

// A game being read, decrypted and run up to its title, on a thread of its own so that the UI stays alive
struct GunRunController::Loading {
  std::string id;
  std::string name;
  const char* cfg_text{nullptr}; // null: the hardware test
  bool aes{false};
  bool skip_bios{true};
  std::uint8_t dips{0xFF};

  std::unique_ptr<neogecomp::NeoGeo> board;
  std::string error;
  std::atomic<bool> done{false};
  Thread thread{};
  bool threaded{false};

  void start() {
    appletSetCpuBoostMode(ApmCpuBoostMode_FastLoad);
    const auto entry = [](void* arg) { static_cast<Loading*>(arg)->run(); };
    if (R_SUCCEEDED(threadCreate(&thread, entry, this, nullptr, 2 * 1024 * 1024, 0x2C, 2))) {
      if (R_SUCCEEDED(threadStart(&thread))) {
        threaded = true;
        return;
      }
      threadClose(&thread);
    }
    run();
  }

  void join() {
    if (threaded) {
      threadWaitForExit(&thread);
      threadClose(&thread);
      threaded = false;
    }
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
  }

 private:
  void run() {
    load();
    done.store(true, std::memory_order_release);
  }

  void load() {
    auto fresh = std::make_unique<neogecomp::NeoGeo>();
    // (the PC version's separate picture layers: nothing here uses them)
    fresh->video.sceneSprites.clear();
    fresh->video.sceneFix.clear();
    if (cfg_text == nullptr) {
      LoadNeoGeoTestRom(*fresh);
      board = std::move(fresh);
      return;
    }
    neogecomp::GameConfig cfg;
    neogecomp::ParseGameConfig(cfg_text, cfg);
    fresh->aes = aes;
    fresh->dips = dips;
    if (!neogecomp::LoadSet(kRomsDir, cfg, *fresh, error)) {
      if (error.empty()) {
        error = "the ROM set could not be read";
      }
      return;
    }
    std::ifstream saved(save_dir_for(id) + "/backup.ram", std::ios::binary);
    if (saved) {
      saved.read(reinterpret_cast<char*>(fresh->backup.data()),
                 static_cast<std::streamsize>(fresh->backup.size()));
      fresh->backupChanged = false;
    }
    fresh->mode = neogecomp::M68K::Mode::Native;
    fresh->sound.z80Mode = neogecomp::Z80::Mode::Native;
    fresh->Reset();
    const auto it = cfg.find("title_frame");
    const int skip = skip_bios && it != cfg.end() ? std::atoi(it->second.c_str()) : 0;
    if (skip > 0 && skip < 3000) {
      fresh->noPicture = true;
      fresh->sound.held = true;
      for (int f = 0; f < skip; ++f) {
        fresh->RunFrame();
      }
      fresh->noPicture = false;
      fresh->sound.held = false;
      fresh->SoundOut().clear();
    }
    board = std::move(fresh);
  }
};

GunRunController::~GunRunController() {
  if (loading_) {
    loading_->join();
  }
  save_backup_ram();
  if (autotest_.enabled) {
    std::remove(kAutoTestIni);
  }
  if (g_log) {
    std::fclose(g_log);
    g_log = nullptr;
  }
}

void GunRunController::load_settings() {
  std::ifstream in(kSettingsIni);
  if (in) {
    std::string line;
    while (std::getline(in, line)) {
      const std::size_t eq = line.find('=');
      if (eq == std::string::npos) {
        continue;
      }
      const std::string k = line.substr(0, eq);
      const int v = std::atoi(line.substr(eq + 1).c_str());
      if (k == "picture_size") {
        settings_.size = static_cast<PictureSize>(std::clamp(v, 0, 2));
      } else if (k == "picture_look") {
        settings_.look = static_cast<PictureLook>(std::clamp(v, 0, 2));
      } else if (k == "free_play") {
        settings_.free_play = (v != 0);
      } else if (k == "last_game") {
        settings_.last_game = line.substr(eq + 1);
      } else if (k == "board_speed") {
        settings_.cpu_speed = std::clamp(v, 1, kMostSpeed);
      } else if (k == "slot_scan") {
        settings_.slot_scan = (v != 0);
      } else if (k == "object_search") {
        settings_.object_search = (v != 0);
      } else if (k == "skip_bios") {
        settings_.skip_bios = (v != 0);
      } else if (k == "aes") {
        settings_.aes_mode = (v != 0);
      } else if (k == "one_frame_less") {
        settings_.one_frame_less = (v != 0);
      } else if (k == "frame_info") {
        settings_.show_hud = (v != 0);
      } else if (k == "volume") {
        settings_.volume = std::clamp(v, 0, 100);
      }
    }
  }
}

void GunRunController::save_settings() const {
  make_dirs(kBaseDir);
  std::ofstream out(kSettingsIni);
  if (!out) {
    return;
  }
  out << "picture_size=" << static_cast<int>(settings_.size) << "\n"
      << "picture_look=" << static_cast<int>(settings_.look) << "\n"
      << "free_play=" << (settings_.free_play ? 1 : 0) << "\n"
      << "last_game=" << settings_.last_game << "\n"
      << "board_speed=" << settings_.cpu_speed << "\n"
      << "object_search=" << settings_.object_search << "\n"
      << "slot_scan=" << settings_.slot_scan << "\n"
      << "skip_bios=" << (settings_.skip_bios ? 1 : 0) << "\n"
      << "aes=" << (settings_.aes_mode ? 1 : 0) << "\n"
      << "one_frame_less=" << (settings_.one_frame_less ? 1 : 0) << "\n"
      << "frame_info=" << (settings_.show_hud ? 1 : 0) << "\n"
      << "volume=" << settings_.volume << "\n";
}

void GunRunController::load_autotest() {
  std::ifstream in(kAutoTestIni);
  if (!in) {
    return;
  }
  autotest_.enabled = true;
  appletSetAutoSleepDisabled(true); // (nobody presses a button during the test; main() turns it back)
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    const std::string k = line.substr(0, eq);
    const std::string v = line.substr(eq + 1);
    if (k == "target") { // (one game, or several with commas between)
      std::size_t from = 0;
      while (from <= v.size()) {
        const std::size_t to = std::min(v.find(',', from), v.size());
        if (to > from) auto_queue_.push_back(v.substr(from, to - from));
        from = to + 1;
      }
      if (!auto_queue_.empty()) {
        autotest_.target = auto_queue_.front();
        auto_queue_.erase(auto_queue_.begin());
      }
    } else if (k == "launcher_frames") {
      autotest_.launcher_frames = std::max(1, std::atoi(v.c_str()));
    } else if (k == "game_frames") {
      autotest_.game_frames = std::max(1, std::atoi(v.c_str()));
    } else if (k == "capture") {
      autotest_.capture = (std::atoi(v.c_str()) != 0);
    } else if (k == "gameplay") {
      autotest_.gameplay = (std::atoi(v.c_str()) != 0);
    } else if (k == "picture_size") {
      settings_.size = static_cast<PictureSize>(std::clamp(std::atoi(v.c_str()), 0, 2));
    } else if (k == "picture_look") {
      settings_.look = static_cast<PictureLook>(std::clamp(std::atoi(v.c_str()), 0, 2));
    } else if (k == "slot_scan") {
      autotest_.slot_scan = std::atoi(v.c_str()) != 0;
    } else if (k == "object_search") {
      autotest_.object_search = std::atoi(v.c_str()) != 0;
    } else if (k == "cpu_speed") {
      autotest_.cpu_speed = std::clamp(std::atoi(v.c_str()), 1, kMaxTestSpeed);
    }
  }
  in.close();
  std::remove(kAutoTestIni); // (at once: a test that is cut off must not run again at the next start)
  settings_.cpu_speed = autotest_.cpu_speed;
  settings_.slot_scan = autotest_.slot_scan;
  settings_.object_search = autotest_.object_search;
  settings_.free_play = !autotest_.gameplay; // (the script puts coins in, as the PC bench does)
  logf("[AUTOTEST] enabled target=%s launcher_frames=%d game_frames=%d cpu_speed=%d\n",
       autotest_.target.c_str(), autotest_.launcher_frames,
       autotest_.game_frames, autotest_.cpu_speed);
}

void GunRunController::rescan_roms() {
  make_dirs(kRomsDir);
  const bool has_neogeo =
      file_exists(std::string{kRomsDir} + "/neogeo.zip") ||
      file_exists(std::string{kRomsDir} + "/neogeo.7z") ||
      file_exists(std::string{kRomsDir} + "/neogeo");
  for (auto& g : games_) {
    if (g.is_hw_test) {
      g.available = true;
      g.status = "Ready (built-in)";
      continue;
    }
    const std::string base = std::string{kRomsDir} + "/" + g.id;
    const bool has_game = file_exists(base + ".zip") ||
                          file_exists(base + ".7z") || file_exists(base);
    if (has_neogeo && has_game) {
      g.available = true;
      g.status = "Ready";
    } else if (!has_neogeo) {
      g.available = false;
      g.status = "Missing neogeo.zip";
    } else {
      g.available = false;
      g.status = "Missing " + g.id + ".zip";
    }
  }
  catalog_rev_.set(catalog_rev_.get() + 1);
}

auto GunRunController::launch_by_id(const std::string& id) -> bool {
  const auto found = std::find_if(games_.begin(), games_.end(),
                                  [&id](const GameEntry& g) { return g.id == id; });
  if (loading_ || found == games_.end()) {
    return false;
  }
  if (!found->available) {
    set_banner(found->name + ": " + found->status);
    return false;
  }
  loading_ = std::make_unique<Loading>();
  loading_->id = found->id;
  loading_->name = found->name;
  loading_->cfg_text = found->is_hw_test ? nullptr : found->cfg_text;
  loading_->aes = settings_.aes_mode;
  loading_->skip_bios = settings_.skip_bios;
  loading_->dips = settings_.free_play ? 0xBF : 0xFF;
  active_game_name_ = found->name;
  screen_mode_.set(ScreenMode::loading);
  loading_->start();
  return true;
}

void GunRunController::finish_loading() {
  loading_->join();
  const std::unique_ptr<Loading> loaded = std::move(loading_);
  if (!loaded->board) {
    set_banner(loaded->name + " could not start: " + loaded->error);
    logf("[gunrun-nx] load %s failed: %s\n", loaded->id.c_str(), loaded->error.c_str());
    screen_mode_.set(ScreenMode::launcher);
    return;
  }
  board_ = std::move(loaded->board);
  active_game_id_ = loaded->id;
  apply_settings(*board_);
  // (Metal Slug 5 draws all 320 columns; the others leave 8 at each side blank or ragged)
  picture_.set_side_crop(active_game_id_ == "mslug5" ? 0 : 8);
  audio_.Clear();
  hud_counter_ = 0;
  hud_text_.set({});
  status_banner_.set({});
  if (!autotest_.enabled && settings_.last_game != active_game_id_) {
    settings_.last_game = active_game_id_;
    save_settings();
  }
  resume_game();
  logf("[gunrun-nx] launched %s (%s), cpuSpeed=%dx\n", active_game_id_.c_str(),
       active_game_name_.c_str(), settings_.cpu_speed);
}

void GunRunController::apply_settings(neogecomp::NeoGeo& board) const {
  board.SetCpuSpeed(settings_.cpu_speed);
  board.cpu.objectSearch.enabled = settings_.object_search && settings_.cpu_speed == 1;
  board.cpu.slotScans.enabled = settings_.slot_scan && settings_.cpu_speed == 1;
  board.oneFrameLess = settings_.one_frame_less;
  board.dips = settings_.free_play ? 0xBF : 0xFF;
}

// The button that chose something in a menu does nothing in the game until it is let go
void GunRunController::hold_back_buttons() {
  for (int i = 0; i < 2; ++i) {
    held_back_[i] = padGetButtons(&pads_[i]);
  }
}

void GunRunController::resume_game() {
  if (board_) {
    hold_back_buttons();
    picture_.play();
    screen_mode_.set(ScreenMode::playing);
  }
}

void GunRunController::pause_game() {
  if (board_) {
    audio_.Clear();
    picture_.pause();
    save_backup_ram(); // (the console may close the program from here)
    screen_mode_.set(ScreenMode::paused);
  }
}

void GunRunController::return_to_launcher() {
  save_backup_ram();
  board_.reset();
  audio_.Clear();
  picture_.hide();
  screen_mode_.set(ScreenMode::launcher);
}

void GunRunController::insert_coin() {
  if (board_) {
    coin_frames_ = 8; // (long enough for every game to count it)
    set_banner("Coin inserted");
    resume_game();
  }
}

auto GunRunController::has_state() const -> bool {
  return board_ && file_exists(save_dir_for(active_game_id_) + "/slot1.state");
}

void GunRunController::save_state() {
  if (!board_) {
    return;
  }
  make_dirs(save_dir_for(active_game_id_));
  std::vector<std::uint8_t> data;
  data.reserve(512 * 1024);
  neogecomp::Archive ar(data, true);
  board_->Serialize(ar);
  const std::string path = save_dir_for(active_game_id_) + "/slot1.state";
  const std::string fresh = path + ".new";
  bool written = false;
  if (ar.Ok()) {
    std::ofstream out(fresh, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()),
              static_cast<std::streamsize>(data.size()));
    out.close();
    written = !out.fail();
  }
  if (written) { // (the old one goes only when the new one is whole)
    std::remove(path.c_str());
    written = std::rename(fresh.c_str(), path.c_str()) == 0;
  }
  set_banner(written ? "Saved" : "Could not save");
  resume_game();
}

void GunRunController::load_state() {
  if (!board_) {
    return;
  }
  std::ifstream in(save_dir_for(active_game_id_) + "/slot1.state",
                   std::ios::binary | std::ios::ate);
  const std::streamoff size = in ? static_cast<std::streamoff>(in.tellg()) : 0;
  if (size <= 0) {
    set_banner("Nothing saved for this game yet");
    return;
  }
  // (a state that does not fit must not leave the game half changed)
  std::vector<std::uint8_t> before;
  neogecomp::Archive keep(before, true);
  board_->Serialize(keep);
  std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
  in.seekg(0);
  in.read(reinterpret_cast<char*>(data.data()), size);
  neogecomp::Archive ar(data, false);
  board_->Serialize(ar);
  const bool loaded = ar.Ok();
  if (!loaded) {
    neogecomp::Archive back(before, false);
    board_->Serialize(back);
  }
  apply_settings(*board_);
  audio_.Clear();
  set_banner(loaded ? "Loaded" : "This save does not fit this version");
  resume_game();
}

void GunRunController::reset_game() {
  if (board_) {
    board_->Reset();
    resume_game();
  }
}

void GunRunController::request_exit() { exit_requested_ = true; }

void GunRunController::settings_changed() {
  if (board_) {
    apply_settings(*board_);
  }
  picture_.set_style(settings_.size, settings_.look);
  audio_.SetVolume(settings_.volume);
  save_settings();
  settings_rev_.set(settings_rev_.get() + 1);
}

void GunRunController::set_picture_size(PictureSize size) {
  settings_.size = size;
  settings_changed();
}

void GunRunController::set_picture_look(PictureLook look) {
  settings_.look = look;
  settings_changed();
}

void GunRunController::set_slowdown(SlowdownMode mode) {
  settings_.slot_scan = mode == SlowdownMode::enhanced;
  settings_.object_search = mode == SlowdownMode::search;
  settings_.cpu_speed = mode == SlowdownMode::none ? kMostSpeed : mode == SlowdownMode::reduced ? 2 : 1;
  settings_changed();
}

void GunRunController::set_free_play(bool on) {
  settings_.free_play = on;
  settings_changed();
}

void GunRunController::set_skip_bios(bool on) {
  settings_.skip_bios = on;
  settings_changed();
}

void GunRunController::set_aes_mode(bool on) {
  settings_.aes_mode = on;
  settings_changed();
}

void GunRunController::set_one_frame_less(bool on) {
  settings_.one_frame_less = on;
  settings_changed();
}

void GunRunController::set_show_hud(bool on) {
  settings_.show_hud = on;
  hud_text_.set({});
  settings_changed();
}

void GunRunController::set_volume(int percent) {
  settings_.volume = std::clamp(percent, 0, 100);
  settings_changed();
}

void GunRunController::save_backup_ram() {
  if (!board_ || !board_->backupChanged || active_game_id_ == "hwtest") {
    return;
  }
  make_dirs(save_dir_for(active_game_id_));
  const std::string path = save_dir_for(active_game_id_) + "/backup.ram";
  std::ofstream out(path, std::ios::binary);
  if (out) {
    out.write(reinterpret_cast<const char*>(board_->backup.data()),
              static_cast<std::streamsize>(board_->backup.size()));
    board_->backupChanged = false;
  }
}

void GunRunController::set_banner(std::string msg) {
  status_banner_.set(std::move(msg));
  banner_frames_ = 180;
}

auto GunRunController::tick() -> bool {
  const std::uint64_t now = armGetSystemTick();
  const double raw_dt = static_cast<double>(now - last_tick_) / tick_freq_;
  const double dt = std::clamp(raw_dt, 0.001, 0.1);
  last_tick_ = now;
  fps_smoothed_ = fps_smoothed_ * 0.90 + (1.0 / dt) * 0.10;

  for (auto& p : pads_) {
    padUpdate(&p);
  }
  const std::uint64_t h0 = padGetButtons(&pads_[0]);
  const std::uint64_t d0 = padGetButtonsDown(&pads_[0]);
  const std::uint64_t d1 = padGetButtonsDown(&pads_[1]);
  if (banner_frames_ > 0 && --banner_frames_ == 0) {
    status_banner_.set({});
  }
  constexpr std::uint64_t kQuickExit =
      HidNpadButton_Plus | HidNpadButton_Minus | HidNpadButton_L |
      HidNpadButton_R;
  if ((h0 & kQuickExit) == kQuickExit || exit_requested_) {
    return true;
  }

  const bool pause_now =
      ((h0 & (HidNpadButton_ZL | HidNpadButton_ZR)) ==
       (HidNpadButton_ZL | HidNpadButton_ZR)) ||
      ((h0 | padGetButtons(&pads_[1])) & HidNpadButton_Minus) != 0;
  const bool pause_edge = pause_now && !prev_pause_combo_;
  prev_pause_combo_ = pause_now;

  if (autotest_.enabled) {
    if (screen_mode_.get() == ScreenMode::launcher) {
      ++auto_launcher_frames_;
      if (auto_launcher_frames_ == 1 ||
          auto_launcher_frames_ == autotest_.launcher_frames) {
        logf("[AUTOTEST] launcher frame %d/%d\n", auto_launcher_frames_,
             autotest_.launcher_frames);
      }
      if (autotest_.capture &&
          auto_launcher_frames_ == std::max(2, autotest_.launcher_frames - 1)) {
        if (picture_.capture_bmp("sdmc:/switch/gunrun/launcher.bmp")) {
          logf("[AUTOTEST] captured launcher.bmp\n");
        }
      }
      if (auto_launcher_frames_ > autotest_.launcher_frames) {
        if (!launch_by_id(autotest_.target)) {
          logf("[AUTOTEST] FAIL: could not launch %s\n", autotest_.target.c_str());
          return true;
        }
        auto_game_start_tick_ = armGetSystemTick();
      }
    }
  }

  if (screen_mode_.get() == ScreenMode::loading) {
    if (loading_ && loading_->done.load(std::memory_order_acquire)) {
      finish_loading();
      if (autotest_.enabled && !board_) {
        logf("[AUTOTEST] FAIL: %s did not load\n", autotest_.target.c_str());
        return true;
      }
    }
    return false;
  }

  if (screen_mode_.get() == ScreenMode::paused) {
    if (auto_pause_frames_ > 0 && --auto_pause_frames_ == 0) {
      picture_.capture_bmp("sdmc:/switch/gunrun/pause.bmp");
      logf("[AUTOTEST] %s\n", auto_failures_ == 0 ? "PASS" : "CHECK_PERF");
      std::remove(kAutoTestIni);
      return true;
    }
    if (pause_edge || ((d0 | d1) & (HidNpadButton_B | HidNpadButton_Plus)) != 0) {
      resume_game();
    }
    return false;
  }

  if (screen_mode_.get() == ScreenMode::playing && board_) {
    // (back from the HOME menu or from sleep: the player is not ready yet)
    const bool was_away = raw_dt > 1.0 || appletGetFocusState() != AppletFocusState_InFocus;
    if (pause_edge || (was_away && !autotest_.enabled)) {
      pause_game();
      return false;
    }

    auto read_player = [&](int idx) -> std::uint32_t {
      const std::uint64_t all = padGetButtons(&pads_[idx]);
      held_back_[idx] &= all;
      const std::uint64_t h = all & ~held_back_[idx];
      const HidAnalogStickState st = padGetStickPos(&pads_[idx], 0);
      std::uint32_t bits = 0;
      if ((h & HidNpadButton_Up) || st.y > kStickDeadzone) bits |= 1u << 0;
      if ((h & HidNpadButton_Down) || st.y < -kStickDeadzone) bits |= 1u << 1;
      if ((h & HidNpadButton_Left) || st.x < -kStickDeadzone) bits |= 1u << 2;
      if ((h & HidNpadButton_Right) || st.x > kStickDeadzone) bits |= 1u << 3;
      if (h & HidNpadButton_Y) bits |= 1u << 4;
      if ((h & (HidNpadButton_X | HidNpadButton_ZR)) && rapid_ % 6 < 3) bits |= 1u << 4; // ten shots a second
      if (h & HidNpadButton_B) bits |= 1u << 5;
      if (h & (HidNpadButton_A | HidNpadButton_R)) bits |= 1u << 6;
      if (h & HidNpadButton_L) bits |= 1u << 7;
      return bits;
    };

    const std::uint64_t cpu_start = armGetSystemTick();
    board_->inputs[0] = read_player(0);
    board_->inputs[1] = read_player(1);
    std::uint32_t sys = 0;
    const std::uint64_t g0 = h0 & ~held_back_[0];
    const std::uint64_t g1 = padGetButtons(&pads_[1]) & ~held_back_[1];
    if (g0 & HidNpadButton_Plus) sys |= neogecomp::NeoGeo::kStart1;
    if (g1 & HidNpadButton_Plus) sys |= neogecomp::NeoGeo::kStart2;
    if (g0 & HidNpadButton_StickL) sys |= neogecomp::NeoGeo::kSelect1;
    if (g1 & HidNpadButton_StickL) sys |= neogecomp::NeoGeo::kSelect2;
    if (coin_frames_ > 0) {
      --coin_frames_;
      sys |= neogecomp::NeoGeo::kCoin1;
    }
    ++rapid_;

    // Scripted play, the same in every game: coins, Start through the menus, then run right shooting, jumping and
    // throwing grenades, with a coin and Start now and then to continue
    if (autotest_.enabled && autotest_.gameplay) {
      std::uint32_t p1;
      gameplay_script(auto_game_frames_, p1, sys);
      board_->inputs[0] = p1;
      board_->inputs[1] = 0;
    }
    board_->system = sys;

    board_->RunFrame();

    auto& pcm = board_->SoundOut();
    if (!pcm.empty()) {
      audio_.PushSamples(pcm.data(), pcm.size() / 2u);
      pcm.clear();
    }

    const auto& pic = board_->PictureData();
    picture_.push(pic.data());

    const std::uint64_t cpu_end = armGetSystemTick();
    const double cpu_ms =
        static_cast<double>(cpu_end - cpu_start) * 1000.0 / tick_freq_;
    cpu_ms_smoothed_ = cpu_ms_smoothed_ * 0.90 + cpu_ms * 0.10;

    if (settings_.show_hud && (++hud_counter_ % 10 == 0)) {
      hud_text_.set(std::format("{:.1f} fps  ·  {:.1f} ms", fps_smoothed_,
                                cpu_ms_smoothed_));
    }

    if (autotest_.enabled) {
      ++auto_game_frames_;
      auto_cpu_sum_ms_ += cpu_ms;
      if (cpu_ms > auto_cpu_max_ms_) {
        auto_cpu_max_ms_ = cpu_ms;
      }
      if (auto_game_frames_ == 1 || auto_game_frames_ == 60 ||
          auto_game_frames_ == 120 || auto_game_frames_ == 240 ||
          auto_game_frames_ == 360 || auto_game_frames_ == 480) {
        logf("[AUTOTEST] game frame %d/%d fps=%.1f cpu=%.2fms\n",
             auto_game_frames_, autotest_.game_frames, fps_smoothed_,
             cpu_ms_smoothed_);
      }
      const int auto_from =
          std::min(autotest_.gameplay ? kAutoPlayFrom : 60, autotest_.game_frames / 2);
      const int cap_frame =
          autotest_.gameplay ? std::min(autotest_.game_frames - 10, 2000)
                             : std::max(1, autotest_.game_frames / 2);
      if (auto_game_frames_ == cap_frame) {
        auto_nonblack_px_ = 0;
        for (std::uint32_t px : pic) {
          if ((px & 0x00FFFFFFu) != 0) {
            ++auto_nonblack_px_;
          }
        }
        if (autotest_.capture &&
            picture_.capture_bmp("sdmc:/switch/gunrun/game.bmp")) {
          logf("[AUTOTEST] captured game.bmp\n");
        }
      }
      if (auto_game_frames_ == auto_from) {
        auto_underruns_at_start_ = audio_.Underruns();
        auto_sound_lost_at_start_ = audio_.Dropped();
        static_cast<void>(audio_.TakeLowest());
        auto_vsyncs_at_start_ = picture_.missed_vsyncs();
        picture_.reset_statistics();
        auto_board_late_ = 0;
        auto_last_exit_ = auto_long_gaps_ = auto_max_gap_ = 0;
        auto_exits_ = 0;
        auto& search = board_->cpu.objectSearch;
        // Preserve the traversal in progress at the warm-up boundary.
        search.passes = search.exits = search.records = search.savedCycles = 0;
        auto& scans = board_->cpu.slotScans;
        scans.completed = scans.skipped = scans.savedCycles = 0;
      } else if (auto_game_frames_ > auto_from) {
        auto_intervals_ms_.push_back(static_cast<float>(raw_dt * 1000.0));
        auto_work_ms_.push_back(static_cast<float>(cpu_ms));
        auto_board_late_ += board_->frameLate ? 1 : 0;
        const auto exits = board_->cpu.objectSearch.exits;
        if (exits != auto_exits_) {
          if (auto_last_exit_) {
            const int gap = auto_game_frames_ - auto_last_exit_;
            auto_long_gaps_ += gap > 2;
            auto_max_gap_ = std::max(auto_max_gap_, gap);
          }
          auto_last_exit_ = auto_game_frames_;
          auto_exits_ = exits;
        }
      }
      if (auto_game_frames_ >= autotest_.game_frames) {
        finish_autotest_game();
        if (auto_queue_.empty()) {
          if (autotest_.capture) { // (the pause menu too)
            autotest_.enabled = false;
            auto_pause_frames_ = 60;
            pause_game();
            return false;
          }
          logf("[AUTOTEST] %s\n", auto_failures_ == 0 ? "PASS" : "CHECK_PERF");
          return true;
        }
        autotest_.target = auto_queue_.front();
        auto_queue_.erase(auto_queue_.begin());
        return_to_launcher();
        auto_launcher_frames_ = 0;
      }
    }
  }

  return false;
}

// One game's result: how evenly its pictures came, not only how many there were
void GunRunController::finish_autotest_game() {
  auto iv = auto_intervals_ms_;
  auto wk = auto_work_ms_;
  const auto n = iv.size();
  if (n == 0) {
    ++auto_failures_;
    return;
  }
  double sum = 0, wsum = 0;
  int late = 0, off = 0, worst_run = 0, run = 0;
  constexpr float kFrame = 1000.0F / 60.0F;
  for (std::size_t i = 0; i < n; ++i) {
    sum += iv[i];
    wsum += wk[i];
    const bool is_late = iv[i] > kFrame * 1.5F; // (at least one refresh missed)
    late += is_late;
    off += std::abs(iv[i] - kFrame) > 2.0F;
    run = is_late ? run + 1 : 0;
    worst_run = std::max(worst_run, run);
  }
  std::sort(iv.begin(), iv.end());
  std::sort(wk.begin(), wk.end());
  const auto at = [n](const std::vector<float>& v, double q) {
    return static_cast<double>(v[std::min(n - 1, static_cast<std::size_t>(q * static_cast<double>(n)))]);
  };
  const auto lost = audio_.Dropped() - auto_sound_lost_at_start_;
  const auto drawn = picture_.statistics();
  const auto vsyncs = picture_.missed_vsyncs() - auto_vsyncs_at_start_;
  const auto under = audio_.Underruns() - auto_underruns_at_start_;
  const auto& search = board_->cpu.objectSearch;
  if (search.passes || search.exits || search.enabled) {
    logf("[AUTOTEST] logic target=%s object_search=%d updates=%llu ups=%.4f exits=%llu "
         "long_gaps=%d max_gap=%d records=%llu saved_cycles=%llu\n",
         active_game_id_.c_str(), search.enabled, static_cast<unsigned long long>(search.passes),
         1000.0 * search.passes / sum, static_cast<unsigned long long>(search.exits),
         auto_long_gaps_, auto_max_gap_, static_cast<unsigned long long>(search.records),
         static_cast<unsigned long long>(search.savedCycles));
  }
  const auto& scans = board_->cpu.slotScans;
  logf("[AUTOTEST] slots target=%s enabled=%d scans=%llu skipped=%llu saved_cycles=%llu resets=%u\n",
       active_game_id_.c_str(), scans.enabled, static_cast<unsigned long long>(scans.completed),
       static_cast<unsigned long long>(scans.skipped), static_cast<unsigned long long>(scans.savedCycles),
       static_cast<unsigned>(board_->l.resets));
  logf("[AUTOTEST] result target=%s speed=%dx frames=%zu fps=%.2f interval_ms p50=%.2f p99=%.2f max=%.2f "
       "missed=%d off_by_2ms=%d longest_miss=%d work_ms avg=%.2f p99=%.2f max=%.2f board_slow=%d "
       "underruns=%llu nonblack=%llu vsyncs_missed=%llu pictures shown=%llu repeated=%llu dropped=%llu "
       "sound lost=%llu lowest_ms=%.1f trim=%.3f%%\n",
       active_game_id_.c_str(), settings_.cpu_speed, n, 1000.0 * static_cast<double>(n) / sum, at(iv, 0.5),
       at(iv, 0.99), at(iv, 1.0), late, off, worst_run, wsum / static_cast<double>(n), at(wk, 0.99), at(wk, 1.0),
       auto_board_late_, static_cast<unsigned long long>(under), static_cast<unsigned long long>(auto_nonblack_px_),
       static_cast<unsigned long long>(vsyncs), static_cast<unsigned long long>(drawn.shown),
       static_cast<unsigned long long>(drawn.repeated), static_cast<unsigned long long>(drawn.dropped),
       static_cast<unsigned long long>(lost), static_cast<double>(audio_.TakeLowest()) / 48.0, audio_.Trim() * 100.0);
  if (late > 0 || vsyncs > 0 || drawn.dropped > 0 || lost > 0 || under > 0 || auto_nonblack_px_ < 1000 ||
      active_game_id_ != autotest_.target) {
    ++auto_failures_;
  }
  auto_intervals_ms_.clear();
  auto_work_ms_.clear();
  auto_game_frames_ = 0;
  auto_cpu_sum_ms_ = auto_cpu_max_ms_ = 0.0;
}

} // namespace gunrun_nx
