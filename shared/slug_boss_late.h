// What the boss health bar and Boss Rush see in Metal Slug 6 and XX, whose things are made alike: what one does now (its
// step) and a 16-bit health that a hit makes smaller. Read only.
#pragma once
#include "slug_boss.h"

namespace slugboss {
// where: the stage in 6, the mission in XX. Bosses fought together share a bar; a next form gets a new one. last: with
// this one the mission's boss is beaten
struct Late {
    int where;
    const char *name;
    uint32_t from, to;
    bool last = true;
};
inline constexpr Late kSix[] = {{3, "Bull Drill", 0x8C0EF500, 0x8C0F0500}, {7, "Iron Sentinel", 0x8C0F8E00, 0x8C0F8F00, false},
    {7, "Iron Sentinel", 0x8C0FAE00, 0x8C0FAF00}, {13, "Brain Robot", 0x8C0FF400, 0x8C0FF700}, {17, "Elder Centipede", 0x8C108C00, 0x8C108E00},
    {23, "Invader King", 0x8C10DD00, 0x8C110238, false}}; // (the last boss waits above the climb until then, and has a step of his own for the last hit)
inline constexpr Late kXx[] = {{1, "Iron Death Worm", 0x823D64D8, 0x823D64D9}, {2, "Crablops", 0x82387D08, 0x82387D09}, {3, "Destroyed Crablops", 0x82394548, 0x82394549},
    {3, "Destroyed Crablops", 0x82398FF0, 0x82398FF1}, {4, "Fall Climber", 0x823C7198, 0x823C7199}, {5, "The Union", 0x823A2870, 0x823A2871}, {5, "The Union", 0x823A3A58, 0x823A3A59},
    {5, "The Union", 0x823A30B0, 0x823A30B1}, {6, "Rebel Gigant", 0x823AF960, 0x823AF961}, {7, "Kraken", 0x823B1E78, 0x823B1E79, false},
    {7, "Kraken", 0x823BCC40, 0x823BCC41}};

template <int N> std::vector<std::string> BossNames(const Late (&bosses)[N]) {
    std::vector<std::string> names;
    int before = 0;
    for (const Late &boss : bosses) AddName(names, before, boss.where, boss.name);
    return names;
}

class LateFight {
public:
    void Lost() { now = {}, before = 0, end = false; }

    // object(i, step, health) says what the i-th of `count` things does and has. over: the game says he is beaten
    template <int N, class Object>
    Look Step(const Late (&bosses)[N], int where, int count, bool over, Object object) {
        if (where != at) Lost();
        at = where;
        if (now.beaten) return now;
        int health = 0;
        for (int i = 0; i < count; i++) {
            uint32_t step = 0;
            int left = 0;
            object(i, step, left);
            if (left <= 0) continue;
            for (const Late &boss : bosses)
                if (boss.where == where && step >= boss.from && step < boss.to) health += left, end = end || boss.last, now.name = boss.name;
        }
        if (health > before) now.full = health; // The beginning, or his next form
        before = now.health = health;
        now.beaten = now.fight && (over || (end && !health));
        now.fight = !now.beaten && (now.fight || health); // (between two forms the bar is empty)
        return now;
    }

private:
    Look now;
    int at = -1, before = 0;
    bool end = false; // The last form is there
};
} // namespace slugboss
