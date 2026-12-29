#!/usr/bin/env python3
"""Generate all_games.inc, game_cfg.inc, and gunrun_font.cpp for the Switch build."""
import sys
from pathlib import Path

MSLUG2T_CFG = """# Metal Slug 2 Turbo (hack of Metal Slug 2 with much less slowdown)
name = Metal Slug 2 Turbo
title = Metal Slug 2 Turbo
id = mslug2t
app_id = io.github.tmcleroy.neogecomp.mslug2t
disclaimer = Not affiliated with SNK.
buttons = Shot|Jump|Bomb|D
rom_set = mslug2t
rom_base = mslug2
rom_parent = mslug2 neogeo
rom_name = Metal Slug 2 Turbo
released = 1998-04-02
hardware = neogeo
title_frame = 1020
fix = 241-s1.s1:f3d32f0f
sound_program = 241-m1.m1:94520ebd
rom_changed = 241-p1.p1:2a53c5da=941-p1.p1:df5d6fbc
"""

if sys.argv[1] == '--mslug2t-cfg':
    sys.stdout.write(MSLUG2T_CFG)
    sys.exit(0)

repo = Path(sys.argv[1]).resolve()
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)

GAMES = ('mslug', 'mslug2', 'mslugx', 'mslug3', 'mslug4', 'mslug5')

def read_cfg(gid: str) -> str:
    if gid == 'mslug2t':
        return MSLUG2T_CFG
    return (repo / 'launcher' / 'games' / gid / 'game.cfg').read_text('utf-8')

all_ids = ('mslug', 'mslug2', 'mslug2t', 'mslugx', 'mslug3', 'mslug4', 'mslug5')
all_inc = ''.join(f'{{"{g}", R"cfg({read_cfg(g)})cfg"}},\n' for g in all_ids)
(out / 'all_games.inc').write_text(all_inc, encoding='utf-8')
(out / 'game_cfg.inc').write_text(f'R"cfg({read_cfg("mslug")})cfg"\n', encoding='utf-8')

font_path = repo / 'lib' / 'inter' / 'extras' / 'ttf' / 'Inter-Regular.ttf'
data = font_path.read_bytes()
hex_bytes = ','.join(f'0x{b:02x}' for b in data)
font_cpp = f"""#include <cstddef>
#include <cstdint>

namespace gunrun_nx {{
extern const uint8_t kInterRegularTtf[{len(data)}] = {{{hex_bytes}}};
extern const size_t kInterRegularTtfSize = {len(data)};
}} // namespace gunrun_nx
"""
(out / 'gunrun_font.cpp').write_text(font_cpp, encoding='utf-8')
