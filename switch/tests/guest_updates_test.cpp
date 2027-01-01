#include "../tools/guest_updates.hpp"
#include <cassert>

int main() {
    Updates u;
    u.dispatcher = 2;
    u.sync = 4;
    u.release = 6;
    u.current.resize(16);
    u.regular.resize(16);
    u.delayed.resize(16);
    u.observe(2, 4, 16); // arm in warm-up
    u.observe(2, 8, 16);
    u.frame = 1;
    u.observe(2, 4, 16);
    u.observe(2, 4, 16); // no task traversal between these
    u.observe(6, 8, 4);
    assert(u.passes == 1 && u.exits == 1);
    u.observe(8, 10, 8);
    u.frame = 3;
    u.observe(6, 8, 4);
    assert(u.regular[1] == 0 && u.regular[3] == 4 && u.regular[4] == 8);
    u.observe(8, 10, 12);
    u.observe(8, 10, 16);
    u.observe(0xc00000, 0, 20);
    u.frame = 6;
    u.observe(6, 8, 4);
    assert(u.delayed[3] == 4 && u.delayed[4] == 28 && u.gaps == 1 && u.slowFrames == 3);
    u.frame = 7;
    u.observe(6, 8, 4);
    assert(u.delayed[3] == 4 && u.regular[3] == 4 && u.exits == 4);
}
