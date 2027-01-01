// SPDX-License-Identifier: GPL-3.0-only
// Border: a picture of the player's own in the space the game leaves empty in the window (4:3, a whole multiple, a window
// of another shape), for all six games. The pictures are in the "borders" folder beside the "shaders" one every game shares,
// and the plain ones that come with the games in borders/ beside the program. As port/side_art.h's pictures it is one layer
// the size of the window, handed to whichever draws it (Shading, GpuBase or SDL's renderer: SetWindowLayer).
//
//   a plain picture             fills the window (cut to keep its shape), the game's place cut out of it
//   one with a see-through      (RetroArch's bezel overlays) laid over the game too, unless it would hide more than a
//   middle                      little of it: then cut out as the plain ones are
//   none, missing, broken       no layer at all: black, as without this
//
//   settings.ini   [border] picture = the file's name ("" or none: Off)
#pragma once

#include "slug_shaders.h"

#include "../menu/settings.h"

#include <array>
#include <cctype>
#include <cmath>
#include <map>

namespace neogecomp {

// (slug_border.cpp: stb_image) red in the low byte, alpha in the high; false: not a picture that can be read
bool ReadPicture(const std::filesystem::path &file, std::vector<uint32_t> &pixels, int &width, int &height);

class Border {
public:
    static constexpr const char *kNone = "none"; // (Metal Slug XX: black, where the game would draw its own border)
    bool own = false;  // the game has a border of its own now (4:3): the first choice, and the usual one
    bool off = false;  // it can't show now (a wide shape, or Integer scale): plain black, and the choice is kept
    int version = 0;   // (another number: something changed)
    void Read(const std::string &settingsPath) {
        path_ = settingsPath;
        const std::filesystem::path shaders = OwnShaderFoldersOf(settingsPath).shared;
        folder_ = shaders.empty() ? std::filesystem::path() : shaders.parent_path() / "borders";
        recomp::Ini ini(path_);
        if (!path_.empty()) {
            ini.load();
        }
        name_ = ini.get("border", "picture");
        Look();
    }
    // The folders looked through again
    void Look() {
        namespace fs = std::filesystem;
        files_.clear();
        for (const fs::path &folder : {BuiltInShaders().parent_path() / "borders", folder_}) { // (the player's own over ours of the same name)
            std::error_code error;
            for (fs::directory_iterator at(folder, error), end; !folder.empty() && !error && at != end; at.increment(error)) {
                std::string kind = recomp::shaders::Utf8(at->path().extension());
                std::transform(kind.begin(), kind.end(), kind.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (kind == ".png" || kind == ".jpg" || kind == ".jpeg") {
                    files_[recomp::shaders::Utf8(at->path().filename())] = at->path();
                }
            }
        }
        names_.clear();
        for (const auto &[name, file] : files_) {
            names_.push_back(name);
        }
        if (!name_.empty() && !files_.count(name_)) {
            names_.push_back(name_); // (chosen, and gone: still said)
        }
        std::sort(names_.begin(), names_.end(), [](const std::string &a, const std::string &b) {
            const auto low = [](std::string s) {
                std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return s;
            };
            return low(a) < low(b);
        });
        if (own) {
            names_.erase(std::remove(names_.begin(), names_.end(), kNone), names_.end());
            names_.insert(names_.begin(), kNone);
        } else if (name_ == kNone) {
            name_.clear();
            names_.erase(std::remove(names_.begin(), names_.end(), kNone), names_.end());
        }
        have_.clear(); // (read again: it may have been edited)
        made_ = false;
        version++;
    }

    // ---- the menu's row
    std::vector<std::string> Choices() const {
        std::vector<std::string> list{own ? "The game's own" : "Off"};
        for (const std::string &name : names_) {
            if (own && name == kNone) {
                list.push_back("Off");
                continue;
            }
            const std::string stem = recomp::shaders::Utf8(recomp::shaders::PathOf(name).stem());
            const bool twice = std::count_if(names_.begin(), names_.end(), [&](const std::string &n) { return recomp::shaders::Utf8(recomp::shaders::PathOf(n).stem()) == stem; }) > 1;
            list.push_back(twice ? name : stem);
        }
        return list;
    }
    std::string Description() {
        std::string say = "A picture around the game, where the screen would be black. Put your own in " +
                          recomp::shaders::Utf8(std::filesystem::path(folder_).make_preferred()) +
                          " (png or jpg). RetroArch's bezel overlays work too.";
        if (own) {
            say = "What is shown beside the 4:3 picture. The game's own is the border it was made with, and Off is black. Put your own in " +
                  recomp::shaders::Utf8(std::filesystem::path(folder_).make_preferred()) + " (png or jpg). RetroArch's bezel overlays work too.";
        }
        if (std::getenv("SLUG_PHONE")) { // (its folder is the app's own)
            const size_t from = say.find(" Put your own in "), to = say.find(" RetroArch's bezel");
            if (from != say.npos && to != say.npos) say.erase(from, to - from);
        }
        if (!name_.empty() && !Load()) {
            say = recomp::shaders::Utf8(recomp::shaders::PathOf(name_).filename()) + (files_.count(name_) ? " couldn't be read, so it's left black. " : " wasn't found, so it's left black. ") + say;
        } else if (off) {
            say = "Only shows with 4:3, or when your screen is wider than the picture, and with Picture size on Normal. " + say;
        } else if (full_) {
            say = "Can't be seen now, because the game fills the whole window. " + say;
        }
        return say;
    }
    int Value() const {
        const auto at = std::find(names_.begin(), names_.end(), name_);
        return name_.empty() || at == names_.end() ? 0 : static_cast<int>(at - names_.begin()) + 1;
    }
    void Choose(int value) {
        name_ = value > 0 && value <= static_cast<int>(names_.size()) ? names_[static_cast<size_t>(value) - 1] : "";
        have_.clear();
        made_ = false;
        version++;
        if (!path_.empty()) {
            recomp::Ini ini(path_);
            ini.load();
            ini.set("border", "picture", name_);
            ini.save();
        }
    }

    // ---- what draws
    // The layer for a window of width x height with the game in x, y, w, h. `cut`: the game's place always left free (the
    // menu is drawn in it). True: `pixels` changed; empty: no layer
    bool Frame(float x, float y, float w, float h, int width, int height, bool cut) {
        const int x0 = std::clamp(static_cast<int>(std::floor(x)), 0, width), y0 = std::clamp(static_cast<int>(std::floor(y)), 0, height);
        const int x1 = std::clamp(static_cast<int>(std::ceil(x + w)), x0, width), y1 = std::clamp(static_cast<int>(std::ceil(y + h)), y0, height);
        full_ = x0 <= 1 && y0 <= 1 && x1 >= width - 1 && y1 >= height - 1;
        const std::array<int, 7> now{x0, y0, x1, y1, width, height, cut};
        if (made_ && now == was_) {
            return false;
        }
        was_ = now;
        made_ = true;
        const bool had = !pixels.empty();
        pixels.clear();
        if (name_.empty() || off || full_ || width < 1 || height < 1 || !Load()) {
            return had;
        }
        Fill(width, height);
        size_t hidden = 0;
        for (int row = y0; row < y1; row++) {
            for (int at = x0; at < x1; at++) {
                hidden += pixels[static_cast<size_t>(row) * width + at] >> 24 >= 128;
            }
        }
        if (cut || hidden * 20 > static_cast<size_t>(x1 - x0) * (y1 - y0)) { // (over a twentieth of the game)
            for (int row = y0; row < y1; row++) {
                std::fill_n(pixels.begin() + static_cast<std::ptrdiff_t>(row) * width + x0, x1 - x0, 0u);
            }
        }
        return true;
    }
    std::vector<uint32_t> pixels; // width x height of the last Frame, red in the low byte, alpha in the high

private:
    std::string path_, name_;
    std::filesystem::path folder_;
    std::map<std::string, std::filesystem::path> files_;
    std::vector<std::string> names_;
    std::vector<uint32_t> have_; // (the picture chosen)
    int haveW_ = 0, haveH_ = 0;
    std::array<int, 7> was_{};
    bool made_ = false, full_ = false;

    bool Load() {
        if (!have_.empty()) {
            return true;
        }
        if (name_ == kNone) {
            have_.assign(1, 0xFF000000u);
            haveW_ = haveH_ = 1;
            return true;
        }
        const auto at = files_.find(name_);
        return at != files_.end() && ReadPicture(at->second, have_, haveW_, haveH_);
    }
    // The picture over the whole window: as large as covers it, its middle in the middle, each pixel the mean of what falls on it
    void Fill(int width, int height) {
        pixels.resize(static_cast<size_t>(width) * height);
        const double step = std::min(static_cast<double>(haveW_) / width, static_cast<double>(haveH_) / height); // (of its pixels to one of the window's)
        const double left = (haveW_ - step * width) / 2, top = (haveH_ - step * height) / 2;
        const int n = std::clamp(static_cast<int>(std::ceil(step)), 2, 6);
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                unsigned r = 0, g = 0, b = 0, a = 0;
                for (int j = 0; j < n; j++) {
                    const int sy = std::clamp(static_cast<int>(top + (y + (j + 0.5) / n) * step), 0, haveH_ - 1);
                    for (int i = 0; i < n; i++) {
                        const int sx = std::clamp(static_cast<int>(left + (x + (i + 0.5) / n) * step), 0, haveW_ - 1);
                        const uint32_t c = have_[static_cast<size_t>(sy) * haveW_ + sx], alpha = c >> 24;
                        r += (c & 0xFF) * alpha;
                        g += (c >> 8 & 0xFF) * alpha;
                        b += (c >> 16 & 0xFF) * alpha;
                        a += alpha;
                    }
                }
                pixels[static_cast<size_t>(y) * width + x] = a ? (a / static_cast<unsigned>(n * n)) << 24 | (b / a) << 16 | (g / a) << 8 | r / a : 0;
            }
        }
    }
};

} // namespace neogecomp
