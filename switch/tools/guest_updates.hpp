// Host profiler only. Track a full traversal of the task list independently
// of the number of times its sync task polls the hardware.
#pragma once
#include <cstdint>
#include <cstdio>
#include <vector>

struct Updates {
    unsigned dispatcher{}, sync{}, release{}, frame{}, previous{}, tasks{}, passes{}, exits{};
    bool armed{};
    FILE* log{};
    std::vector<uint64_t> current, delayed, regular;
    std::vector<unsigned> used;
    unsigned gaps{}, slowFrames{};

    void observe(unsigned pc, unsigned next, uint64_t cycles) {
        if (pc == dispatcher) {
            if (next != sync) {
                ++tasks;
            } else {
                if (armed && tasks) ++passes;
                tasks = 0;
                armed = true;
            }
        }
        // Split at the first instruction after the poll. Ignore partial
        // intervals at the edges of the measurement.
        if (pc == release) {
            ++exits;
            const unsigned gap = frame - previous;
            const bool slow = previous && gap > 2;
            if (slow) {
                ++gaps;
                slowFrames += gap;
            }
            for (unsigned index : used) {
                if (slow) delayed[index] += current[index];
                if (previous && gap == 2) regular[index] += current[index];
                current[index] = 0;
            }
            used.clear();
            previous = frame;
        }
        if (pc / 2 < current.size() && !(pc & 1)) {
            auto& count = current[pc / 2];
            if (!count) used.push_back(pc / 2);
            count += cycles;
        }
    }
};
