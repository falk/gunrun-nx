// SPDX-License-Identifier: GPL-3.0-only
// The settings of Metal Slug XX as the player sees them, the one list for the in-game menu (metalslugxx_menu.cpp) and the
// launcher (launcher/xxlaunch.h), and the file both keep them in: options.txt in the player's folder, name = value, one a
// line. A setting that is not in the file has its first choice. Lines of other names are kept. Standard library only.
#pragma once
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace metalslugxx {
// The rows, in the order shown. values[i] is what the setting gets for choices[i]; the first is the usual one.
struct Shown { std::string section, name, words; std::vector<std::string> choices = {"Off", "On"}; };
struct Row {
  const char* setting;
  Shown shown;
  std::vector<std::string> values;
};
inline const std::vector<std::string> kSwitch = {"false", "true"};
inline const char* const kHidden = "-";
inline const char* const kNextStart = " Takes effect the next time you start the game.";

inline const std::vector<Row>& Rows() {
  static const std::vector<Row> rows = {
      {"lives", {"Game", "Lives", "How many lives you start with, and get again when you continue.",
                 {"The game's", "1", "2", "3", "4", "5", "6", "7", "8", "9"}}, {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"}},
      {"start_difficulty", {"Game", "Difficulty", "In a normal game, you choose the difficulty in the game itself. This setting is for Pick a mission, Continue from last save and Start there. Score attack is always on Normal.", {"Normal", "Beginner", "Hard"}}, {"0", "1", "2"}},
      {"blood_white", {"Game", "Blood", "The game comes with red blood. White is how most countries outside Japan got it in the arcade games.", {"Red", "White"}}, {"false", "true"}},
      {"no_continue", {"Game", "Continues", "Off means a Game Over is really the end.", {"On", "Off"}}, {"false", "true"}},
      {"play_time", {"Game", "Time limit", "How much time the clock gives you. The game comes set to 60.", {"60 (normal)", "70", "80", "90"}}, {"60", "70", "80", "90"}},
      {"user_language", {"Game", "Game language", std::string("The language of the text inside the game. In German, French, Spanish and Italian, the game leaves some menus in English.") + kNextStart,
                         {"English", "Japanese", "German", "French", "Spanish", "Italian", "Korean", "Chinese"}}, {"1", "2", "3", "4", "5", "6", "7", "8"}},
      {"skip_logos", {"Game", "Straight to the title", std::string("Skips the logos and opens the game at its title.") + kNextStart, {"On", "Off"}}, {"true", "false"}},
      {"resume_countdown", {"Game", "Countdown after the menu", "Gives you a countdown to get ready when you close the menu.",
                            {"Off", "1 second", "2 seconds", "3 seconds", "4 seconds", "5 seconds"}}, {"0", "1", "2", "3", "4", "5"}},
      {"preset", {"Display", "Preset", std::string("Not sure? Leave it on Modern. Modern fills your screen, and you can walk and shoot all the way across it. Modern 60 is the same with 60fps on. Widescreen fills it too, but keeps the game's original edges. Arcade is the original 4:3 picture and limits.") + kNextStart,
                  {"Modern", "Modern 60", "Widescreen", "Arcade", "Custom"}}, {"0", "1", "2", "3", "4"}},
      {"widescreen", {"Display", "Screen shape", std::string("16:9 and 16:10 show more of the level at both sides. 4:3 is the original picture.") + kNextStart,
                      {"16:9", "16:10", "4:3"}}, {"true", "16:10", "false"}},
      {"play_area", {"Display", "Play area", std::string("Full width lets you walk and shoot across the whole wide picture. Original shows as much, but you and your shots stop where they always did. 4:3 always uses the original play area.") + kNextStart,
                     {"Full width", "Original"}}, {"0", "1"}},
      {"picture_size", {"Display", "Picture size", "Normal is as big as fits with the right proportions. Stretch to fill covers the whole screen, which can look wider. Integer scale keeps every pixel the same size, with a frame around the picture.",
                        {"Normal", "Stretch to fill", "Integer scale"}}, {"0", "1", "2"}},  // (not kept itself: kHidden's two are)
      {"fullscreen", {"Display", "Full screen", "Off shows the game in a window. Changes right away."}, kSwitch},
      {"shader", {"Display", "Shader", "Makes the picture look like an old monitor, using RetroArch's shaders. CRT Geom is a curved arcade monitor. CRT Lottes is bright and slightly curved. CRT Guest is flat and sharp. CRT Royale is the closest to a real monitor's glass, and the slowest. CRT Light suits slower computers. CRT Newpixie adds ghosting, a slight curve and color fringes. Scanlines adds only the lines. Bilinear softens the whole picture, Bicubic a bit less, and Sharp bilinear only the edges of the pixels. xBRZ and ScaleFX smooth out the pixels instead.",
                  {"Off", "CRT Geom", "CRT Lottes", "CRT Royale", "CRT Guest", "CRT Light", "CRT Newpixie", "Scanlines: light", "Scanlines: strong", "Scanlines: OSSC", "Scanlines: dark", "Sharp bilinear", "Bilinear", "Bicubic", "xBRZ", "ScaleFX"}},
       {"", "shaders/crt/crt-geom.slangp", "shaders/crt/crt-lottes.slangp", "shaders/crt/crt-royale.slangp", "shaders/crt/crt-guest-advanced-fast.slangp", "shaders/crt/zfast-crt.slangp", "shaders/crt/newpixie-crt.slangp", "shaders/scanlines/scanline-fract.slangp", "shaders/interpolation/sharp-bilinear-scanlines.slangp", "shaders/slug/scanlines-ossc.slangp", "shaders/slug/scanlines-dark.slangp", "shaders/slug/sharp-bilinear.slangp", "shaders/slug/bilinear.slangp", "shaders/slug/bicubic.slangp", "shaders/xbrz/xbrz-freescale-multipass.slangp", "shaders/scalefx/scalefx.slangp"}},
      {"screen_flashes", {"Display", "Screen flashes", "The white flashes that fill the screen, for example in some big explosions. Turn them off if they bother your eyes. Smaller flashes, like the ones on enemies you hit, stay.", {"On", "Off"}}, {"true", "false"}},
      {"hdr", {"Display", "HDR", "Brighter highlights on an HDR screen, like the Steam Deck OLED's. Subtle lifts only the brightest parts, Strong the whole bright half. "
                                 "Set the brightness under HDR settings.", {"Off", "Subtle", "Strong"}}, {"false", "subtle", "true"}},
      {"hdr_peak", {"HDR settings", "Peak brightness", "How bright the brightest highlights get, in nits. Set it to what your screen can do, which is 1000 on a Steam Deck OLED.",
                    {"1000", "400", "500", "600", "700", "800", "900", "1200", "1400", "1600", "2000", "3000", "4000"}},
       {"1000", "400", "500", "600", "700", "800", "900", "1200", "1400", "1600", "2000", "3000", "4000"}},
      {"hdr_paper", {"HDR settings", "Paper white", "How bright an ordinary white is, such as this menu's, in nits. Raise it if the whole picture is too dark, lower it for a dark room. Automatic is 400 on a Steam Deck and 200 in Windows.",
                     {"Automatic", "80", "100", "120", "150", "200", "250", "300", "350", "400", "500", "600"}},
       {"0", "80", "100", "120", "150", "200", "250", "300", "350", "400", "500", "600"}},
      {"hdr_contrast", {"HDR settings", "Contrast", "Higher makes the dark parts darker, lower makes them lighter. 5 is the game's own.",
                        {"5", "0", "1", "2", "3", "4", "6", "7", "8", "9", "10"}}, {"5", "0", "1", "2", "3", "4", "6", "7", "8", "9", "10"}},
      {"hdr_wide", {"HDR settings", "Wide color", "Makes the colors stronger than the game was drawn with."}, kSwitch},
      {"screen_vsync", {"Display", "V-Sync", "Stops the picture from tearing by waiting for your screen. It adds a little input lag and needs a screen of 60 Hz or more. Changes right away."}, kSwitch},
      {"fps60", {"Display", "60fps", "Draws an extra picture between every two of the game's own, so everything moves more smoothly. The game itself doesn't change. The picture comes 1/60 of a second later, and you may see glitches.", {"Off", "On"}}, kSwitch},
      {"boss_health", {"Display", "Boss health bar", "Shows a boss's name and how much health it has left, at the top of the screen."}, kSwitch},
      {"fps_counter", {"Display", "FPS counter", "Shows the frames per second in the top right corner. The game itself shows 30 while you play, and 60fps doubles that. If it's lower, your computer can't keep up. Game speed is the game's own, and 100% is full speed.",
                       {"Off", "On", "On, with game speed"}}, {"0", "1", "2"}},
      {"input_lag", {"Display", "Input lag readout", "Shows the input lag at the bottom of the picture. You see the total, how long the game takes to notice a button, and how long this program takes. Your screen adds a little on top of that."}, kSwitch},
      {"overlay_opacity", {"Display", "Overlay opacity", "How solid the readouts and other extras look over the picture. Faint lets more of the picture through, and High contrast is the most solid. It doesn't affect the game's own graphics or this menu.",
                           {"Soft", "Faint", "High contrast"}}, {"0", "1", "2"}},
      {"audio_volume", {"Audio", "Volume", "How loud the whole game is. Changes right away.",
                        {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
       {"100", "90", "80", "70", "60", "50", "40", "30", "20", "10", "0"}},
      {"music_volume", {"Audio", "Music volume", "How loud the music is. Changes right away.",
                        {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
       {"100", "90", "80", "70", "60", "50", "40", "30", "20", "10", "0"}},
      {"effects_volume", {"Audio", "Effects volume", "How loud the sound effects and voices are. Changes right away.",
                          {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
       {"100", "90", "80", "70", "60", "50", "40", "30", "20", "10", "0"}},
      {"audio_filter_hz", {"Audio", "Sound filter", "Soft takes the edge off the sound on headphones and good speakers, and Softer takes off more. Off leaves the sound as it is.",
                           {"Off", "Soft", "Softer"}}, {"0", "8000", "5000"}},
      {"custom_soundtrack", {"Audio", "Custom soundtrack", "Plays your own music instead of the game's, from the game's soundtrack folder. Give a file the name of the song it replaces (songs.txt in the folder lists them), or put in any music and it plays one file after another. Ogg, MP3, FLAC and WAV. If you change this while you play, it starts with the next song.",
                             {"On", "On, shuffled", "Off"}}, {"0", "1", "2"}},
      {"audio_mute_unfocused", {"Audio", "Mute in the background", "No sound while you're in another window. Only matters if Pause when you switch away is off.", {"Off", "On"}}, kSwitch},
      {"rapid_fire", {"Controls", "Rapid fire", "Hold the shoot button to keep firing.", {"Off", "On"}}, kSwitch},
      {"frontal_attack", {"Controls", "Frontal attack", "On lets you do a frontal attack by pressing Shoot and Jump together. This is the game's own setting. Your Special / Frontal attack button always does it.", {"Off", "On"}}, kSwitch},
      {"input_rumble", {"Controls", "Controller rumble", "Shakes your controller. This is the game's own rumble.", {"On", "Off"}}, {"100", "0"}},
      {"pause_unfocused", {"System", "Pause when you switch away", "Pauses the game and its sound while you're in another window, and carries on when you come back.", {"Off", "On"}}, kSwitch},
      {"esc_quits", {"System", "Esc closes the game", "Esc closes the game right away instead of opening the menu, like in MAME. F1 still opens the menu.", {"Off", "On"}}, kSwitch},
      {"input_display", {"Training", "Input display", "Shows the stick and the buttons you're pressing in the corner of the picture."}, kSwitch},
      {"fast_forward", {"Training", "Fast forward", "Hold Tab, or click and hold the right stick, to speed through a part you want to skip."}, kSwitch},
      {"fast_forward_speed", {"Training", "Fast forward speed", "How fast the game runs while you hold fast forward. If your computer can't keep up, it goes as fast as it can. Only matters if Fast forward is on.",
                              {"3x", "2x", "4x", "6x", "8x"}}, {"3", "2", "4", "6", "8"}},
      {"fast_forward_sound", {"Training", "Sound while fast forwarding", "Keeps the sound on while you hold fast forward. Off makes it silent.", {"On", "Off"}}, {"true", "false"}},
      {"debug_info", {"Debug", "Show game info", "Shows numbers like positions over the picture."}, kSwitch},
      {"debug_ground", {"Debug", "Show ground lines", "Draws the ground as lines. They show up once the picture moves."}, kSwitch},
      {"debug_destroy", {"Debug", "Frontal attack destroys all enemies", "Press Special / Frontal attack to destroy every enemy on the screen."}, kSwitch},
      {"debug_menu", {"Debug", "Enable debug page", "Lets you open the makers' debug menu in the game, under Esc > Training > Advanced > Debug. It's mostly in Japanese, and things can break."}, kSwitch},
      {"hit_boxes", {"Hit boxes", "Show hit boxes", "Draws boxes over the picture that show what can hit what, using the game's own numbers. You can change the color of each kind below, or hide it."}, kSwitch},
      {"hit_box_ship", {"Hit boxes", "Player", "Where you and your vehicle can be hit.", {"Yellow", "Red", "Pink", "Orange", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}}, {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"}},
      {"hit_box_bullet", {"Hit boxes", "Enemy attacks", "Enemy shots, explosions and blades, while they can hurt you.", {"Red", "Yellow", "Pink", "Orange", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}}, {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"}},
      {"hit_box_body", {"Hit boxes", "Enemies", "Enemies and anything else you can shoot.", {"Pink", "Yellow", "Red", "Orange", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}}, {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"}},
      {"hit_box_shot", {"Hit boxes", "Player attacks", "Your shots, grenades, explosions and knife.", {"Cyan", "Yellow", "Red", "Pink", "Orange", "Green", "Blue", "Purple", "White", "Hidden"}}, {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"}},
      {"hit_box_pickup", {"Hit boxes", "Pickups", "Where you can pick an item up.", {"Orange", "Yellow", "Red", "Pink", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}}, {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"}},
      {"start_mission", {"Training", "Mission", "The mission you start at when you choose Mission 1 in the game. To go there right now, use Start there below.", {"The game's", "1", "2", "3", "4", "5", "6", "7"}}, {"0", "1", "2", "3", "4", "5", "6", "7"}},
      {"start_area", {"Training", "Start from", "Where in that mission you start. If the mission has fewer parts, you start at its last one.", {"Beginning", "Part 2", "Part 3", "Part 4", "Part 5", "Part 6"}}, {"0", "1", "2", "3", "4", "5"}},
      {"capture_keep", {"Video", "Instant replay", "Always keeps the last 30 seconds ready, so you can save them with Save the replay. This takes some extra processor time and battery while you play."}, kSwitch},
      {"start_weapon", {"Cheats", "First weapon", "The weapon you have at the start of every life.",
                        {"The game's", "Shotgun", "Rocket Launcher", "Flame Shot", "Heavy Machine Gun", "Laser Gun", "Enemy Chaser", "Iron Lizard", "Drop Shot", "Super Grenade", "Two Machine Guns", "Zantetsu Sword"}},
       {"0", "2", "3", "4", "5", "6", "12", "13", "14", "15", "18", "19"}},
      {"cheat_ammo", {"Cheats", "Infinite ammo", "Your weapon never runs out."}, kSwitch},
      {"call_vehicle", {"Cheats", "Call the Slug", "Press R3 (Backspace on the keyboard) to bring in a Slug when there isn't one around."}, kSwitch},
      {"cheat_invincible", {"Cheats", "Invincibility", "Nothing can hurt you, but falling into a pit or lava still costs a life."}, kSwitch},
      {"cheat_armor", {"Cheats", "Infinite vehicle armor", "Your vehicle never breaks down."}, kSwitch},
      {"cheat_lives", {"Cheats", "Infinite lives", "Player 1 never runs out of lives."}, kSwitch},
      {"cheat_grenades", {"Cheats", "Infinite grenades", "Your grenades never run out."}, kSwitch},
      {"cheat_time", {"Cheats", "Infinite time", "The clock never runs down."}, kSwitch},
      // What Picture size changes: kept in the file as ever, and no rows of their own (the section kHidden is on no page)
      {"present_letterbox", {kHidden, "Stretch to fill", "", {"Off", "On"}}, {"true", "false"}},
      {"present_integer_lines", {kHidden, "Integer scale", "", {"Off", "On"}}, {"0", "240"}},
  };
  return rows;
}

using Options = std::map<std::string, std::string>;
inline Options ReadOptionsFile(const std::filesystem::path& file) {
  Options kept;
  std::ifstream f(file);
  const auto trim = [](std::string s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
  };
  for (std::string line; std::getline(f, line);)
    if (const size_t at = line.find('='); at != std::string::npos) kept[trim(line.substr(0, at))] = trim(line.substr(at + 1));
  return kept;
}
inline bool WriteOptionsFile(const std::filesystem::path& file, const Options& kept) {  // whole or not at all
  const std::filesystem::path part = std::filesystem::path(file).concat(".new");
  std::ofstream f(part, std::ios::trunc);
  for (const auto& [name, value] : kept) f << name << " = " << value << "\n";
  f.close();
  std::error_code e;
  if (f) std::filesystem::rename(part, file, e);
  return f && !e;
}
}  // namespace metalslugxx
