#pragma once

namespace neogecomp {
class NeoGeo;
}

namespace gunrun_nx {

// Loads an original, self-contained Neo Geo 68000 + Z80/YM2610 + LSPC2 test ROM
// directly into `board` so the full emulation, deko3d, audren, and input pipeline
// can be verified without copyrighted SNK ROM files.
void LoadNeoGeoTestRom(neogecomp::NeoGeo& board);

} // namespace gunrun_nx
