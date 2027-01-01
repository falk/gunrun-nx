// From the repo root, compile this file with lib/neogecomp/machine/neogeo_video.cpp (C++23).
#include "../../lib/neogecomp/machine/neogeo_video.h"
#include "../../lib/neogecomp/runtime/state.h"

#include <cstdio>
#include <cstring>
#include <random>

using neogecomp::NeoVideo;

int main() {
  NeoVideo video, reference;
  std::mt19937 random(42);
  for (int frame = 0; frame < 100; ++frame) {
    // Mix sparse lists, sticky chains, wrapping sprites and lists over the hardware limit.
    for (int n = 1; n <= 380; ++n) {
      const auto entry = n <= 4 * frame ? random() & 0xffff : 0;
      video.s.vram[0x8200 + n] = reference.s.vram[0x8200 + n] = entry;
    }
    for (int line = NeoVideo::kFirstLine; line < NeoVideo::kBlankLine; ++line) {
      if (frame == 0 && line == NeoVideo::kFirstLine + 1) {
        // Load a state with an always-visible sprite over a cached empty list.
        reference.s.vram[0x8201] = 32;
        std::vector<uint8_t> bytes;
        neogecomp::Archive save(bytes, true), load(bytes, false);
        reference.Serialize(save);
        video.Serialize(load);
      }
      video.s.line = reference.s.line = line - 2;
      video.LineBegin();
      reference.LineBegin();
      if (line % 31 == 0) {
        // Sprite 1 has already been scanned when this write lands.
        const auto entry = random() & 0xffff;
        for (auto *chip : {&video, &reference}) {
          chip->WriteRegister(0, 0x8201, 100);
          chip->WriteRegister(2, entry, 104);
        }
      } else {
        // A harmless write outside SCB3 forces the reference to scan every sprite.
        reference.WriteRegister(0, 0x7000, 0);
        reference.WriteRegister(2, 0, 4);
      }
      video.LineEnd(line - 2, nullptr, false);
      reference.LineEnd(line - 2, nullptr, false);
      if (std::memcmp(video.s.active, reference.s.active, sizeof video.s.active)) {
        std::fprintf(stderr, "Sprite list mismatch at frame %d, line %d\n", frame, line);
        return 1;
      }
    }
  }
}
