// SPDX-License-Identifier: GPL-3.0-only
// HDR as the player has it: the Display page's HDR row and the HDR settings page of all six games, where they are kept,
// and whether the screen takes it now. One of these is in slug_shader_list.h's ShaderList, which shows the rows and has
// the window made right for it. The choice is kept while a screen can't do it: the picture is then the normal one.
#pragma once

#include "slug_hdr.h"

#include "../recomp-common/settings.h"

#include <chrono>
#include <cmath>
#include <functional>
#include <iterator>

namespace neogecomp {

constexpr const char *kHdrPage = "HDR settings";

inline std::vector<recomp::FeatureInfo> SlugHdrFeature(const char *category = "Display", unsigned flags = 0) {
    recomp::FeatureInfo row{"hdr", category, "HDR",
        "Brighter highlights, for an HDR screen such as the Steam Deck OLED's. Subtle keeps the picture as bright as it is "
        "and lifts only the brightest parts. Strong lifts the whole bright half, best together with a CRT shader.",
        flags, {"Off", "Subtle", "Strong"}};
    row.ids = {"off", "subtle", "strong"};
    row.numbered = {"off", "strong", "subtle"}; // (1 was On)
    return {row};
}

class Hdr {
public:
    std::function<void *()> window; // The game's (its handle; nullptr: none yet)
    bool possible = true;           // A host without a real screen: false
    slughdr::Look look;

    void Read(const std::string &path) {
        path_ = path;
        look.paper = slughdr::UsualPaper();
        if (path_.empty()) {
            return;
        }
        recomp::Ini ini(path_);
        ini.load();
        const int mode = recomp::FeatureValues(ini, SlugHdrFeature())[0];
        on_ = mode != 0;
        look.subtle = mode == 1;
#ifdef __linux__ // For the log
        fprintf(stderr, "HDR: %s in the settings\n", on_ ? "on" : "off");
#endif
        const auto number = [&](const char *key, float usual, float least, float most) {
            const std::string s = ini.get("hdr", key);
            const float v = s.empty() ? usual : static_cast<float>(std::atof(s.c_str()));
            return std::isfinite(v) ? std::clamp(v, least, most) : usual;
        };
        look.peak = number("peak", 1000, 100, 10000);
        look.paper = number("paper_white", look.paper, 40, 1000);
        look.contrast = static_cast<int>(number("contrast", 5, 0, 10));
        look.wide = number("wide", 0, 0, 1) != 0;
        if (on_) {
            Ask();
        }
    }

    bool On() const { return on_; }
    int Mode() const { return !on_ ? 0 : look.subtle ? 1 : 2; } // The row's

    // The picture is to be shown in HDR now
    bool Use() const {
        return on_ && possible && refused_.empty() &&
            (offer_ == slughdr::Offer::Yes || offer_ == slughdr::Offer::Unknown);
    }

    // It was tried, and couldn't be
    void Refuse(const std::string &why) {
        fprintf(stderr, "HDR: %s\n", why.c_str());
        refused_ = why;
    }

    // Asked for each picture: true, the window is to be made right again (another screen, HDR switched in Windows, the
    // surface lost)
    bool Poll(bool lost) {
        if (!on_) {
            return false;
        }
        const auto now = std::chrono::steady_clock::now();
        if (lost) {
            // again at once; gone twice within a few seconds: not until something changes
#ifdef __ANDROID__ // It is gone each time another app was in front
            const bool twice = now - lost_ < std::chrono::seconds(1);
#else
            const bool twice = now - lost_ < std::chrono::seconds(5);
#endif
            lost_ = now;
            Ask();
            if (twice) {
                Refuse("the screen stopped taking it");
            }
            return true;
        }
        if (now - polled_ < std::chrono::seconds(1)) {
            return false;
        }
        polled_ = now;
        // Not shown in it now: HDR may be switched on in Windows any time, looked at every few seconds
        const bool again = offer_ != slughdr::Offer::Yes && offer_ != slughdr::Offer::Unknown && ++waited_ >= 3;
        if (!window || (!slughdr::OfferStale(window()) && !again)) {
            return false;
        }
        waited_ = 0;
        const bool used = Use();
        Ask();
        return Use() != used;
    }

    void Ask() {
        refused_.clear();
        offer_ = possible ? slughdr::Offered(window ? window() : nullptr) : slughdr::Offer::No;
    }

    // ---- the menu's
    static std::vector<std::string> Choices() { return SlugHdrFeature()[0].choices; }

    // Else the row stays on Off
    bool CanChoose() const { return offer_ != slughdr::Offer::No; }

    std::string Description() const {
        const std::string what = SlugHdrFeature()[0].description;
        if (offer_ == slughdr::Offer::No) {
            return "This screen has no HDR, so the picture is the normal one. " + what;
        }
        if (offer_ == slughdr::Offer::SwitchedOff) {
            return "This screen has HDR, but it's switched off in Windows (Settings, System, Display). Until it's on, "
                   "the picture is the normal one.";
        }
#ifdef __APPLE__
        if (on_ && !refused_.empty()) {
            return "HDR couldn't be used: " + refused_ + ". The picture is the normal one.";
        }
#endif
        if (on_ && !refused_.empty()) {
#ifdef __ANDROID__
            return "HDR couldn't be used: " + refused_ + ". The picture is the normal one.";
#endif
            return "HDR couldn't be used: " + refused_ +
                ". The picture is the normal one. On a Steam Deck it needs the OLED model, Game Mode, and HDR on in "
                "Steam's Display settings.";
        }
        return what + (on_ ? " HDR settings, below, has the brightness." : "");
    }

    void Choose(int mode) {
        on_ = mode != 0;
        look.subtle = mode == 1;
#ifdef __linux__
        fprintf(stderr, "HDR: turned %s in the menu\n", on_ ? "on" : "off");
#endif
        Ask();
        if (!path_.empty()) {
            recomp::Ini ini(path_);
            ini.load();
            recomp::SetFeature(ini, SlugHdrFeature(), 0, mode);
            ini.save();
        }
    }

    void Reset() {
        look = {};
        look.paper = slughdr::UsualPaper();
        Choose(0);
        Keep();
    }

    // The page's rows, 0 to 3
    static constexpr int kRows = 4;

    struct Row {
        const char *title, *description;
        std::vector<std::string> choices;
        int usual;
    };

    static const Row &RowOf(int row) {
        static const std::vector<Row> rows = [] {
            std::vector<Row> r{
                {"Peak brightness",
                    "How bright the brightest highlights get, in nits. Set it to what your screen can do: 1000 on a "
                    "Steam Deck OLED.",
                    {}, 0},
                {"Paper white",
                    "How bright an ordinary white is, such as this menu's, in nits. Raise it if the whole picture is "
                    "too dark, lower it for a dark room.",
                    {}, 0},
                {"Contrast", "Higher makes the dark parts darker, lower makes them lighter. 5 is the game's own.",
                    {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"}, 5},
                {"Wide colour", "Stronger colours than the game was drawn with.", {"Off", "On"}, 0},
            };
            for (int i = 0; i < 2; i++) {
                for (const float n : Steps(i)) {
                    r[static_cast<size_t>(i)].choices.push_back(std::to_string(static_cast<int>(n)));
                }
                r[static_cast<size_t>(i)].usual = Nearest(i, i ? slughdr::UsualPaper() : slughdr::Look().peak);
            }
            return r;
        }();
        return rows[static_cast<size_t>(row)];
    }

    int Value(int row) const {
        return row < 2 ? Nearest(row, row ? look.paper : look.peak) : row == 2 ? look.contrast : look.wide;
    }

    void Set(int row, int v) {
        if (row < 2) {
            (row ? look.paper : look.peak) =
                Steps(row)[static_cast<size_t>(std::clamp(v, 0, static_cast<int>(Steps(row).size()) - 1))];
        } else if (row == 2) {
            look.contrast = std::clamp(v, 0, 10);
        } else {
            look.wide = v != 0;
        }
        Keep();
    }

private:
    std::string path_, refused_;
    bool on_ = false;
    int waited_ = 0;
    slughdr::Offer offer_ = slughdr::Offer::Unknown;
    std::chrono::steady_clock::time_point polled_{}, lost_{};

    static const std::vector<float> &Steps(int row) {
        static const std::vector<float> steps[2] = {
            {400, 500, 600, 700, 800, 900, 1000, 1200, 1400, 1600, 2000, 3000, 4000},
            {80, 100, 120, 150, 200, 250, 300, 350, 400, 500, 600}};
        return steps[row];
    }

    static int Nearest(int row, float v) {
        const std::vector<float> &s = Steps(row);
        return static_cast<int>(std::min_element(s.begin(), s.end(), [v](float a, float b) {
            return std::fabs(a - v) < std::fabs(b - v);
        }) - s.begin());
    }

    void Keep() const {
        if (path_.empty()) {
            return;
        }
        recomp::Ini ini(path_);
        ini.load();
        ini.set("hdr", "peak", std::to_string(static_cast<int>(look.peak)));
        ini.set("hdr", "paper_white", std::to_string(static_cast<int>(look.paper)));
        ini.set("hdr", "contrast", std::to_string(look.contrast));
        ini.set("hdr", "wide", look.wide ? "1" : "0");
        ini.save();
    }
};

} // namespace neogecomp
