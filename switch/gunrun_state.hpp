#pragma once

#include "audio_audren.h"
#include "game_picture.hpp"

#include <arisa/composition/observable.hpp>

#include <switch.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace neogecomp {
class NeoGeo;
}


namespace gunrun_nx {

enum class SlowdownMode : std::uint8_t {
  original = 0, // the board's own speed, with its slowdown in busy scenes
  reduced = 1,  // the 68000 at twice its speed
  none = 2,     // five times
  enhanced = 3, // native slot scans at the original 12 MHz
  search = 4,   // native object search in 2 and Turbo only
};

enum class ScreenMode : std::uint8_t {
  launcher = 0,
  loading = 1,
  playing = 2,
  paused = 3,
};

struct GameEntry {
  std::string id;
  std::string name;
  std::string year;
  const char* cfg_text{nullptr};
  bool is_hw_test{false};
  bool available{false};
  std::string status;
};

struct Settings {
  PictureSize size{PictureSize::wide};
  PictureLook look{PictureLook::sharp};
  int cpu_speed{1};
  bool slot_scan{false};
  bool object_search{false};
  bool free_play{true};
  bool skip_bios{true};
  bool aes_mode{false};
  bool one_frame_less{false};
  bool show_hud{false};
  int volume{100};
  std::string last_game;
};

struct AutoTestConfig {
  bool enabled{false};
  std::string target{"hwtest"};
  int launcher_frames{20};
  int game_frames{240};
  bool capture{false};
  bool gameplay{false};
  int cpu_speed{1};
  bool slot_scan{false};
  bool object_search{false};
};

class GunRunController {
 public:
  explicit GunRunController(GamePicture picture);
  ~GunRunController();

  GunRunController(const GunRunController&) = delete;
  auto operator=(const GunRunController&) -> GunRunController& = delete;

  void rescan_roms();
  // Starts loading; the game appears when tick() finds it ready
  auto launch_by_id(const std::string& id) -> bool;
  void resume_game();
  void pause_game();
  void return_to_launcher();
  void insert_coin();
  void save_state();
  void load_state();
  auto has_state() const -> bool;
  void reset_game();
  void request_exit();

  void set_picture_size(PictureSize size);
  void set_picture_look(PictureLook look);
  void set_slowdown(SlowdownMode mode);
  void set_free_play(bool on);
  void set_skip_bios(bool on);
  void set_aes_mode(bool on);
  void set_one_frame_less(bool on);
  void set_show_hud(bool on);
  void set_volume(int percent);

  // Called once per Arisa frame; returns true when the app should exit.
  auto tick() -> bool;

  auto games() const noexcept -> const std::vector<GameEntry>& { return games_; }
  auto settings() const noexcept -> const Settings& { return settings_; }
  auto active_game_name() const noexcept -> const std::string& {
    return active_game_name_;
  }

  auto screen_mode() const noexcept
      -> const arisa::composition::Observable<ScreenMode>& {
    return screen_mode_;
  }
  auto catalog_rev() const noexcept
      -> const arisa::composition::Observable<int>& {
    return catalog_rev_;
  }
  auto hud_text() const noexcept
      -> const arisa::composition::Observable<std::string>& {
    return hud_text_;
  }
  auto status_banner() const noexcept
      -> const arisa::composition::Observable<std::string>& {
    return status_banner_;
  }
  // Rises with every settings change
  auto settings_rev() const noexcept
      -> const arisa::composition::Observable<int>& {
    return settings_rev_;
  }

 private:
  void load_settings();
  void save_settings() const;
  void load_autotest();
  void save_backup_ram();
  void apply_settings(neogecomp::NeoGeo& board) const;
  void settings_changed();
  void finish_loading();
  void hold_back_buttons();
  void set_banner(std::string msg);

  struct Loading;

  GamePicture picture_;
  AudioAudren audio_;
  Settings settings_;
  AutoTestConfig autotest_;
  std::vector<GameEntry> games_;
  std::unique_ptr<neogecomp::NeoGeo> board_;
  std::string active_game_id_;
  std::string active_game_name_;

  std::unique_ptr<Loading> loading_;

  PadState pads_[2]{};
  bool prev_pause_combo_{false};
  std::uint64_t held_back_[2]{}; // (pressed in a menu: the game sees them only once let go)
  int coin_frames_{0};
  int banner_frames_{0};
  std::uint32_t rapid_{0};
  bool exit_requested_{false};

  std::uint64_t last_tick_{0};
  double tick_freq_{19200000.0};
  double fps_smoothed_{60.0};
  double cpu_ms_smoothed_{0.0};
  int hud_counter_{0};

  int auto_launcher_frames_{0};
  int auto_game_frames_{0};
  double auto_cpu_sum_ms_{0.0};
  double auto_cpu_max_ms_{0.0};
  std::uint64_t auto_game_start_tick_{0};
  std::uint64_t auto_nonblack_px_{0};

  // Frame pacing over the measured part of an automatic test
  std::vector<std::string> auto_queue_;
  std::vector<float> auto_intervals_ms_;
  std::vector<float> auto_work_ms_;
  int auto_board_late_{0};
  int auto_last_exit_{0}, auto_long_gaps_{0}, auto_max_gap_{0};
  std::uint64_t auto_exits_{0};
  std::uint64_t auto_underruns_at_start_{0};
  std::uint64_t auto_vsyncs_at_start_{0};
  std::uint64_t auto_sound_lost_at_start_{0};
  int auto_failures_{0};
  int auto_pause_frames_{0};
  void finish_autotest_game();

  arisa::composition::Observable<ScreenMode> screen_mode_{ScreenMode::launcher};
  arisa::composition::Observable<int> catalog_rev_{0};
  arisa::composition::Observable<std::string> hud_text_{};
  arisa::composition::Observable<std::string> status_banner_{};
  arisa::composition::Observable<int> settings_rev_{0};
};

} // namespace gunrun_nx
