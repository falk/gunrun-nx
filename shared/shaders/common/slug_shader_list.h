// SPDX-License-Identifier: GPL-3.0-only
// The shaders of all six games as the player has them: a list of presets drawn one after another
// (slug_shader_names.h's, or RetroArch .slangp presets of the player's own), each on or off and with its own settings;
// where it is kept; and the menu's rows and pages for it. One class for 3, 4 and 5 (port/main.cpp) and for 1, 2 and X
// (slug_shade.cpp), which give it the window (`follow`) and what draws (`open`).
//
//   settings.ini   [features] shader_id        the first of the list that is on ("off": none is drawn, the list stays)
//                  [shader] own                its name, when it is a preset of the player's own
//                  [shader stack]              the whole list
//                  [shader settings: KEY]      one's settings, as before (recomp-common/shader_params.h)
//   the shared shaders folder:
//                  every-game.ini              the same again, for Use in every game, and [shader] folder: one more
//                  folder of
//                                              presets, chosen in the launcher (RetroArch's own, say). Only ever read
//                                              from.
//                  NAME.slangp                 Save as my preset, of one shader
//                  NAME.slugshaders            the same of several: a .slangp can't hold that
#pragma once

#include "slug_shaders.h"
#include "slug_border.h"
#include "slug_hdr_menu.h"

#include "../recomp-common/menu.h"
#include "../recomp-common/menu_layout.h"
#include "slug_popup.h"

#include <cmath>
#include <functional>
#include <map>
#include <set>

namespace neogecomp {

constexpr const char *kShaderList = "Shader list", *kShaderBrowse = "Choose a shader";
constexpr const char *kStackSection = "shader stack", *kMineExtension = ".slugshaders";
constexpr size_t kMostShaders = 8;

inline bool IsShaderPage(const std::string &page) {
    return page == kShaderList || page == kShaderBrowse || page == recomp::shaders::kParametersPage || page == kHdrPage;
}

// The menu drawn over `pixels`; on the shaders' pages in the left part alone, so that the picture beside it shows what
// a change does
inline void DrawMenuBeside(const recomp::Menu &menu, uint32_t *pixels, int width, int height) {
    if (!IsShaderPage(recomp::SlugPage()) || width < height || menu.Compact()) {
        menu.Draw(pixels, width, height);
        return;
    }
    const int part = std::min(width, std::max(width * 11 / 20, height * 9 / 10));
    std::vector<uint32_t> left(static_cast<size_t>(part) * height);
    for (int y = 0; y < height; y++) {
        std::copy_n(pixels + static_cast<size_t>(y) * width, part, &left[static_cast<size_t>(y) * part]);
    }
    menu.Draw(left.data(), part, height);
    for (int y = 0; y < height; y++) {
        std::copy_n(&left[static_cast<size_t>(y) * part], part, pixels + static_cast<size_t>(y) * width);
    }
}

class ShaderList {
public:
    struct Layer {
        // slug_shader_names.h's, or "own:" and the preset's name ("own:more:..." in the launcher's folder)
        std::string id;
        bool on = true;
        int size = 0;    // port::Shading::Link's
        std::string key; // What its settings are kept by ("": the id)
    };

    // ---- the host's
    std::function<port::Shading *()> open;  // What draws now, or nullptr
    std::function<void(bool again)> follow; // The window made right for Wanted(), and LoadInto called
    std::function<void(int value)> chosen;  // The Shader row's value, for the host's own list of features
    std::string problem;                    // To be said to the player ("" when all is well); the host clears it
    std::function<void()> addBorder;        // On a phone: lets the player choose a picture for it
    Border *border = nullptr;               // The host's, for its row (the last of the Display page's)

    // What draws the shaders: Vulkan, unless the player says OpenGL or it couldn't (then OpenGL, till the row or the
    // shaders change)
    bool Vulkan() const {
#if defined(__ANDROID__) || defined(__APPLE__)
        if (!hdr.Use()) return false; // (only for HDR there: elsewhere OpenGL draws them)
#endif
        return driver_ != 2 && noVulkan_.empty() &&
            std::none_of(layers_.begin(), layers_.end(),
                [&](const Layer &layer) { return layer.on && notByVulkan_.count(layer.id); });
    }

    void RefuseVulkan(const std::string &why) {
        fprintf(stderr, "shader: no Vulkan: %s; OpenGL draws it\n", why.c_str());
        noVulkan_ = why;
        stale = true;
    }

    bool GlWindow() const { return !hdr.Use() && !Vulkan(); }

    // The window there is isn't the one for what is chosen, or no good any more
    bool Another(port::Shading &shading) const {
        return shading.Hdr() != hdr.Use() || shading.Broken() || shading.Vulkan() != Vulkan();
    }

    // After Open with HDR: OpenGL had to draw it after all
    void Opened(port::Shading &shading) {
        if (Vulkan() && !shading.Vulkan()) {
            RefuseVulkan("not in HDR here");
        }
    }

    // Asked for each picture: true, Vulkan stopped working and the window is to be made again
    bool Poll(port::Shading *shading) {
        if (!shading || !shading->Vulkan() || shading->Hdr() || !shading->Broken()) { // HDR: its own Poll first
            return false;
        }
        RefuseVulkan("it stopped working");
        return true;
    }

    Hdr hdr; // Its rows, and whether the window is to be one for it: `Use`
    // The menu's rows are to be made again (Refresh), when the menu has done with a press
    bool stale = true;

    // From settings.ini ("": none is kept). `file`: only that preset, whatever is chosen
    void Read(const std::string &settingsPath, const std::string &file = "") {
        path_ = settingsPath;
        only_ = file;
        hdr.Read(path_);
        const OwnShaderFolders folders = OwnShaderFoldersOf(path_);
        game_ = folders.game;
        shared_ = folders.shared;
        if (!shared_.empty()) {
            everyPath_ = recomp::shaders::Utf8(shared_ / "every-game.ini");
            recomp::Ini ini(everyPath_);
            ini.load();
            every_ = ini.get("shader", "every_game") == "1";
            more_ = recomp::shaders::PathOf(ini.get("shader", "folder"));
        }
        if (path_.empty()) {
            return;
        }
        recomp::Ini ini(path_);
        ini.load();
        driver_ = recomp::FeatureValues(ini, {SlugShaderDriver()})[0];
        std::string last = ini.get("shader", "last");
        const bool changed = !last.empty() && last != Now(ini); // In the launcher, since the game last kept it
        if (every_ && !changed) {
            Copy(everyPath_, path_);
            ini = recomp::Ini(path_);
            ini.load();
            last = ini.get("shader", "last");
        }
        ReadList(ini, last);
        if (every_ && changed) {
            Keep();
        }
    }

    int Value() const {
        return enabled_ && Main() < layers_.size() && layers_[Main()].on ? Number(layers_[Main()].id) : 0;
    }

    // Something is to be drawn with: a window for it is wanted
    bool Wanted() {
        std::string why;
        if (!only_.empty()) {
            return true;
        }
        if (!enabled_ || std::none_of(layers_.begin(), layers_.end(), [](const Layer &layer) { return layer.on; })) {
            return false;
        }
        if (!port::Shading::Available(why)) {
            fprintf(stderr, "shader: %s\n", why.c_str());
            Say(recomp::i18n::TrFormat(
                "No shader: {}", {why.substr(0, why.find(" ("))})); // The system's words are in the log
            return false;
        }
        return true;
    }

    // The list into what draws. False: none of it can be drawn, and the picture is to be shown without
    bool LoadInto(port::Shading &shading, bool again = false) {
        std::vector<port::Shading::Link> links;
        std::vector<std::string> names;
        std::vector<Layer> all = layers_;
        if (only_.empty() && !enabled_) { // HDR without a shader
            all.clear();
        }
        if (!only_.empty()) {
            all = {{"file:" + recomp::shaders::Utf8(recomp::shaders::PathOf(only_).filename())}};
        }
        for (const Layer &layer : all) {
            if (!layer.on) {
                continue; // What was found for it stays: its settings are still there in the menu
            }
            found_.erase(KeyOf(layer));
            std::string why;
            std::string file = only_.empty() ? FileOf(layer.id, why) : only_;
            if (why.empty()) {
                times_[KeyOf(layer)] = TimeOf(file);
                file = Resolved(file, why);
            }
            if (!why.empty()) {
                Fail(layer, why);
                continue;
            }
            links.push_back({KeyOf(layer), file, layer.size});
            names.push_back(layer.id);
        }
        if (again) {
            notByVulkan_.clear();
        }
        shading.LoadList(links, again);
        if (shading.Vulkan()) { // One that Vulkan can't: all of them by OpenGL, which says so if it can't either
            bool all = true;
            for (size_t i = 0; i < shading.Links().size(); i++) {
                if (const std::string &why = shading.Links()[i].problem; !why.empty()) {
                    fprintf(stderr, "shader %s: not by Vulkan: %s\n", names[i].c_str(), why.c_str());
                    notByVulkan_.insert(names[i]);
                    all = false;
                }
            }
            if (!all) {
                stale = true;
                return false;
            }
        }
        recomp::Ini ini(path_);
        if (!path_.empty()) {
            ini.load();
        }
        for (size_t i = 0; i < shading.Links().size(); i++) {
            const port::Shading::Link &link = shading.Links()[i];
            if (!link.problem.empty()) {
                fprintf(stderr, "shader %s: %s\n", link.preset.c_str(), link.problem.c_str());
                Fail({names[i], true, 0, link.key}, ShortReason(link.problem));
                continue;
            }
            Found &found = found_[link.key];
            found.parameters = link.parameters;
            found.values = recomp::shaders::Values(ini, link.key, link.parameters);
            for (size_t p = 0; p < found.parameters.size(); p++) {
                shading.SetParameter(i, found.parameters[p].name, found.values[p]);
            }
        }
        stale = true;
        timed_ = false;
        return shading.Loaded() || shading.Hdr();
    }

    // The menu's background was drawn (Through): the times it took are there
    void Drawn() {
        const port::Shading *shading = open();
        if (timed_ || !shading) {
            return;
        }
        for (const port::Shading::Link &link : shading->Links()) {
            if (link.chain && link.frame < 6) {
                return;
            }
        }
        timed_ = stale = true;
    }

    void Reset() { // Reset all options
        hdr.Reset();
        Driver(0);
        Choose(0);
        if (border) {
            border->Choose(0);
        }
        stale = true;
    }

    // The Shader row
    void Choose(int value, bool draw = true) {
        if (value <= 0 || value >= static_cast<int>(kShaderCount)) {
            enabled_ = false;
        } else {
            const std::string id = value == kYourOwnShader ? "own:" + own_ : std::string(kSlugShaders[value].id);
            Put(id);
            enabled_ = true;
        }
        Keep();
        if (draw) {
            Follow();
        }
    }

    // ---- the menu. Pages() before layout::Tabbed; Rows() once the glue's features, value, setValue, defaultValue and
    // offered are there, with the place of its Shader row, which this answers for from then on; Refresh() when the menu
    // opens and whenever `stale` (then Configure); Command() with the menu's Chosen::Command, true: it was one of these
    void Pages(recomp::MenuConfig &mc) {
        mc.pages.push_back({kShaderList, recomp::layout::kDisplay,
            "Each shader's own settings, presets of your own, and several shaders one after another. The picture "
            "beside the menu changes at once.",
            false});
        mc.pages.push_back({recomp::shaders::kParametersPage, kShaderList, "", false});
        mc.pages.push_back({kShaderBrowse, kShaderList, "", false});
        mc.pages.push_back({kHdrPage, recomp::layout::kDisplay,
            "How bright HDR is on this screen. The picture beside the menu changes at once, and the menu itself is as "
            "bright as Paper white.",
            false});
        recomp::SlugPages(
            {recomp::shaders::kParametersPage, kShaderBrowse}, kShaderBrowse, [this] { return FolderUp(); });
    }

    void Rows(recomp::MenuConfig &mc, recomp::Menu &menu, size_t shaderRow) {
        menu_ = &menu;
        shaderRow_ = shaderRow;
        featuresAt_ = mc.features.size();
        mc.value = [this, before = std::move(mc.value)](size_t row) {
            return row == shaderRow_ ? Value() : row >= featuresAt_ ? RowValue(row - featuresAt_) : before(row);
        };
        mc.setValue = [this, before = std::move(mc.setValue)](size_t row, int v) {
            if (row == shaderRow_) {
                Choose(v);
                Note("");
            } else if (row >= featuresAt_) {
                SetRow(row - featuresAt_, v);
            } else {
                before(row, v);
            }
        };
        mc.defaultValue = [this, before = std::move(mc.defaultValue)](size_t row) {
            return row == shaderRow_ ? 0
                : row >= featuresAt_ ? RowDefault(row - featuresAt_)
                : before             ? before(row)
                                     : 0;
        };
        mc.offered = [this, before = std::move(mc.offered)](size_t row, int choice) {
            return row >= featuresAt_ ? !choice || RowOffered(row - featuresAt_) : !before || before(row, choice);
        };
        if (mc.hotkey) {
            mc.hotkey = [this, before = std::move(mc.hotkey)](
                            size_t row) { return row >= featuresAt_ ? std::string() : before(row); };
        }
    }

    void Refresh(recomp::MenuConfig &mc, bool opening = false) {
        if (opening) {
            Look(false);
        }
        mc.features.resize(featuresAt_);
        mc.commands.erase(std::remove_if(mc.commands.begin(), mc.commands.end(),
                              [](const recomp::MenuCommand &c) { return IsShaderPage(c.category) || c.title == kAddBorder; }),
            mc.commands.end());
        commandsAt_ = mc.commands.size();
        rows_.clear();
        does_.clear();
        const bool phone = getenv("SLUG_PHONE") != nullptr; // (OpenGL draws the shaders there, Vulkan with HDR: shared/slug_phone.h)
        const auto command = [&](const char *page, std::string title, std::string description, Do what, int n = 0) {
            mc.commands.push_back({page, std::move(title), std::move(description)});
            does_.push_back({what, n});
        };
        const auto feature = [&](const char *page, std::string title, std::string description,
                                 std::vector<std::string> choices, int row) {
            mc.features.push_back({page, std::move(title), std::move(description), std::move(choices)});
            rows_.push_back(row);
        };
        if (border) {
            if (opening) {
                border->Look();
            }
            feature(recomp::layout::kDisplay, "Border", border->Description(), border->Choices(), kBorder);
        }
        if (phone && addBorder) {
            command(recomp::layout::kDisplay, kAddBorder,
                "Choose a picture (png or jpg) from your phone. It's in Border the next time you open this menu.",
                Do::AddBorder);
        }
        if (opening && !hdr.On()) {
            hdr.Ask();
        }
        if (!phone || hdr.CanChoose()) {
            feature(recomp::layout::kDisplay, "HDR", hdr.Description(), Hdr::Choices(), kHdr);
        }
        if (!phone && enabled_ && std::any_of(layers_.begin(), layers_.end(), [](const Layer &l) { return l.on; })) {
            const recomp::FeatureInfo f = SlugShaderDriver();
            feature(recomp::layout::kDisplay, f.title,
                f.description +
                    (driver_ != 2 && !Vulkan() ? " Vulkan couldn't draw this one here, so OpenGL does." : ""),
                f.choices, kDriver);
        }
        for (int i = 0; i < Hdr::kRows && hdr.Use(); i++) {
            const Hdr::Row &row = Hdr::RowOf(i);
            feature(kHdrPage, row.title, row.description, row.choices, kHdrRows - i);
        }
        if (phone) {
            return;
        }
        // The list
        for (size_t i = 0; i < layers_.size(); i++) {
            const Layer &layer = layers_[i];
            const std::string why = ProblemOf(layer);
            command(kShaderList,
                std::to_string(i + 1) + ". " + NameOf(layer.id) +
                    (!layer.on                         ? " (off)"
                            : !why.empty() && enabled_ ? " (left out)"
                                                       : ""),
                (why.empty() || !layer.on ? std::string() : why + ". ") + Where(layer) + Cost(layer) +
                    recomp::i18n::Tr("Press for its settings, its place in the list, or to remove it."),
                Do::Layer, static_cast<int>(i));
        }
        if (layers_.size() < kMostShaders) {
            command(kShaderList, layers_.empty() ? "Choose a shader" : "Add a shader",
                phone ? recomp::i18n::Tr(kPhoneChoose) :
                "The ones that come with the game, and any RetroArch preset (.slangp) in your shaders folder: " +
                    recomp::shaders::Utf8(shared_) +
                    (more_.empty() ? std::string(". The launcher can add one more folder, such as RetroArch's.")
                                   : " or " + recomp::shaders::Utf8(more_) + ".") +
                    " Each shader is given the picture the one before it drew. Pixel smoothers (xBRZ, ScaleFX) go "
                    "first, monitors last.",
                Do::Add);
        }
        if (!layers_.empty()) {
            command(kShaderList, "Save as my preset",
                layers_.size() == 1
                    ? "Makes a .slangp of this shader with your settings in your shaders folder. RetroArch can use it "
                      "too."
                    : "Keeps the whole list with its settings in your shaders folder, to choose again later. "
                      "RetroArch's own file can't hold several presets, so this one is for these games only.",
                Do::Save);
        }
        command(kShaderList, "Look for new shaders",
            "Reads the folders and the shaders in use again, after you've added or edited files.", Do::Look);
        if (!layers_.empty()) {
            feature(kShaderList, "Shaders", "Off shows the plain picture and keeps the list.", {}, kEnabled);
        }
        feature(kShaderList, "Use in every game",
            "On: all the games use this list and these settings, and a change in one changes it in all of them. Off: "
            "each game has its own.",
            {}, kEvery);
        // One of them
        if (editing_ < layers_.size()) {
            const Layer &layer = layers_[editing_];
            const char *page = recomp::shaders::kParametersPage;
            command(page, "Choose another", "Another preset in this one's place.", Do::Another);
            if (editing_ > 0) {
                command(page, "Move up", "Draws it before the one above it.", Do::Up);
            }
            if (editing_ + 1 < layers_.size()) {
                command(page, "Move down", "Draws it after the one below it.", Do::Down);
            }
            command(page, "Remove", "Takes it off the list. Its settings are kept.", Do::Remove);
            const Found *found = FoundOf(layer);
            if (found && !found->parameters.empty()) {
                command(page, "Reset its settings",
                    "Puts every setting below back to the preset's own value. To put back only one, choose it and "
                    "press Default (Delete, or X on a gamepad).",
                    Do::Reset);
            }
            if (stay_) {
                recomp::SlugGo(page,
                    static_cast<int>(std::count_if(mc.commands.begin(), mc.commands.end(),
                        [&](const recomp::MenuCommand &c) { return c.category == page; })));
                stay_ = false;
            }
            const std::string why = ProblemOf(layer);
            feature(page, NameOf(layer.id),
                (why.empty() ? std::string() : why + ". ") + Where(layer) + Cost(layer) +
                    recomp::i18n::Tr("Off leaves it out and keeps its settings."),
                {}, kOn);
            if (editing_ + 1 < layers_.size()) {
                feature(page, "Size for the next one",
                    "How large a picture this one hands on. Automatic suits most. A larger one is smoother, but the "
                    "next shader's scanlines get finer and can vanish.",
                    {"Automatic", "1x", "2x", "3x", "4x", "5x", "6x", "Window's"}, kSize);
            }
            steps_ = recomp::shaders::RowsOf(found ? found->parameters : std::vector<recomp::shaders::Parameter>());
            for (size_t i = 0; i < steps_.size(); i++) {
                feature(page, steps_[i].title, steps_[i].description, steps_[i].steps.labels, static_cast<int>(i));
            }
        }
        // The presets to choose from
        for (size_t i = 0; i < places_.size(); i++) {
            const Place &place = places_[i];
            command(kShaderBrowse, place.title,
                place.what == Place::Preset     ? "Draws with it at once. Left and Right go ten rows."
                    : place.what == Place::Mine ? "A list you saved: its shaders go here."
                    : place.what == Place::None ? recomp::shaders::Utf8(at_)
                                                : "Opens the folder. Left and Right go ten rows.",
                Do::Place, static_cast<int>(i));
        }
        stale = false;
    }

    bool Command(int command) {
        if (command < static_cast<int>(commandsAt_) || command >= static_cast<int>(commandsAt_ + does_.size())) {
            return false;
        }
        const auto [what, n] = does_[static_cast<size_t>(command) - commandsAt_];
        const char *one = recomp::shaders::kParametersPage;
        stale = true;
        switch (what) {
        case Do::Layer:
            editing_ = static_cast<size_t>(n);
            recomp::SlugGo(one, 0);
            break;
        case Do::Add:
            Browse(-1);
            break;
        case Do::Another:
            Browse(static_cast<int>(editing_));
            break;
        case Do::Up:
        case Do::Down: {
            const size_t to = what == Do::Up ? editing_ - 1 : editing_ + 1;
            std::swap(layers_[editing_], layers_[to]);
            editing_ = to;
            Keep();
            Follow();
            // On the same row again, though Move up may have come or gone above it
            recomp::SlugGo(one, what == Do::Up ? (to > 0 ? 1 : 0) : (to + 1 < layers_.size() ? 2 : 1));
            Note(NameOf(layers_[to].id) + " is number " + std::to_string(to + 1) + " of " +
                std::to_string(layers_.size()) + " now.");
            break;
        }
        case Do::Remove:
            layers_.erase(layers_.begin() + static_cast<std::ptrdiff_t>(editing_));
            enabled_ = enabled_ && !layers_.empty();
            Keep();
            Follow();
            recomp::SlugGo(kShaderList, static_cast<int>(std::min(editing_, layers_.size())));
            Note("");
            break;
        case Do::Reset:
            if (Found *found = FoundOf(layers_[editing_])) {
                for (size_t i = 0; i < found->parameters.size(); i++) {
                    Set(*found, i, found->parameters[i].initial);
                }
                Write([&](recomp::Ini &ini) {
                    for (const recomp::shaders::Parameter &p : found->parameters) {
                        recomp::shaders::Keep(ini, KeyOf(layers_[editing_]), p, p.initial);
                    }
                });
            }
            Note("Reset to the preset's own values.");
            break;
        case Do::Save:
            SaveMine();
            break;
        case Do::AddBorder:
            addBorder();
            break;
        case Do::Look:
            Look(true);
            Note("The shaders were read again.");
            break;
        case Do::Place:
            Choose(places_[static_cast<size_t>(n)]);
            break;
        }
        return true;
    }

    void Note(const std::string &fine) {
        if (menu_) {
            const std::string &say = problem.empty() ? fine : problem;
            if (!say.empty()) {
                menu_->Note(say);
            }
        }
    }

private:
    struct Found { // One that is drawn with, or why not
        std::vector<recomp::shaders::Parameter> parameters;
        std::vector<float> values;
        std::string problem;
    };

    struct Place {
        enum What { None, Folder, Preset, Mine } what;

        std::string title, id;
        std::filesystem::path path;
    };
    enum class Do { Layer, Add, Another, Up, Down, Remove, Reset, Save, Look, Place, AddBorder };
    static constexpr const char *kAddBorder = "Add a border";
    static constexpr const char *kPhoneChoose =
        "The ones that come with the game, and any RetroArch preset (.slangp) you added in the app's settings, under "
        "Display, Advanced. Each shader is given the picture the one before it drew. Pixel smoothers (xBRZ, ScaleFX) go first, "
        "monitors last.";

    // rows_: these, or a setting's number
    enum {
        kEnabled = -1,
        kEvery = -2,
        kOn = -3,
        kSize = -4,
        kBorder = -5,
        kHdr = -6,
        kDriver = -7,
        kHdrRows = -8 /* And down */
    };

    std::string path_, only_, everyPath_, own_;
    std::filesystem::path game_, shared_, more_;
    bool every_ = false, enabled_ = false, timed_ = false;
    std::vector<Layer> layers_;
    std::map<std::string, Found> found_; // By key
    std::map<std::string, long long> times_;
    recomp::Menu *menu_ = nullptr;
    size_t shaderRow_ = 0, featuresAt_ = 0, commandsAt_ = 0, editing_ = 0;
    std::vector<int> rows_;
    std::vector<std::pair<Do, int>> does_;
    std::vector<recomp::shaders::Row> steps_;
    // Choose a shader: the folder shown ("" the first page; kBundled the games' own), the layer the choice is for
    static constexpr const char *kBundled = "*";
    std::filesystem::path at_, root_;
    std::string prefix_;
    std::vector<Place> places_;
    int target_ = -1;
    bool stay_ = false;    // The menu stays on the switch just used, whatever comes or goes above it
    bool another_ = false; // Choose another, not Add

    // ---- the list
    static int Number(const std::string &id) {
        for (int i = 1; i < static_cast<int>(kShaderCount); i++) {
            if (id == kSlugShaders[i].id && i != kYourOwnShader) {
                return i;
            }
        }
        return id.rfind("own:", 0) == 0 ? kYourOwnShader : 0;
    }

    static const std::vector<recomp::FeatureInfo> &Feature() {
        static const std::vector<recomp::FeatureInfo> list{SlugShaderFeature()};
        return list;
    }

    static std::string Now(const recomp::Ini &ini) {
        const int value = recomp::FeatureValues(ini, Feature())[0];
        return std::string(kSlugShaders[value].id) + "|" +
            (value == kYourOwnShader ? recomp::shaders::Chosen(ini) : "");
    }

    // The one the Shader row shows and changes: the first that is on (none is: the first)
    size_t Main() const {
        const auto on = std::find_if(layers_.begin(), layers_.end(), [](const Layer &layer) { return layer.on; });
        return on == layers_.end() ? 0 : static_cast<size_t>(on - layers_.begin());
    }

    void Put(const std::string &id) {
        const size_t at = Main();
        if (layers_.empty()) {
            layers_.push_back({id});
        } else if (layers_[at].id != id) {
            layers_[at].id = id;
            layers_[at].key.clear();
            layers_[at].key = NewKey(at);
        }
        layers_[at].on = true;
    }

    void ReadList(const recomp::Ini &ini, const std::string &last) {
        layers_.clear();
        const auto of = [&](const recomp::Ini &from, size_t i, const char *what) {
            return from.get(kStackSection, std::to_string(i + 1) + what);
        };
        const int count = std::min(std::atoi(ini.get(kStackSection, "count").c_str()), static_cast<int>(kMostShaders));
        for (int i = 0; i < count; i++) {
            Layer layer{of(ini, i, ""), of(ini, i, " on") != "0",
                std::clamp(std::atoi(of(ini, i, " size").c_str()), -1, 6), of(ini, i, " key")};
            if (Number(layer.id)) {
                layers_.push_back(layer);
                if (std::any_of(
                        layers_.begin(), layers_.end() - 1, [&](const Layer &l) { return KeyOf(l) == KeyOf(layer); })) {
                    layers_.back().key = NewKey(layers_.size() - 1);
                }
            }
        }
        own_ = recomp::shaders::Chosen(ini);
        const int value = recomp::FeatureValues(ini, Feature())[0];
        enabled_ = value != 0;
        if (value && (layers_.empty() || last != Now(ini))) {
            const std::string id = value == kYourOwnShader ? "own:" + own_ : std::string(kSlugShaders[value].id);
            Put(id);
        }
    }

    static void WriteList(recomp::Ini &ini, const std::vector<Layer> &layers) {
        ini.set(kStackSection, "count", std::to_string(layers.size()));
        for (size_t i = 0; i < layers.size(); i++) {
            const std::string n = std::to_string(i + 1);
            ini.set(kStackSection, n, layers[i].id);
            ini.set(kStackSection, n + " on", layers[i].on ? "1" : "0");
            ini.set(kStackSection, n + " size", std::to_string(layers[i].size));
            ini.set(kStackSection, n + " key", layers[i].key);
        }
    }

    template <class Change> void Write(Change change) {
        for (const std::string &path : {path_, every_ ? everyPath_ : std::string()}) {
            if (!path.empty() && only_.empty()) {
                recomp::Ini ini(path);
                ini.load();
                change(ini);
                ini.save();
            }
        }
    }

    void Keep() {
        if (!layers_.empty() && Number(layers_[Main()].id) == kYourOwnShader) {
            own_ = layers_[Main()].id.substr(4);
        }
        Write([&](recomp::Ini &ini) {
            recomp::SetFeature(ini, Feature(), 0, Value());
            recomp::shaders::Choose(ini, own_);
            WriteList(ini, layers_);
            ini.set("shader", "last", Now(ini));
        });
        if (chosen) {
            chosen(Value());
        }
        stale = true;
    }

    int driver_ = 0;                    // SlugShaderDriver's: 0 whichever works, 1 Vulkan, 2 OpenGL
    std::string noVulkan_;              // why Vulkan can't draw to this window ("": it can, as far as is known)
    std::set<std::string> notByVulkan_; // The ids of those it couldn't load

    void Driver(int v) {
        driver_ = v;
        noVulkan_.clear();
        notByVulkan_.clear();
        Write([&](recomp::Ini &ini) { recomp::SetFeature(ini, {SlugShaderDriver()}, 0, v); });
        stale = true;
    }

    void Follow(bool again = false) {
        problem.clear();
        if (!only_.empty()) {
            return;
        }
        follow(again);
        stale = true;
    }

    void Say(const std::string &what) {
        if (problem.empty()) {
            problem = what;
        }
    }

    void Fail(const Layer &layer, const std::string &why) {
        found_[KeyOf(layer)] = {{}, {}, why};
        fprintf(stderr, "shader %s: %s; it is left out\n", layer.id.c_str(), why.c_str());
        Say(recomp::i18n::TrFormat("The shader {} was left out: {}", {NameOf(layer.id), why}));
    }

    // A key no other layer has: the id, or the id and a number (the same preset twice, each with its own settings)
    std::string NewKey(size_t of) const {
        for (int n = 1;; n++) {
            const std::string key = n == 1 ? layers_[of].id : layers_[of].id + "#" + std::to_string(n);
            bool taken = false;
            for (size_t i = 0; i < layers_.size(); i++) {
                taken = taken || (i != of && KeyOf(layers_[i]) == key);
            }
            if (!taken) {
                return n == 1 ? "" : key;
            }
        }
    }

    static std::string KeyOf(const Layer &layer) { return layer.key.empty() ? layer.id : layer.key; }

    Found *FoundOf(const Layer &layer) {
        const auto it = found_.find(KeyOf(layer));
        return it == found_.end() ? nullptr : &it->second;
    }

    std::string ProblemOf(const Layer &layer) {
        const Found *found = FoundOf(layer);
        return found ? found->problem : "";
    }

    static std::string NameOf(const std::string &id) {
        const int number = Number(id);
        if (number && number != kYourOwnShader) {
            return kSlugShaders[number].name;
        }
        const std::filesystem::path name = recomp::shaders::PathOf(id.substr(id.find(':') + 1));
        return name.empty() ? "The first of your own" : recomp::shaders::Utf8(name.stem());
    }

    std::string Where(const Layer &layer) {
        if (Number(layer.id) != kYourOwnShader) {
            return "";
        }
        std::string why;
        const std::string file = FileOf(layer.id, why);
        return file.empty() ? "" : recomp::shaders::Utf8(recomp::shaders::PathOf(file).make_preferred()) + ". ";
    }

    std::string Cost(const Layer &layer) const {
        const port::Shading *shading = open();
        char text[120] = "";
        for (const port::Shading::Link &link : shading ? shading->Links() : std::vector<port::Shading::Link>()) {
            if (link.key == KeyOf(layer) && link.chain && link.milliseconds > 0) {
                std::snprintf(text, sizeof text,
                    getenv("SLUG_PHONE") ? recomp::i18n::Tr("On this phone it takes about %.1f of the %.1f ms there are for each picture. ") :
                    "On this computer it takes about %.1f of the %.1f ms there are for each picture. ",
                    link.milliseconds, 1000.0 / shading->framesPerSecond);
            }
        }
        return text;
    }

    // ---- files
    std::string FileOf(const std::string &id, std::string &why) {
        namespace fs = std::filesystem;
        const int number = Number(id);
        if (number != kYourOwnShader) {
#ifdef MS6_HALF_SIZE // 6 draws its soldiers at half the size of its picture: these two are made for that
            if (id == "xbrz" || id == "scalefx") {
                return recomp::shaders::Utf8(BuiltInShaders() / "slug" / ("6-" + id + ".slangp"));
            }
#endif
            return recomp::shaders::Utf8(BuiltInShaders() / kSlugShaders[number].file);
        }
        std::string name = id.substr(4);
        std::vector<fs::path> in{game_, shared_};
        if (name.empty()) {
            const std::vector<recomp::shaders::Preset> found = recomp::shaders::Find(game_, shared_);
            if (!found.empty()) {
                return recomp::shaders::Utf8(found.front().file);
            }
            why = getenv("SLUG_PHONE")
                ? recomp::i18n::Tr("you haven't added a preset yet. Do it in the app's settings, under Display, Advanced")
                : recomp::i18n::TrFormat("there is no .slangp preset in {}", {recomp::shaders::Utf8(shared_)});
            return "";
        }
        if (name.rfind("more:", 0) == 0) {
            name = name.substr(5);
            in = {more_};
        }
        for (const fs::path &folder : in) {
            std::error_code error;
            if (!folder.empty() && fs::is_regular_file(folder / recomp::shaders::PathOf(name), error)) {
                return recomp::shaders::Utf8(folder / recomp::shaders::PathOf(name));
            }
        }
        why = recomp::i18n::TrFormat("{} wasn't found", {name});
        return "";
    }

    std::string Resolved(const std::string &file, std::string &why) const {
        std::string missing;
        const std::filesystem::path made =
            recomp::shaders::Resolve(recomp::shaders::PathOf(file), {shared_, game_, more_, BuiltInShaders()}, missing);
        if (!missing.empty()) {
            why = recomp::i18n::TrFormat(
                "{} wasn't found. A preset made for RetroArch may need the rest of its shaders in the folder too",
                {missing});
        }
        return recomp::shaders::Utf8(made);
    }

    static long long TimeOf(const std::string &file) {
        std::error_code error;
        const auto when = std::filesystem::last_write_time(recomp::shaders::PathOf(file), error);
        return error ? 0 : static_cast<long long>(when.time_since_epoch().count());
    }

    // The menu opened, or Look for new shaders: the folder shown read again, and the presets in use, if a file has
    // changed
    void Look(bool again) {
        List();
        for (const Layer &layer : layers_) {
            std::string why;
            const auto had = times_.find(KeyOf(layer));
            const std::string file = layer.on && enabled_ ? FileOf(layer.id, why) : "";
            again = again || (!file.empty() && (had == times_.end() || had->second != TimeOf(file))) ||
                (!why.empty() && ProblemOf(layer).empty());
        }
        if (again && enabled_) {
            Follow(true);
        }
    }

    using Raw = std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>>;

    static Raw Sections(const std::string &path) {
        Raw all;
        std::ifstream in(recomp::shaders::PathOf(path), std::ios::binary);
        const auto bare = [](std::string s) {
            const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        };
        for (std::string line; std::getline(in, line);) {
            line = bare(line);
            if (line.size() > 1 && line.front() == '[' && line.back() == ']') {
                all.push_back({line.substr(1, line.size() - 2), {}});
            } else if (const size_t at = line.find('=');
                at != std::string::npos && !all.empty() && line[0] != ';' && line[0] != '#') {
                all.back().second.push_back({bare(line.substr(0, at)), bare(line.substr(at + 1))});
            }
        }
        return all;
    }

    // The shaders' part of one settings file into another
    static void Copy(const std::string &from, const std::string &to) {
        recomp::Ini source(from), ini(to);
        source.load();
        ini.load();
        recomp::SetFeature(ini, Feature(), 0, recomp::FeatureValues(source, Feature())[0]);
        recomp::shaders::Choose(ini, recomp::shaders::Chosen(source));
        for (const auto &[section, values] : Sections(from)) {
            if (section == kStackSection || section.rfind("shader settings: ", 0) == 0) {
                for (const auto &[key, value] : values) {
                    ini.set(section, key, value);
                }
            }
        }
        ini.set("shader", "last", Now(ini));
        ini.save();
    }

    void Every(bool on) {
        std::error_code error;
        std::filesystem::create_directories(shared_, error);
        if (on && !path_.empty()) {
            Keep();
            Copy(path_, everyPath_);
        }
        recomp::Ini ini(everyPath_);
        ini.load();
        ini.set("shader", "every_game", on ? "1" : "0");
        if (shared_.empty() || !ini.save()) {
            Note("The shaders folder can't be written to: " + recomp::shaders::Utf8(shared_));
            return;
        }
        every_ = on;
        Note(on ? "Every game uses this list from its next start." : "Each game has its own shaders again.");
    }

    // ---- the menu's rows
    bool RowOffered(size_t at) const { return at >= rows_.size() || rows_[at] != kHdr || hdr.CanChoose(); }

    int RowValue(size_t at) {
        const int row = at < rows_.size() ? rows_[at] : 0;
        switch (row) {
        case kEnabled:
            return Value() != 0;
        case kBorder:
            return border ? border->Value() : 0;
        case kEvery:
            return every_;
        case kHdr:
            return hdr.CanChoose() ? hdr.Mode() : 0;
        case kDriver:
            return driver_;
        case kOn:
            return editing_ < layers_.size() && layers_[editing_].on;
        case kSize:
            return editing_ < layers_.size() ? (layers_[editing_].size < 0 ? 7 : layers_[editing_].size) : 0;
        default:
            break;
        }
        if (row <= kHdrRows) {
            return hdr.Value(kHdrRows - row);
        }
        const Found *found = editing_ < layers_.size() ? FoundOf(layers_[editing_]) : nullptr;
        const size_t k = static_cast<size_t>(row);
        return found && k < found->values.size() && k < steps_.size() ? steps_[k].steps.IndexOf(found->values[k]) : 0;
    }

    int RowDefault(size_t at) {
        const int row = at < rows_.size() ? rows_[at] : 0;
        return row <= kHdrRows                                  ? Hdr::RowOf(kHdrRows - row).usual
            : row == kEnabled                                   ? Value() != 0
            : row == kOn                                        ? 1
            : row >= 0 && row < static_cast<int>(steps_.size()) ? steps_[static_cast<size_t>(row)].steps.initial
                                                                : 0;
    }

    void Set(Found &found, size_t parameter, float value) {
        found.values[parameter] = value;
        port::Shading *shading = open();
        for (size_t i = 0; shading && i < shading->Links().size(); i++) {
            if (shading->Links()[i].key == KeyOf(layers_[editing_])) {
                shading->SetParameter(i, found.parameters[parameter].name, value);
            }
        }
    }

    void SetRow(size_t at, int v) {
        const int row = at < rows_.size() ? rows_[at] : 0;
        if (row == kEvery) {
            Every(v != 0);
            return;
        }
        if (row == kBorder) {
            border->Choose(v);
            stale = true;
            return;
        }
        if (row <= kHdrRows) {
            hdr.Set(kHdrRows - row, v);
            if (port::Shading *shading = open()) {
                shading->SetLook(hdr.look);
            }
            return;
        }
        if (row == kDriver) {
            Driver(v);
            Follow();
            return;
        }
        if (row == kHdr) {
            if (hdr.CanChoose()) {
                hdr.Choose(v);
                if (port::Shading *shading = open()) {
                    shading->SetLook(hdr.look);
                }
                Follow();
                Note(v && !hdr.Use() ? hdr.Description() : "");
            }
            return;
        }
        if (editing_ >= layers_.size() && row != kEnabled) {
            return;
        }
        if (row >= 0) {
            Found *found = FoundOf(layers_[editing_]);
            const size_t k = static_cast<size_t>(row);
            if (stale || !found || k >= found->values.size() || k >= steps_.size()) {
                return;
            }
            Set(*found, k, steps_[k].steps.ValueAt(v));
            Write([&](recomp::Ini &ini) {
                recomp::shaders::Keep(ini, KeyOf(layers_[editing_]), found->parameters[k], found->values[k]);
            });
            return;
        }
        if (row == kEnabled) {
            enabled_ = v != 0;
            if (v && !layers_.empty()) {
                layers_[Main()].on = true;
            }
        } else if (row == kOn) {
            layers_[editing_].on = v != 0;
            enabled_ = enabled_ || v;
            stay_ = true;
        } else {
            layers_[editing_].size = v == 7 ? -1 : v;
        }
        Keep();
        Follow();
        Note("");
    }

    // ---- Choose a shader
    void Browse(int target) {
        target_ = target;
        another_ = target >= 0;
        List();
        recomp::SlugGo(kShaderBrowse, 0);
    }

    static bool Holds(const std::filesystem::path &folder) { // A preset in it, or under it
        namespace fs = std::filesystem;
        std::error_code error;
        fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, error), end;
        for (; !error && it != end; it.increment(error)) {
            const std::string kind = recomp::shaders::detail::Lower(recomp::shaders::Utf8(it->path().extension()));
            if (kind == recomp::shaders::kExtension || kind == kMineExtension) {
                return true;
            }
            if (it.depth() > 8) {
                it.disable_recursion_pending();
            }
        }
        return false;
    }

    void List() {
        namespace fs = std::filesystem;
        namespace sh = recomp::shaders;
        places_.clear();
        std::error_code error;
        if (at_ == kBundled) {
            places_.push_back({Place::Folder, "< Back to the folders", "", {}});
            for (int i = 1; i < kYourOwnShader; i++) {
                places_.push_back({Place::Preset, kSlugShaders[i].name, kSlugShaders[i].id, {}});
            }
            return;
        }
        if (!at_.empty() && !fs::is_directory(at_, error)) {
            at_.clear();
        }
        if (at_.empty()) {
            const fs::path last = more_.has_filename() ? more_ : more_.parent_path();
            places_.push_back({Place::Folder, "The ones that come with the game", "", kBundled});
            for (const auto &[title, folder] : {std::pair<std::string, fs::path>{"Your shaders folder", shared_},
                     {"This game's shaders folder", game_},
                     {"More: " + sh::Utf8(last.parent_path().filename() / last.filename()), more_}}) {
                if (!folder.empty() && fs::is_directory(folder, error)) {
                    places_.push_back({Place::Folder, title, folder == more_ ? "own:more:" : "own:", folder});
                }
            }
            return;
        }
        const bool top = at_ == root_;
        places_.push_back({Place::Folder, top ? "< Back to the folders" : "< Up from " + sh::Utf8(at_.filename()), "",
            top ? fs::path() : at_.parent_path()});
        std::vector<Place> folders, presets;
        fs::directory_iterator it(at_, fs::directory_options::skip_permission_denied, error), end;
        for (; !error && it != end; it.increment(error)) {
            std::error_code ignored;
            const fs::path &path = it->path();
            const std::string kind = sh::detail::Lower(sh::Utf8(path.extension()));
            if (it->is_directory(ignored)) {
                if (Holds(path)) {
                    folders.push_back({Place::Folder, sh::Utf8(path.filename()) + "/", "", path});
                }
            } else if (kind == sh::kExtension || kind == kMineExtension) {
                std::string name = sh::Utf8(path.lexically_relative(root_));
                std::replace(name.begin(), name.end(), '\\', '/');
                presets.push_back({kind == sh::kExtension ? Place::Preset : Place::Mine, sh::Utf8(path.stem()),
                    prefix_ + name, path});
            }
        }
        for (std::vector<Place> *some : {&folders, &presets}) {
            std::sort(some->begin(), some->end(),
                [](const Place &a, const Place &b) { return sh::detail::Lower(a.title) < sh::detail::Lower(b.title); });
            places_.insert(places_.end(), some->begin(), some->end());
        }
        if (folders.empty() && presets.empty()) {
            places_.push_back({Place::None, "No .slangp presets here yet", "", {}});
        }
    }

    bool FolderUp() { // Back, and the first row: true, there was one
        if (at_.empty()) {
            if (another_ && editing_ < layers_.size()) { // back to the one it was for
                recomp::SlugGo(recomp::shaders::kParametersPage, 0);
                return stale = true;
            }
            return false;
        }
        const std::filesystem::path from = at_;
        at_ = at_ == kBundled || at_ == root_ ? std::filesystem::path() : at_.parent_path();
        List();
        int row = 0;
        for (size_t i = 1; i < places_.size(); i++) {
            row = places_[i].what == Place::Folder && places_[i].path == from ? static_cast<int>(i) : row;
        }
        recomp::SlugGo(kShaderBrowse, row);
        return stale = true;
    }

    void Choose(const Place &chosen) {
        const Place place = chosen; // The list is about to change
        if (place.what == Place::None) {
            return;
        }
        if (place.what == Place::Folder) {
            if (place.title[0] == '<') {
                FolderUp();
                return;
            }
            if (at_.empty() && place.path != kBundled) {
                root_ = place.path;
                prefix_ = place.id;
            }
            at_ = place.path;
            List();
            recomp::SlugGo(kShaderBrowse, places_.size() > 1 ? 1 : 0);
            return;
        }
        std::vector<Layer> put{{place.id}};
        std::map<std::string, std::vector<std::pair<std::string, std::string>>> settings;
        if (place.what == Place::Mine) {
            recomp::Ini ini(recomp::shaders::Utf8(place.path));
            ini.load();
            ShaderList saved;
            saved.ReadList(ini, "");
            put = saved.layers_;
            for (const auto &[section, values] : Sections(recomp::shaders::Utf8(place.path))) {
                settings[section] = values;
            }
            if (put.empty()) {
                menu_->Note("There is nothing in this file.");
                return;
            }
        }
        const bool adding = target_ < 0 || target_ >= static_cast<int>(layers_.size());
        if (layers_.size() + put.size() - (adding ? 0 : 1) > kMostShaders) {
            menu_->Note("The list has room for " + std::to_string(kMostShaders) + " shaders. Remove one first.");
            return;
        }
        if (adding) {
            target_ = static_cast<int>(layers_.size());
        } else {
            put[0].size = place.what == Place::Mine ? put[0].size : layers_[static_cast<size_t>(target_)].size;
            layers_.erase(layers_.begin() + target_);
        }
        for (size_t i = 0; i < put.size(); i++) {
            const size_t at = static_cast<size_t>(target_) + i;
            const std::string was = KeyOf(put[i]);
            put[i].key.clear();
            layers_.insert(layers_.begin() + static_cast<std::ptrdiff_t>(at), put[i]);
            layers_[at].key = NewKey(at);
            if (place.what == Place::Mine) {
                Write([&](recomp::Ini &ini) {
                    const std::string to = recomp::shaders::Section(KeyOf(layers_[at]));
                    for (const auto &[section, values] : Sections(path_)) { // What was kept by that name goes
                        for (const auto &[key, value] :
                            section == to ? values : std::vector<std::pair<std::string, std::string>>()) {
                            ini.set(to, key, "");
                        }
                    }
                    for (const auto &[key, value] : settings[recomp::shaders::Section(was)]) {
                        ini.set(to, key, value);
                    }
                });
            }
        }
        editing_ = static_cast<size_t>(target_);
        enabled_ = true;
        Keep();
        Follow();
        Note(place.title + " is number " + std::to_string(target_ + 1) + " in the list.");
    }

    // ---- Save as my preset: never over a file that is there
    void SaveMine() {
        namespace fs = std::filesystem;
        namespace sh = recomp::shaders;
        std::error_code error;
        fs::create_directories(shared_, error);
        const bool one = layers_.size() == 1;
        const std::string base =
            "My " + NameOf(layers_[0].id) + (one ? "" : " and " + std::to_string(layers_.size() - 1) + " more");
        std::string name;
        for (const char c : base) {
            name += std::string("<>:\"/\\|?*").find(c) == std::string::npos ? c : '-';
        }
        fs::path file;
        for (int n = 1; n < 1000; n++) {
            file = shared_ /
                sh::PathOf(name + (n > 1 ? " " + std::to_string(n) : "") + (one ? sh::kExtension : kMineExtension));
            if (!fs::exists(file, error)) {
                break;
            }
        }
        bool fine = !shared_.empty() && !fs::exists(file, error);
        std::string why;
        if (fine && one) {
            const std::string from = FileOf(layers_[0].id, why);
            const Found *found = FoundOf(layers_[0]);
            if (from.empty() || !found || found->parameters.size() != found->values.size() || !found->problem.empty()) {
                menu_->Note("Only a shader that is drawn now can be saved.");
                return;
            }
            // By its path from here when it is under this folder too, so that the folder can be moved
            const fs::path full = fs::absolute(sh::PathOf(from), error).lexically_normal(),
                           beside = full.lexically_relative(fs::absolute(shared_, error).lexically_normal());
            std::string path = sh::Utf8(beside.empty() || *beside.begin() == ".." ? full : beside);
            std::replace(path.begin(), path.end(), '\\', '/');
            std::ofstream out(file, std::ios::binary);
            out << "#reference \"" << path << "\"\n";
            for (size_t i = 0; i < found->parameters.size(); i++) {
                const sh::Parameter &p = found->parameters[i];
                if (!sh::detail::Near(found->values[i], p.initial, p.step > 0.0f ? p.step : 1e-3f)) {
                    char text[48];
                    std::snprintf(text, sizeof text, "%.6g", static_cast<double>(found->values[i]));
                    out << p.name << " = \"" << text << "\"\n";
                }
            }
            fine = static_cast<bool>(out.flush());
        } else if (fine) {
            recomp::Ini ini(sh::Utf8(file));
            recomp::SetFeature(ini, Feature(), 0, Number(layers_[Main()].id));
            sh::Choose(ini, Number(layers_[Main()].id) == kYourOwnShader ? layers_[Main()].id.substr(4) : "");
            WriteList(ini, layers_);
            for (const auto &[section, values] : Sections(path_)) {
                for (const Layer &layer : layers_) {
                    if (section == sh::Section(KeyOf(layer))) {
                        for (const auto &[key, value] : values) {
                            ini.set(section, key, value);
                        }
                    }
                }
            }
            fine = ini.save();
        }
        menu_->Note(!fine ? "It couldn't be saved in " + sh::Utf8(shared_)
                          : "Saved as " + sh::Utf8(file.filename()) + " in your shaders folder." +
                    (one ? "" : " For these games only: a RetroArch preset can't hold several."));
        List();
    }
};

} // namespace neogecomp
