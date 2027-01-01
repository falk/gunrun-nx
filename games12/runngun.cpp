// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Modified by deaconblue5 for GunRun, December 2026.
// The run-and-gun games' shared features (runtime/runngun.h). All per-board state lives in Board::featureWords so save
// states, rewind, run-ahead and online rollback restore it exactly.
#include "../shared/training/nc/runtime/runngun.h"

#include "../shared/training/nc/runtime/hit_boxes.h"
#include "slug_attack.h"
#include "../shared/slug_debug.h"

#include <algorithm>
#include <string>
#include <vector>

extern "C" uint16_t lspc_vram[0x10000]; // lspc.c

namespace neogecomp::runngun {

namespace {
    Facts g_facts;

    enum Feature {
        kFreePlay,
        kStartStage,
        kToBoss,
        kInvincible,
        kInfHealth,
        kInfLives,
        kInfBombs,
        kInfTime,
        kStartPoint,
        kStartWeapon,
        kInfAmmo,
        kCallVehicle,
        kFeatures
    };
    int g_at[kFeatures];
    int g_debugAt = -1; // The Debug page's rows, one after the other (slug_debug.h)
    int Value(const std::vector<int> &values, Feature f) {
        const int at = g_at[f];
        return at >= 0 && static_cast<size_t>(at) < values.size() ? values[static_cast<size_t>(at)] : -1;
    }

    // Stored in Board::featureWords (saved and restored with every save state / rewind / rollback)
    enum Kept {
        kScoreAttack,     // 1 while a Score attack run or a Speedrun is active, kRush while a Boss Rush is (and on: against one)
        kSeenGame,        // 1 once inGame() has become true in this Score attack run
        kPeakScore,       // highest P1 score seen during this Score attack run
        kBeatBest,        // 1 if this Score attack run has beaten the saved best score
        kTargetStagePlus, // Start at stage choice (stage + 1), or 0 for Off / Score attack
        kUnseenActive,    // 1 while running unseen for Begin at the stage or Score attack
        kBossSkipActive,  // 1 while running unseen through a stage to reach its boss
        kLastStagePlus,   // last stage seen + 1 (so Straight to the boss runs once per stage entry)
        kProtected,       // 1 while invincible (cheat on or running unseen to boss)
        kPointPlus,       // Start in the stage at: the place chosen (Facts::points) + 1, or 0 for its beginning
        kWeaponPlus,      // First weapon chosen + 1, or 0 for the game's own
        kRushedPlus,      // Boss Rush: the last stage whose boss was reached + 1
        kWords
    };
    constexpr uint32_t kRush = 2;
    bool Rushes(const Board &b) {
        return b.featureWords[kScoreAttack] >= kRush;
    }
    static_assert(kWords <= 64, "Board::featureWords holds 64");

    enum class Pending { None, BeginStage, Run };
    Pending g_pending = Pending::None;
    int g_run = 0; // Which (slugattack::Kind)

    // Standard MVS backup RAM credit counter for slot 1 (0xD00034 -> backup[0x34])
    constexpr size_t kMvsCreditOffset = 0x34;

    void OnStart(Board &b) {
        slugattack::Leave(); // A run that is under way ends here
        if (g_facts.start) {
            g_facts.start(b);
        }
        b.featureWords[kBossSkipActive] = 0;
        b.featureWords[kLastStagePlus] = 0;
        b.featureWords[kProtected] = 0;
        b.featureWords[kRushedPlus] = 0;
        if (g_pending == Pending::Run) {
            const bool timed = g_run != slugattack::kScoreRun;
            const uint32_t one = static_cast<uint32_t>(std::max(g_run - slugattack::kBossRush, 0)); // The boss's mission
            slugattack::Begin(SavesDir(), g_run, one && one <= g_facts.bosses.size() ? g_facts.bosses[one - 1] : "");
            b.featureWords[kScoreAttack] = g_run >= slugattack::kBossRush ? kRush + one : 1;
            b.featureWords[kSeenGame] = 0;
            b.featureWords[kPeakScore] = 0;
            b.featureWords[kBeatBest] = 0;
            b.featureWords[kTargetStagePlus] = one;
            b.featureWords[kUnseenActive] = g_facts.unseenTo ? 1u : 0u;
            if (!timed && b.backup.size() > kMvsCreditOffset) {
                b.backup[kMvsCreditOffset] = 0;
            }
        } else if (g_pending == Pending::BeginStage) {
            b.featureWords[kScoreAttack] = 0;
            b.featureWords[kUnseenActive] = g_facts.unseenTo ? 1u : 0u;
        } else {
            b.featureWords[kUnseenActive] = 0;
        }
        g_pending = Pending::None;
    }

    // Whether a place further into the stage is chosen (its boss, or one of its checkpoints), and whether it is reached
    // (the place + 1: a Boss Rush has its own, the last one, which is the boss, whatever the player's setting says)
    int PointOf(const Board &b, const std::vector<int> &values) {
        return Rushes(b) ? static_cast<int>(g_facts.points.size()) : Value(values, kStartPoint);
    }
    bool WantsPoint(const Board &b, const std::vector<int> &values) {
        return g_facts.atPoint ? PointOf(b, values) > 0 : g_facts.bossOn && Value(values, kToBoss) > 0;
    }
    bool AtPoint(const Board &b, const std::vector<int> &values) {
        return g_facts.atPoint ? g_facts.atPoint(b, PointOf(b, values) - 1) : g_facts.bossOn(b);
    }
    // Each stage, as it begins, is run on to the place chosen. Nothing but the board and the features decides it, before
    // each frame, so that online play and replays go alike
    void UpdateSkip(Board &b, const std::vector<int> &values) {
        if (!WantsPoint(b, values) || !g_facts.inStage || !g_facts.stage || !g_facts.inStage(b)) {
            b.featureWords[kBossSkipActive] = 0;
            b.featureWords[kLastStagePlus] = 0;
            return;
        }
        const uint32_t stageKey = static_cast<uint32_t>(g_facts.stage(b) + 1);
        if (b.featureWords[kLastStagePlus] != stageKey) {
            b.featureWords[kLastStagePlus] = stageKey;
            // (a Boss Rush goes to each boss once: not again after a CONTINUE, nor in the ending)
            b.featureWords[kBossSkipActive] = !Rushes(b) || stageKey > b.featureWords[kRushedPlus];
        }
        if (b.featureWords[kBossSkipActive] && AtPoint(b, values)) {
            b.featureWords[kBossSkipActive] = 0;
            b.featureWords[kRushedPlus] = stageKey;
        }
    }

    // ---- The soldier select ----
    // A run, and a mission that is begun, stop at the soldier select, where the player picks. In 2, X, 3, 4 and 5 each
    // player's marker there has this handler as long as the select takes that player's buttons, and the soldier it is
    // on is a byte some way after it. 1 has no select. How to Play comes before the select and is passed unseen.
    struct Select {
        uint16_t ngh;              // The cartridge's own number
        uint32_t opening, handler; // From the screen's first picture until it takes buttons
        size_t soldier;
        const char *names[4];
    };

    constexpr Select kSelects[] = {
        {0x0241, 0x0991BA, 0x0991DE, 0x80, {"Marco", "Tarma", "Eri", "Fio"}},
        {0x0941, 0x0991BA, 0x0991DE, 0x80, {"Marco", "Tarma", "Eri", "Fio"}}, // 2 Turbo
        {0x0250, 0x0C94CC, 0x0C94FC, 0x82, {"Marco", "Tarma", "Eri", "Fio"}},
        {0x0256, 0x043284, 0x0432D4, 0x7E, {"Marco", "Tarma", "Eri", "Fio"}},
        {0x0263, 0x0819DE, 0x081A2E, 0x8C, {"Marco", "Trevor", "Nadia", "Fio"}},
        {0x0268, 0x04E7EC, 0x04E83C, 0x98, {"Marco", "Tarma", "Eri", "Fio"}},
    };

    const Select *SelectOf(const Board &b) {
        static const Select *of = nullptr;
        static bool known = false;
        if (!known) {
            known = true;
            const int ngh = b.program[0x108] << 8 | b.program[0x109];
            for (const Select &s : kSelects) {
                of = s.ngh == ngh ? &s : of;
            }
        }
        return of;
    }

    // Where the first marker is that takes buttons now, or that waits for the screen to open. -1: none.
    int Marker(const Board &b, bool opening = false) {
        const Select *s = SelectOf(b);
        if (!s || !g_facts.inGame || !g_facts.inGame(b)) {
            return -1;
        }
        const uint32_t handler = opening ? s->opening : s->handler;
        for (int at = 0; at < 0x4000; at += 2) {
            const auto *p = &b.ram[static_cast<size_t>(at)];
            if (p[3] == (handler & 0xFF) && p[2] == (handler >> 8 & 0xFF) && p[1] == handler >> 16 && p[0] == 0) {
                return at;
            }
        }
        return -1;
    }

    // For kUnseenActive: on the way to the select, or there, until the mission begins.
    enum Way { kToSelect = 1, kPicking = 2 };

    // For Board::featureWords: the launcher's mission, and whether the attract show's mission was seen gone.
    constexpr int kGoneWord = 62;
    constexpr int kThePlayers = -2;

    // The controls that lead on (0 and up). Or the player has them, or (-1) it is there.
    int ByTheSelect(Board &b, int target, bool further) {
        uint32_t &way = b.featureWords[kUnseenActive], &gone = b.featureWords[kGoneWord];
        if (!g_facts.inGame(b)) {
            return way == kPicking ? -1 : g_facts.unseenTo(b, target, false);
        }
        const int press = b.frame % 30 < 4 ? static_cast<int>(kInButton1) : 0;
        const bool picking = Marker(b) >= 0;
        if (way == kToSelect) {
            if (!picking) {
                // How to Play is passed. Nothing is pressed once the select is up.
                return b.frame >= 4000 ? -1 : Marker(b, true) >= 0 ? 0 : press;
            }
            if (target < 0) {
                return -1;
            }
            way = kPicking;
            gone = 0;
        }
        if (picking) {
            return kThePlayers;
        }
        const bool in = g_facts.inStage(b);
        if (!in) {
            gone = 1;
        } else if (gone) {
            return -1;
        }
        return further ? press : kThePlayers;
    }

    // Unseen now, or on the way there.
    bool Going(const Board &b) {
        const uint32_t way = b.featureWords[kUnseenActive];
        return way == kToSelect || (way == kPicking && Marker(b) < 0);
    }

    // The attract show's own mission can still be in the memory when Start is taken. That isn't the one begun, so it
    // has to be seen gone first.
    int UnseenTo(Board &b, int target, bool toBoss) {
        constexpr int kFresh = 46; // 0: no game yet. 1: the show's mission is still there. 2: gone.
        uint32_t &fresh = b.featureWords[kFresh];
        const bool in = g_facts.inStage && g_facts.inStage(b);
        if (!g_facts.inGame || !g_facts.inGame(b)) {
            fresh = 0;
        } else if (fresh != 2) {
            fresh = in ? 1 : 2;
        }
        if (fresh == 1 && target >= 0 && b.frame < 4000) {
            return b.frame % 30 < 4 ? static_cast<int>(kInButton1) : 0;
        }
        const int bits = g_facts.unseenTo(b, target, toBoss);
        if (bits < 0) {
            fresh = 0;
        }
        return bits;
    }

    int OnUnseen(Board &b, const std::vector<int> &values) {
        const bool rush = Rushes(b), scoreAttack = b.featureWords[kScoreAttack] != 0 && !rush;
        const bool toPoint = !scoreAttack && WantsPoint(b, values);
        if (b.featureWords[kUnseenActive] && g_facts.unseenTo) {
            int target = -1;
            if (rush) {
                target = std::max(static_cast<int>(b.featureWords[kScoreAttack] - kRush) - 1, 0);
            } else if (!scoreAttack) {
                const int chosen = Value(values, kStartStage);
                target = chosen > 0 ? chosen - 1 : 0;
                b.featureWords[kTargetStagePlus] = static_cast<uint32_t>(target + 1);
            }
            if (SelectOf(b)) {
                const int bits = ByTheSelect(b, target, toPoint);
                b.featureWords[kProtected] = toPoint && bits >= 0 ? 1u : 0u;
                if (bits != -1) {
                    return bits < 0 ? -1 : bits;
                }
                b.featureWords[kUnseenActive] = 0;
                if (!scoreAttack) {
                    UpdateSkip(b, values);
                }
                return toPoint && b.featureWords[kBossSkipActive] && !AtPoint(b, values) ? 0 : -1;
            }
            b.featureWords[kProtected] = toPoint ? 1u : 0u;
            const int bits = UnseenTo(b, target, toPoint && !g_facts.atPoint);
            if (bits >= 0) {
                return bits;
            }
            b.featureWords[kUnseenActive] = 0;
            if (!scoreAttack) {
                UpdateSkip(b, values); // (and on from the stage's beginning, still unseen)
            }
        }
        return toPoint && b.featureWords[kBossSkipActive] && !AtPoint(b, values) ? 0 : -1;
    }

    // The vehicle's button goes down: once per press, from whether it is held. (The game's own "just pressed" byte is
    // often cleared again before anybody here can look.)
    constexpr int kAskedWord = 60; // Board::featureWords: who held it last frame, a bit each
    bool AsksNow(Board &b, int side) {
        const uint32_t bit = 1u << side, was = b.featureWords[kAskedWord] & bit, held = g_facts.asks(b, side) ? bit : 0;
        b.featureWords[kAskedWord] = (b.featureWords[kAskedWord] & ~bit) | held;
        return held && !was;
    }

    uint16_t *Fix(Board &) {
        return lspc_vram + 0x7000;
    }

    void OnBeforeFrame(Board &b, const std::vector<int> &values) {
        if (g_debugAt >= 0) {
            const bool may = !b.featureWords[kScoreAttack] && !b.featureWords[kUnseenActive] && !b.featureWords[kBossSkipActive];
            slugdebug::Frame(b, g_facts.makers, may ? values.data() + g_debugAt : nullptr, g_facts.inStage(b), Fix);
        }
        const bool scoreAttack = b.featureWords[kScoreAttack] != 0;
        if (scoreAttack) {
            const bool rush = Rushes(b);
            if (rush && !b.featureWords[kUnseenActive]) {
                UpdateSkip(b, values);
            }
            const bool onTheWay = rush && (Going(b) || b.featureWords[kBossSkipActive]);
            b.featureWords[kTargetStagePlus] = rush ? b.featureWords[kScoreAttack] - kRush : 0;
            b.featureWords[kProtected] = onTheWay;
            if (!rush) {
                b.featureWords[kBossSkipActive] = 0;
            }
            b.featureWords[kPointPlus] = rush ? static_cast<uint32_t>(PointOf(b, values)) : 0;
            b.featureWords[kWeaponPlus] = 0;
            if (g_facts.invincible) {
                g_facts.invincible(b, onTheWay);
            }
            if (onTheWay && g_facts.infiniteTime) { // (the lives stay as they are)
                g_facts.infiniteTime(b);
            }
            // The coins and Start of player 2 are held back where the controls are read (slugattack::Hold).
            // Free play: the player's own, as below.
            if (Value(values, kFreePlay) <= 0) {
                b.dips &= ~0x40u;
            } else {
                b.dips |= 0x40u;
            }
            static int before[kFeatures];
            bool more = false;
            for (const Feature f :
                {kInvincible, kInfHealth, kInfLives, kInfBombs, kInfTime, kStartWeapon, kInfAmmo, kCallVehicle}) {
                const int now = b.featureWords[kUnseenActive] ? 0 : Value(values, f);
                more = more || (now > 0 && before[f] <= 0);
                before[f] = now;
            }
            if (more) {
                slugattack::Say(slugattack::NoCheats());
            }
            return;
        }

        // MVS BIOS free play (DIP 7 clear when On)
        const int fp = Value(values, kFreePlay);
        if (fp <= 0) {
            b.dips &= ~0x40u;
        } else {
            b.dips |= 0x40u;
        }

        if (!b.featureWords[kUnseenActive]) {
            const int chosen = Value(values, kStartStage);
            b.featureWords[kTargetStagePlus] = chosen > 0 ? static_cast<uint32_t>(chosen) : 0u;
        }

        if (!b.featureWords[kUnseenActive]) {
            UpdateSkip(b, values);
        }
        b.featureWords[kPointPlus] = static_cast<uint32_t>(std::max(Value(values, kStartPoint), 0));
        b.featureWords[kWeaponPlus] = static_cast<uint32_t>(std::max(Value(values, kStartWeapon), 0));
        const bool skippingToBoss = (Going(b) && WantsPoint(b, values)) || b.featureWords[kBossSkipActive] != 0;
        const bool inv = skippingToBoss || Value(values, kInvincible) > 0;
        b.featureWords[kProtected] = inv ? 1u : 0u;

        if (g_facts.invincible) {
            g_facts.invincible(b, inv);
        }
        if ((skippingToBoss || Value(values, kInfHealth) > 0) && g_facts.infiniteHealth) {
            g_facts.infiniteHealth(b);
        }
        if ((skippingToBoss || Value(values, kInfLives) > 0) && g_facts.infiniteLives) {
            g_facts.infiniteLives(b);
        }
        if (Value(values, kInfBombs) > 0 && g_facts.infiniteBombs) {
            g_facts.infiniteBombs(b);
        }
        if ((skippingToBoss || Value(values, kInfTime) > 0) && g_facts.infiniteTime) {
            g_facts.infiniteTime(b);
        }
        if (Value(values, kInfAmmo) > 0 && g_facts.infiniteAmmo) {
            g_facts.infiniteAmmo(b);
        }
        for (int side = 0; side < 2 && Value(values, kCallVehicle) > 0 && !skippingToBoss; side++) {
            if (AsksNow(b, side) && g_facts.inStage(b)) {
                g_facts.callVehicle(b, side);
            }
        }
    }

    // The run is over when player 1 plays no more: at the CONTINUE count after the last life, or after the ending.
    void OnAfterFrame(Board &b, const std::vector<int> &) {
        if (b.featureWords[kScoreAttack]) {
            const bool game = g_facts.inGame && g_facts.inGame(b);
            // Nothing counts before the first mission. kSeenGame is 1 at the select and 2 in a mission.
            uint32_t &seen = b.featureWords[kSeenGame];
            if (const Select *s = SelectOf(b); !s) {
                seen = 2;
            } else if (const int at = seen < 2 ? Marker(b) : -1; at >= 0) {
                seen = 1;
                slugattack::Soldier(s->names[b.ram[static_cast<size_t>(at) + s->soldier] & 3]);
            } else if (seen == 1) {
                uint32_t &gone = b.featureWords[kGoneWord];
                if (!g_facts.inStage(b)) {
                    gone = 1;
                } else if (gone) {
                    seen = 2;
                }
            } else if (!seen && !b.featureWords[kUnseenActive]) {
                // No select came.
                seen = 2;
            }
            slugattack::Step(b.ram[0xFDB6], b.ram[0xFDAF], game,
                game && seen == 2 && g_facts.score ? g_facts.score(b) : 0, b.cpuSpeed > 1);
        }
    }

    std::string OnReadout(const Board &b) {
        return b.featureWords[kScoreAttack] && !b.featureWords[kUnseenActive] ? slugattack::Readout() : std::string();
    }

    void OnBeginNow() {
        g_pending = Pending::BeginStage;
    }

    void OnCommand(int which) {
        g_pending = which >= 0 ? Pending::Run : Pending::None;
        g_run = which;
    }
} // namespace

int TargetStage(const Board &b) {
    if (b.featureWords[kTargetStagePlus] == 0) { // (in a run too, but for a Boss Rush against one)
        return -1;
    }
    return static_cast<int>(b.featureWords[kTargetStagePlus]) - 1;
}

bool InScoreAttack(const Board &b) {
    return b.featureWords[kScoreAttack] != 0;
}

bool InBossRush(const Board &b) {
    return Rushes(b);
}

bool Protected(const Board &b) {
    return b.featureWords[kProtected] != 0;
}

int SkippingTo(const Board &b) {
    return b.featureWords[kBossSkipActive] ? static_cast<int>(b.featureWords[kPointPlus]) - 1 : -1;
}

bool PointAhead(const Board &b) {
    return b.featureWords[kPointPlus] != 0 && (b.featureWords[kBossSkipActive] != 0 || b.featureWords[kLastStagePlus] == 0);
}

int ChosenPoint(const Board &b) {
    return static_cast<int>(b.featureWords[kPointPlus]) - 1;
}

int StartWeapon(const Board &b) {
    return static_cast<int>(b.featureWords[kWeaponPlus]) - 1;
}

Game MakeGame(const Facts &facts) {
    g_facts = facts;
    for (int &a : g_at) {
        a = -1;
    }
    Game game;
    const auto add = [&](Feature slot, recomp::FeatureInfo info) {
        g_at[slot] = static_cast<int>(game.features.size());
        game.features.push_back(std::move(info));
    };

    add(kFreePlay,
        {"free_play", "Game", "Free play",
         "No coins: Start begins a game, and a second player joins with their own Start. The board's own free play, its "
         "BIOS's: the game is as an arcade set to free play.",
         0, {"On", "Off"}});

    if (!facts.stages.empty()) {
        std::vector<std::string> choices = {"Off"};
        choices.insert(choices.end(), facts.stages.begin(), facts.stages.end());
        add(kStartStage,
            {"start_stage", kTrainingPage, "Start at stage",
             "A new game starts at the beginning of the stage chosen (Off: as the board). Use Begin at the stage above to "
             "jump straight there now.",
             recomp::kFeatureOwn, std::move(choices)});
    }
    if (facts.bossOn) {
        add(kToBoss,
            {"straight_to_boss", kTrainingPage, "Straight to the boss",
             "Runs the stage unseen with your player out of harm and hands over control right as the stage's boss arrives.",
             0, {}});
    }
    if (facts.atPoint && !facts.points.empty()) {
        std::vector<std::string> choices = {"Beginning"};
        choices.insert(choices.end(), facts.points.begin(), facts.points.end());
        add(kStartPoint,
            {"start_point", kTrainingPage, "Start in the stage at",
             "Every stage starts at its beginning, at a later part, or at its boss: the way there is run unseen, "
             "and you drop in as after a lost life. With Begin at the stage, jumps there now.",
             recomp::kFeatureOwn, std::move(choices)});
    }
    if (!facts.weapons.empty()) {
        std::vector<std::string> choices = {"The game's"};
        choices.insert(choices.end(), facts.weapons.begin(), facts.weapons.end());
        add(kStartWeapon,
            {"start_weapon", "Cheats", "First weapon", "The weapon every life begins with.", recomp::kFeatureOwn, std::move(choices)});
    }
    if (facts.infiniteAmmo) {
        add(kInfAmmo, {"infinite_ammo", "Cheats", "Infinite ammo", "Special weapons never run out.", 0, {}});
    }
    if (facts.callVehicle && facts.asks && facts.vehicle && facts.vehicleButton) {
        add(kCallVehicle,
            {"call_vehicle", "Cheats", std::string("Call the ") + facts.vehicle,
             std::string(facts.vehicleButton) + " brings in the " + facts.vehicle + ", whenever there is none about.", 0, {}});
    }
    if (facts.boxes && facts.boxKinds) {
        const std::vector<recomp::FeatureInfo> boxFeatures = hitboxes::Features(facts.boxKinds);
        game.features.insert(game.features.end(), boxFeatures.begin(), boxFeatures.end());
        game.hitBoxes = facts.boxes;
    }
    if (facts.invincible) {
        add(kInvincible, {"invincible", "Cheats", "Invincibility", "Your character cannot be hit.", 0, {}});
    }
    if (facts.infiniteHealth) {
        add(kInfHealth, {"infinite_health", "Cheats", "Infinite health", "No player's health goes down.", 0, {}});
    }
    if (facts.infiniteLives) {
        add(kInfLives, {"infinite_lives", "Cheats", "Infinite lives", "A player who goes down always has another life.", 0, {}});
    }
    if (facts.infiniteBombs) {
        add(kInfBombs, {"infinite_bombs", "Cheats", "Infinite bombs", "Bombs are refilled as they are used.", 0, {}});
    }
    if (facts.infiniteTime) {
        add(kInfTime, {"infinite_time", "Cheats", "Infinite time", "The stage's clock stands still.", 0, {}});
    }

    if (facts.inStage && slugdebug::FactsOf(facts.makers)) {
        const std::vector<recomp::FeatureInfo> rows = slugdebug::Rows(facts.makers);
        g_debugAt = static_cast<int>(game.features.size());
        game.features.insert(game.features.end(), rows.begin(), rows.end());
    }

    if (facts.score && facts.inGame) {
        game.commands.push_back({"Game", "Score attack",
            "Get the highest score you can on one credit. For one player, from Mission 1, with the arcade's difficulty "
            "and 3 lives. No continues, cheats or rewind. Your best scores are kept. This leaves the game you're in."});
        game.commands.push_back({"Game", SLUG_RUN_TITLE, SLUG_RUN_WORDS});
        // The Boss Rush's own page (slugattack::Kind: all, then one a mission)
        game.commands.push_back({SLUG_RUSH_TITLE, SLUG_RUSH_ALL, SLUG_RUSH_WORDS});
        for (const std::string &boss : facts.bosses) {
            game.commands.push_back({SLUG_RUSH_TITLE, boss, SLUG_RUSH_ONE_WORDS});
        }
        game.command = OnCommand;
        game.readout = OnReadout;
    }

    game.noCheats = InScoreAttack;
    game.start = OnStart;
    game.beforeFrame = OnBeforeFrame;
    game.afterFrame = OnAfterFrame;
    if (facts.unseenTo || facts.bossOn) {
        game.unseen = OnUnseen;
        if (facts.unseenTo && !facts.stages.empty()) {
            game.beginNow = OnBeginNow;
        }
    }
    if (facts.stage) {
        game.stage = facts.stage;
    }
    return game;
}

} // namespace neogecomp::runngun

namespace neogecomp::runngun {
// A save made in a run was loaded: that is a game like any other.
void NoAttack(Board &b) { b.featureWords[kScoreAttack] = 0; }

// At the soldier select of a mission that is begun, or after it.
bool Picking(const Board &b) { return b.featureWords[kUnseenActive] == kPicking; }
} // namespace neogecomp::runngun

// A save loaded in the middle of a stage is not run on to the place chosen.
namespace neogecomp::runngun {
void Loaded(Board &b) {
    // A save made at the soldier select: the mission chosen comes after it.
    if (Picking(b)) {
        return;
    }
    b.featureWords[kUnseenActive] = 0;
    if (b.featureWords[kLastStagePlus] == 0 && g_facts.inStage && g_facts.inStage(b)) {
        b.featureWords[kLastStagePlus] = static_cast<uint32_t>(g_facts.stage(b) + 1);
        b.featureWords[kBossSkipActive] = 0;
    }
}

// The mission it is in, + 1 (0: in none). A mission begun at its first point, though a later place is chosen, is not
// run on.
uint32_t MissionPlus(const Board &b) {
    return g_facts.inStage && g_facts.inStage(b) ? static_cast<uint32_t>(g_facts.stage(b) + 1) : 0;
}

bool GameOn(const Board &b) { return g_facts.inGame && g_facts.inGame(b); }
} // namespace neogecomp::runngun
