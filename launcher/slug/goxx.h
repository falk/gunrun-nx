// SPDX-License-Identifier: GPL-3.0-only
// Metal Slug XX for go.cpp: its list of settings, and how it is started. The game (engine/metalslugxx.exe) keeps its
// settings in options.txt (xx/metalslugxx_rows.h). They are written from settings.ini before the start and read back
// after it, so what the player changes in the game's own menu also changes in the launcher.
#pragma once
#include "newbuttons.h"
#include "xxgame.h"
#include "xxoptions.h"
#include "xxwait.h"

namespace double_x {
// The engine writes a log of its own for each start, beside the program (on a Mac with the player's files). Newest first.
inline std::vector<fs::path> Logs(const fs::path &engine, const fs::path &player) {
    std::vector<std::pair<fs::file_time_type, fs::path>> all;
    std::error_code error;
    for (const fs::path &folder : {engine / "logs", player / "logs"})
        for (const auto &entry : fs::directory_iterator(folder, error))
            if (entry.path().filename().u8string().rfind("metalslugxx_", 0) == 0 && entry.path().extension() == ".log")
                all.push_back({entry.last_write_time(error), entry.path()});
    std::sort(all.rbegin(), all.rend());
    std::vector<fs::path> paths;
    for (const auto &one : all) paths.push_back(one.second);
    return paths;
}

// After a crash: the end of the newest one, into the log that the launcher keeps and shows
// Returns whether it says that no graphics card here can do Direct3D 12.
inline bool ShowLog(const fs::path &engine, const fs::path &player) {
    const auto logs = Logs(engine, player);
    std::ifstream file;
    if (!logs.empty()) file.open(logs[0], std::ios::binary);
    if (!file) return false;
    file.seekg(0, std::ios::end);
    const auto size = static_cast<long long>(file.tellg());
    file.seekg(std::max(0ll, size - 200000));
    const std::string text((std::istreambuf_iterator<char>(file)), {});
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
    return text.find("Failed to get an adapter supporting Direct3D 12") != std::string::npos;
}

// others: the settings of 1 to 5. Those that are the same in XX are taken from there.
inline std::vector<recomp::FeatureInfo> Settings(const std::vector<recomp::FeatureInfo> &others) {
    const unsigned flags = recomp::kFeatureLauncher;
    std::vector<recomp::FeatureInfo> all;
    for (const Same &same : Table()) {
        const std::string name = same.ours;
        // These have their own title and text, from the game's list.
        if (name.rfind("xx_", 0) == 0 || name == "fps60") {
            const metalslugxx::Row &row = *RowOf(same.its);
            all.push_back({name, "Game", row.shown.name, row.shown.words, flags, row.shown.choices});
            continue;
        }
        for (const recomp::FeatureInfo &setting : others)
            if (setting.name == name) all.push_back(setting);
    }
    // The shader is not in the table: the game reads it from settings.ini itself (MSXX_SETTINGS).
    for (const recomp::FeatureInfo &setting : others)
        if (setting.name == "shader") all.push_back(setting);
    for (recomp::FeatureInfo &setting : all) {
        if (setting.name == "shape")
            setting.description = "The shape of the picture. 4:3 is the original picture.";
        if (setting.name == "area")
            setting.description =
                "Full width lets you walk and shoot across the whole wide picture. "
                "Original shows the same wide picture, but you can only go as far as you could in the "
                "original game. 4:3 always uses Original.";
        if (setting.name == "blood") setting.description = RowOf("blood_white")->shown.words;
        if (setting.name == "play_time") setting.description = RowOf("play_time")->shown.words;
        if (setting.name == "boot") setting.description = "Skips the logos and opens the game at its title.";
        if (setting.name == "input_lag") setting.description = RowOf("input_lag")->shown.words;
        if (setting.name == "rapid_fire") setting.description = "Hold the shoot button to keep firing.";
        if (setting.name == "screen_flashes") setting.description = RowOf("screen_flashes")->shown.words;
        if (setting.name == "sound_filter") setting.description = RowOf("audio_filter_hz")->shown.words;
    }
    // The game knows nothing of these: they are for the start (../../shared/slug_crt.h).
    for (const recomp::FeatureInfo &setting : others)
        if (setting.name.rfind("crt_", 0) == 0) all.push_back(setting);
    all.insert(all.end(), Training().begin(), Training().end());
    return all;
}

// The name of a key in the game's own list (keyboard_input_driver.cpp), from the name SDL uses. Empty for a key the
// game doesn't know.
inline std::string Key(const std::string &sdl) {
    static const std::map<std::string, std::string> other = {{"Return", "Return"}, {"Escape", "Escape"},
        {"Space", "Space"}, {"Tab", "Tab"}, {"Backspace", "Backspace"}, {"Delete", "Delete"}, {"Insert", "Insert"},
        {"Home", "Home"}, {"End", "End"}, {"PageUp", "PageUp"}, {"PageDown", "PageDown"}, {"Up", "Up"},
        {"Down", "Down"}, {"Left", "Left"}, {"Right", "Right"}, {"Left Shift", "Shift"}, {"Right Shift", "Shift"},
        {"Left Ctrl", "Control"}, {"Right Ctrl", "Control"}, {"Left Alt", "Alt"}, {"Right Alt", "Alt"},
        {",", "Comma"}, {".", "Period"}, {"Keypad Enter", "NumpadEnter"}, {"Keypad +", "NumpadPlus"}, {"Keypad -", "NumpadMinus"},
        {"Keypad *", "NumpadStar"}, {"Keypad /", "NumpadSlash"}};
    if (sdl.size() == 1 && isalnum(static_cast<unsigned char>(sdl[0])))
        return std::string(1, static_cast<char>(toupper(static_cast<unsigned char>(sdl[0]))));
    if (sdl.size() == 8 && sdl.rfind("Keypad ", 0) == 0 && isdigit(static_cast<unsigned char>(sdl[7])))
        return "Numpad" + sdl.substr(7);
    if (sdl.size() >= 2 && sdl.size() <= 3 && sdl[0] == 'F' && isdigit(static_cast<unsigned char>(sdl[1]))) return sdl;
    const auto at = other.find(sdl);
    return at == other.end() ? "" : at->second;
}

// Writes the keys into the game's metalslugxx.ini. They go there because that file counts more than the arguments of
// the start. An empty value means no key.
inline void GiveKeys(const recomp::Ini &ini, const fs::path &file) {
    recomp::Ini game_ini(file);
    game_ini.load();
    bool second = false;
    for (const auto &name : kButtons) {
        const std::string second_key = ini.get("keyboard2", name[0]);
        second = second || (!second_key.empty() && second_key != "none");
    }
    for (int player = 0; player < 2; player++) {
        const char *section = player ? "Keyboard2" : "Keyboard1";
        game_ini.set(section, "Enabled", player == 0 || second ? "True" : "False");
        for (const auto &name : kButtons) {
            std::string key = ini.get(player ? "keyboard2" : "keyboard1", name[0]);
            if (key.empty()) key = player ? "none" : name[2]; // (newbuttons.h has written player 2's)
            game_ini.set(section, name[3], Key(key));
        }
    }
    game_ini.save();
}

// The Windows code of a key, from the name SDL uses (0: none, or one without a code here)
inline int KeyCode(const std::string &sdl) {
    static const std::map<std::string, int> other = {{"Return", 13}, {"Space", 32}, {"Tab", 9}, {"Backspace", 8}, {"Delete", 46},
        {"Insert", 45}, {"Home", 36}, {"End", 35}, {"PageUp", 33}, {"PageDown", 34}, {"Up", 38}, {"Down", 40}, {"Left", 37},
        {"Right", 39}, {"Left Shift", 160}, {"Right Shift", 161}, {"Left Ctrl", 162}, {"Right Ctrl", 163}, {"Left Alt", 164},
        {"Right Alt", 165}, {"Pause", 19}, {"ScrollLock", 145}, {"-", 189}, {"=", 187}, {",", 188}, {".", 190}, {"/", 191},
        {";", 186}, {"'", 222}, {"[", 219}, {"]", 221}, {"\\", 220}, {"`", 192}, {"Keypad +", 107}, {"Keypad -", 109},
        {"Keypad *", 106}, {"Keypad /", 111}, {"Keypad .", 110}};
    if (sdl.size() == 1 && isalnum(static_cast<unsigned char>(sdl[0]))) return toupper(static_cast<unsigned char>(sdl[0]));
    if (sdl.size() == 8 && sdl.rfind("Keypad ", 0) == 0 && isdigit(static_cast<unsigned char>(sdl[7]))) return 96 + sdl[7] - '0';
    if (sdl.size() >= 2 && sdl.size() <= 3 && sdl[0] == 'F' && isdigit(static_cast<unsigned char>(sdl[1]))) return 111 + std::stoi(sdl.substr(1));
    const auto at = other.find(sdl);
    return at == other.end() ? 0 : at->second;
}

inline int Run(const std::string &id, const fs::path &engine, const fs::path &rom, const fs::path &folder, bool &full,
    std::wstring start, const std::wstring &from, const std::vector<std::wstring> &rest, const std::vector<recomp::FeatureInfo> &settings) {
    const fs::path program = ProgramOf(engine, "metalslugxx");
    std::error_code error;
    if (!fs::exists(program, error)) return Fail(id, "The game's program is missing: " + program.u8string());
    xxlaunch::Folders folders = xxgame::FoldersOf(folder, engine);
    xxwait::Window *waiting = nullptr;
    // Only the first time: unpack the player's copy, and make the scenery for the sides of the wide picture from it.
    try {
        if (!xxlaunch::HasGame(folders) || !xxlaunch::HasScenery(folders) || fs::is_directory(rom, error) ||
            rom.filename() == "default.xex") {
            // Show a window meanwhile, unless the player gave a folder that is ready to use.

            std::unique_ptr<xxwait::Window> wait;
            if (!xxlaunch::HasScenery(folders) || !(xxlaunch::HasGame(folders) || fs::is_directory(rom, error)))
                wait = std::make_unique<xxwait::Window>(full);
            waiting = wait.get();
            const auto part = [&](int from, int to) {
                return [=](int percent) { return !waiting || waiting->Set(from + percent * (to - from) / 100); };
            };
            xxgame::Chosen source = xxgame::Open(rom);
            part(0, 5)(100);
            xxcopy::Need(source.found.kind != xxcopy::Kind::kNothing, source.found.text.c_str());
            if (source.inside && !xxlaunch::HasGame(folders)) source.inside->Unpack(folders.game, part(5, 40));
            source.inside.reset();
            if (source.unpacked && !xxlaunch::HasGame(folders))
                xxgame::Unpack(rom, source.folder, folders.game, part(5, 40));
            xxlaunch::Prepare(folders, source.found, part(5, 100));
            waiting = nullptr;
        }
    } catch (const std::exception &problem) {
        // The player closed the window.
        if (std::string(problem.what()) == "Cancelled.") return 0;
        return Fail("Metal Slug XX", std::string("Couldn't get the game ready. ") + problem.what());
    }
    xxlaunch::AddByItself<recomp::Archive>(folders, rom, {rom.parent_path(), ROMS_IN(engine.parent_path())});
    const fs::path flag = folders.player / "again.txt";
    SetEnvironmentVariableW(L"MSXX_AGAIN_FILE", flag.c_str());
    SetEnvironmentVariableW(L"MSXX_SETTINGS", fs::absolute(folder / "settings.ini").c_str());
    SetEnvironmentVariableW(L"SLUG_CAPTURES",
        ((fs::absolute(folder).parent_path().filename() == L"user" ? fs::absolute(folder).parent_path() : folder) /
            "Recordings")
            .c_str());
    // On a CRT: the game's own picture for a 4:3 television, 640 x 480
    CrtLink crt(engine, Shared(folder));
    const fs::path crt_choices = fs::absolute(folder) / "crt-choices.txt";
    // Once for each start. The game can ask to be started again (Reset game, Score attack).
    for (;;) {
        recomp::Ini ini(folder / "settings.ini");
        ini.load();
        SetEnvironmentVariableA("SLUG_WINDOW_SHAPE", ini.get("features", "shape").c_str());
        const bool moved = slug::NewButtons(id, ini);
        if (slug::HotKeys(ini) || moved) ini.save();
        metalslugxx::Options options = metalslugxx::ReadOptionsFile(folders.OptionsTxt());
        CrtLink::Wish wish = CrtWish(recomp::FeatureValues(ini, settings), settings);
        wish.width = 640;
        wish.height = 480;
        wish.rate = 60;
        const bool on_crt = crt.On(wish);
        fs::remove(crt_choices, error);
        crt.Environment(crt_choices);
        SetEnvironmentVariableW(L"SLUG_WINDOW", on_crt ? nullptr : (fs::absolute(folder) / "window.txt").c_str());
        Give(ini, settings, options, on_crt);
        GivePads(ini, options);
        xxlaunch::Choose(options, *RowOf("fullscreen"), full || on_crt);
        if (!metalslugxx::WriteOptionsFile(folders.OptionsTxt(), options))
            return Fail(id, "Couldn't write the game's settings to " + folders.player.u8string());
        GiveKeys(ini, folders.player / "metalslugxx.ini");
        fs::remove(flag, error);
        const auto logs = Logs(engine, folders.player);
        for (size_t i = 9; i < logs.size(); i++) fs::remove(logs[i], error);
        std::vector<std::wstring> arguments = {L"--game_data_root=" + folders.game.wstring()};
        static const char *const hot[][3] = {{"pause", "P", "pause_key"}, {"step", "O", "step_key"},
            {"fast_forward", "Tab", "fast_forward_key"}, {"screenshot", "F12", "screenshot_key"}, {"debug_menu", "", "debug_key"}};
        for (const auto &one : hot) {
            const std::string key = ini.get("keyboard1", one[0]);
            const std::string name = one[2];
            arguments.push_back(L"--" + std::wstring(name.begin(), name.end()) + L"=" + std::to_wstring(KeyCode(key.empty() ? one[1] : key)));
        }
        if (start == L"attack") arguments.push_back(L"--score_attack=true");
        else if (start == L"speedrun") arguments.push_back(L"--speedrun=true");
        else if (start.rfind(L"bossrush", 0) == 0) {
            arguments.push_back(L"--boss_rush=true");
            if (start.size() > 8) arguments.push_back(L"--boss_rush_mission=" + start.substr(8));
        }
        // Start at the character select, at the mission chosen in the game's menu.
        else if (start == L"begin")
            arguments.push_back(L"--to_select=true");
        else if (start.size() == 1 && start[0] >= L'1' && start[0] <= L'7') {
            arguments.push_back(L"--start_mission=" + start);
            // Always, so the place chosen in the game's menu doesn't count.
            arguments.push_back(L"--start_area=" + (from.empty() ? L"0" : from));
            arguments.push_back(L"--to_select=true");
        }
        // 4:3: the picture the game has for a 4:3 television, menus too
        const bool four_three = on_crt || ini.get("features", "shape") == "2";
        if (four_three) {
            arguments.push_back(L"--video_mode_width=640");
            arguments.push_back(L"--video_mode_height=480");
        }
        if (four_three && !on_crt) arguments.push_back(L"--resolution_scale=2");  // (sharp menus)
        bool sized = on_crt;
        // The window's last size, if it was for the same shape of the picture. The game writes it (src/ui/window.cpp).
        if (std::ifstream file(folder / "window.txt"); file && !on_crt) {
            int w = 0, h = 0;
            std::string shape;
            if (file >> w >> h >> shape && shape == (ini.get("features", "shape").empty() ? "0" : ini.get("features", "shape")) &&
                w >= 160 && h >= 120 && w <= 8192 && h <= 8192) {
                arguments.push_back(L"--window_width=" + std::to_wstring(w));
                arguments.push_back(L"--window_height=" + std::to_wstring(h));
                sized = true;
            }
        }
        if (four_three && !sized) {
            arguments.push_back(L"--window_width=960");
            arguments.push_back(L"--window_height=720");
        }
        // The Muted switch of the launcher is only for this start.
        for (const std::wstring &given : rest) arguments.push_back(given == L"--mute" ? L"--audio_volume=0" : given);
        std::wstring line = Quote(program.wstring());
        for (const auto &argument : arguments) line += L" " + Quote(argument);
        // The game must not stay open when the launcher closes this program. The job object closes it too.
        HANDLE job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof limit);
        STARTUPINFOW startup = {};
        PROCESS_INFORMATION process;
        startup.cb = sizeof startup;
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                nullptr, folders.player.c_str(), &startup, &process))
            return Fail(id, "Couldn't start the game's program.");
        AssignProcessToJobObject(job, process.hProcess);
        AllowSetForegroundWindow(process.dwProcessId);
        ResumeThread(process.hThread);
        WaitForSingleObject(process.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
        CloseHandle(job);
#ifdef __linux__
        // 127 comes from the system's loader: a library is missing, and the game itself has not run at all.
        if (code == 127)
            return Fail("Metal Slug XX",
                "Metal Slug XX can't start, because this system doesn't have a library it needs, most likely GTK 3. "
                "The other games aren't affected.");
#endif
        recomp::Ini after(folder / "settings.ini");
        after.load();
        metalslugxx::Options chosen = metalslugxx::ReadOptionsFile(folders.OptionsTxt());
        if (std::find(rest.begin(), rest.end(), L"--mute") != rest.end() && chosen["audio_volume"] == "0")
            chosen["audio_volume"] = options["audio_volume"].empty() ? "100" : options["audio_volume"];
        Take(after, settings, chosen, on_crt);
        TakePads(after, options, chosen);
        after.save();
        TakeChoices(crt_choices, folder / "settings.ini", settings, [](int) {});
        crt.Ended();
        if (!on_crt) full = xxlaunch::Chosen(chosen, *RowOf("fullscreen")) == 1;
        std::string word;
        if (std::ifstream file(flag); file) file >> word;
        if (!fs::remove(flag, error)) {
            if (code && ShowLog(engine, folders.player))
                return Fail("Metal Slug XX",
                    "Metal Slug XX needs a graphics card with DirectX 12, and Windows didn't find one. If yours "
                    "has it, update its driver. The other games don't need it.");
            return static_cast<int>(code);
        }
        // A mission chosen in the launcher is only for the first start.
        start = word == "attack" ? L"attack"
            : word == "speedrun" ? L"speedrun"
            : word.rfind("bossrush", 0) == 0 ? std::wstring(word.begin(), word.end())
            : word == "begin"    ? L"begin"
                                 : L"";
    }
}
} // namespace double_x
