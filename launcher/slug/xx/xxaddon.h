// SPDX-License-Identifier: GPL-3.0-only
// The Leona add-on for Metal Slug XX, from the player's own Xbox 360 package (LIVE, PIRS or CON), as it is or in an
// archive. Only one file is copied out of it: 0.id, with the five letters the game looks for. It goes to the place
// where the game looks for add-ons. Without it Leona is locked, as on the console. The archive reader is a template
// argument (recomp::Archive), so this header does not depend on it.
#pragma once
#include <algorithm>
#include <fstream>
#include <optional>
#include <utility>

#include "xxlaunch.h"

namespace xxlaunch {
constexpr const char *kAddOnRow = "Leona add-on (optional)";
constexpr const char *kAddOnWords =
    "Lets you play as Leona. Put your own copy of the add-on in the roms folder, or choose it here. Either the "
    "Xbox 360 file or the zip it's in.";
constexpr uint64_t kAddOnMost = 8 << 20; // bytes. The real one has 57,344.

// A checked add-on, ready to be installed
struct AddOn {
    std::string id;
    xxcopy::Bytes key;
};

inline fs::path AddOnFolder(const Folders &folders) {
    return folders.player / "0000000000000000" / "58410972" / "00000002";
}

// Throws xxcopy::Error with a text for the player.
inline AddOn CheckAddOn(xxcopy::Bytes data) {
    xxcopy::Package package(std::move(data));
    xxcopy::Need(package.title() == xxcopy::kTitle, "This is an Xbox 360 package for a different game.");
    xxcopy::Need(package.type() == 2, "This is Metal Slug XX itself or something else for it, not the Leona add-on.");
    for (size_t i = 0; i < package.files.size(); ++i) {
        if (package.files[i].folder || package.PathOf(i) != "0.id") continue;
        AddOn add_on{package.id(), package.Contents(i, 64)};
        xxcopy::Need(add_on.key.size() >= 5 && !std::memcmp(add_on.key.data(), "leona", 5),
            "This is a different Metal Slug XX add-on, not Leona.");
        return add_on;
    }
    throw xxcopy::Error("This is a different Metal Slug XX add-on, not Leona.");
}

// There once the player took the add-on out: then it is not put back by itself.
inline fs::path TakenOut(const Folders &folders) { return folders.player / "leona-removed.txt"; }

// Reads the add-on from a file the player chose.
template <class Archive> AddOn FindAddOn(const fs::path &file) {
    std::error_code error;
    xxcopy::Need(fs::is_regular_file(file, error), "Couldn't open the file.");
    const auto name = file.u8string();
    Archive archive;
    if (archive.Open(std::string(name.begin(), name.end()))) {
        std::string why = "The Leona add-on isn't in this file.";
        int tried = 0;
        for (const auto &entry : archive.entries) {
            if (entry.size < 0x2000 || entry.size > kAddOnMost || ++tried > 50) continue;
            std::vector<uint8_t> data;
            if (!archive.Read(entry, data)) {
                why = "The file is damaged.";
                continue;
            }
            if (data.size() < 4 ||
                (std::memcmp(data.data(), "LIVE", 4) && std::memcmp(data.data(), "PIRS", 4) &&
                    std::memcmp(data.data(), "CON ", 4)))
                continue;
            try {
                return CheckAddOn(std::move(data));
            } catch (const std::exception &problem) {
                why = problem.what();
            }
        }
        throw xxcopy::Error(why);
    }
    xxcopy::Need(fs::file_size(file, error) <= kAddOnMost && !error, "This is not the Leona add-on.");
    return CheckAddOn(xxcopy::ReadAll(file));
}

inline bool HasAddOn(const Folders &folders) {
    std::error_code error;
    for (const auto &folder : fs::directory_iterator(AddOnFolder(folders), error)) {
        std::error_code ignored;
        if (fs::is_regular_file(folder.path() / "0.id", ignored)) return true;
    }
    return false;
}

inline void PutAddOn(const Folders &folders, const AddOn &add_on) {
    xxcopy::Need(add_on.id.size() == 40, "The package is damaged.");
    // The name the console gives the file.
    const fs::path target = AddOnFolder(folders) / (add_on.id + "58");
    fs::create_directories(target);
    xxcopy::WriteAll(target / "0.id", add_on.key);
    std::error_code error;
    fs::remove(TakenOut(folders), error);
}

// Removes only what PutAddOn made.
inline void RemoveAddOn(const Folders &folders) {
    std::error_code error;
    std::vector<fs::path> all;
    for (const auto &folder : fs::directory_iterator(AddOnFolder(folders), error)) all.push_back(folder.path());
    for (const auto &folder : all) {
        std::error_code ignored;
        fs::remove(folder / "0.id", ignored);
        // This only works if the folder is empty now, so nothing else gets lost.
        fs::remove(folder, ignored);
    }
    fs::create_directories(folders.player, error);
    std::ofstream(TakenOut(folders)) << "The player removed the Leona add-on in the launcher.\n";
}

// Looks for the add-on in these folders (beside the game's file, GunRun's roms folder) and in the folders in them, as a
// console's file lies two or three deep in a copied drive. Files that may be it by their name come first.
template <class Archive>
std::optional<fs::path> LookForAddOn(const fs::path &game, const std::vector<fs::path> &folders) {
    constexpr int kFiles = 100, kLooked = 2000;
    std::vector<std::pair<int, fs::path>> all;
    int looked = 0;
    for (const auto &folder : folders) {
        std::error_code error;
        for (fs::recursive_directory_iterator entry(folder, fs::directory_options::skip_permission_denied, error), end;
            !error && entry != end && ++looked < kLooked; entry.increment(error)) {
            std::error_code ignored;
            if (entry.depth() >= 3) entry.disable_recursion_pending();
            const uint64_t size = entry->is_regular_file(ignored) ? entry->file_size(ignored) : 0;
            if (ignored || size < 0x800 || size > kAddOnMost || entry->path() == game) continue;
            const auto lower = [](std::string text) {
                for (char &letter : text) letter = char(std::tolower(static_cast<unsigned char>(letter)));
                return text;
            };
            const auto path = entry->path().filename().u8string();
            const std::string name = lower(std::string(path.begin(), path.end()));
            // The console's own file has no extension.
            const size_t dot = name.rfind('.');
            const std::string extension = dot == name.npos ? "" : name.substr(dot);
            const bool archive = extension == ".zip" || extension == ".7z";
            if (!archive && dot != name.npos) continue;
            const bool named = !archive || name.find("leona") != name.npos || name.find("xx") != name.npos;
            all.emplace_back(named ? 0 : entry.depth() + 1, entry->path());
        }
    }
    std::sort(all.begin(), all.end());
    if (all.size() > kFiles) all.resize(kFiles);
    for (const auto &file : all) {
        try {
            FindAddOn<Archive>(file.second);
            return file.second;
        } catch (const std::exception &) {
        }
    }
    return std::nullopt;
}

// As XX starts: an add-on lying there is put in by itself, unless the player took it out before.
template <class Archive>
void AddByItself(const Folders &folders, const fs::path &game, const std::vector<fs::path> &places) {
    std::error_code error;
    if (HasAddOn(folders) || fs::exists(TakenOut(folders), error)) return;
    try {
        if (const auto file = LookForAddOn<Archive>(game, places)) PutAddOn(folders, FindAddOn<Archive>(*file));
    } catch (const std::exception &) {
        // The game starts without it, as it did before.
    }
}
} // namespace xxlaunch
