"""calls.py [3] [4] [5]: puts this folder's calls into the translated code. Reads slug-private/translated/N/68k, writes the files that change (eight for 3, four for 4 and 5) to slug-private/patched/N.
Where: the instruction's address in the game's program. leavers (margin/leavers.h): what the game takes off the screen goes on out as a picture; fps60: a drawing of an object goes into the list; bridge (3, margin/bridge.h): the ground under the feet at the edge of Mission 1's boss's bridge; lift (3, margin/lift.h): the same for a lift in Mission 3; ape (3, margin/ape.h): Mission 2's ape and the game's restart."""
import re,sys
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H.parent/'tools'));import slugbuild as B
STORE,FREE,REJECT,ATTACK=(f'        if (leavers::on) leavers::at(leavers::{w}, &c.bus, c.a);\n' for w in('Store','Free','Reject','Attack'))
MADE='        if (fps60::on) fps60::made(c.a[0] & 0xffff, c.a[6], c.d[0], c.d[7]);\n'
BRIDGE='        bridge::look(c);\n'
NEAR,LIFT='        lift::near(c);\n','        lift::look(c);\n'
APE='        ape::clear(c);\n'
AT={'3':{'001':(0x5902,FREE),'005':(0xDD5A,STORE+MADE),'007':(0x18220,BRIDGE),'008':(0x1A02A,REJECT),'009':(0x1A9E8,ATTACK),'010':(0x1E734,NEAR),'011':(0x1E7C8,LIFT),'047':(0x5C8BA,APE)},
    '4':{'000':(0x2262,FREE),'003':(0x7F02,ATTACK),'020':(0x9AA64,STORE+MADE),'025':(0xB1C98,REJECT)},
    '5':{'000':(0x299C,FREE),'005':(0xCDFC,STORE+MADE),'008':(0x1AAFC,REJECT),'014':(0x4AE4A,ATTACK)}}
# What leaves the picture (margin/foe.h): the three tests, a thing's own limits, and where a shot gives its enemy something back. In files of AT too.
LOOK='        foe::look(c.bus, c.d, c.a);\n'
GIVE='        foe::gives(c.bus, c.a);\n'
OWN=lambda n:'    foe::own(c.bus, 0x%X, c, c.a);\n'%n # (before a branch)
FOE={'3':[('008',0x19FB0,LOOK),('008',0x1A034,LOOK),('008',0x1A0B2,LOOK),('109',0x9E5AC,GIVE),('122',0xC3BCA,GIVE),('122',0xC3C2A,GIVE),
         ('024',0x960B4,OWN(0x960B4)),('030',0xBA8A2,OWN(0xBA8A2)),('043',0x3C358,OWN(0x3C358)),
         ('045',0x4EE34,OWN(0x4EE34)),('052',0x8ECB0,OWN(0x8ECB0)),('052',0x8ED78,OWN(0x8ED78)),
         ('052',0x8FB5A,OWN(0x8FB5A)),('053',0x93C42,OWN(0x93C42)),('053',0x93DBE,OWN(0x93DBE)),
         ('053',0x994C4,OWN(0x994C4)),('053',0x99768,OWN(0x99768)),('054',0xA169A,OWN(0xA169A)),
         ('055',0xA460A,OWN(0xA460A)),('061',0xCDBA2,OWN(0xCDBA2)),('061',0xD3280,OWN(0xD3280)),
         ('061',0xD3352,OWN(0xD3352)),('076',0x2CE80,OWN(0x2CE80)),('087',0x5CBDC,OWN(0x5CBDC)),
         ('090',0x64216,OWN(0x64216)),('096',0x77EDE,OWN(0x77EDE)),('097',0x796EC,OWN(0x796EC)),
         ('102',0x883DA,OWN(0x883DA)),('102',0x88594,OWN(0x88594)),('107',0x9853A,OWN(0x9853A)),
         ('112',0xA75EE,OWN(0xA75EE)),('116',0xB2214,OWN(0xB2214)),('116',0xB24F2,OWN(0xB24F2)),
         ('121',0xC2536,OWN(0xC2536)),('123',0xC65B4,OWN(0xC65B4)),('124',0xC875A,OWN(0xC875A)),
         ('130',0xDF5E2,OWN(0xDF5E2)),('133',0xEB584,OWN(0xEB584))],
    '4':[('025',0xB1C1E,LOOK),('025',0xB1CA2,LOOK),('025',0xB1D20,LOOK),('058',0x3DDF4,GIVE),
         ('006',0x19D20,OWN(0x19D20)),('032',0x10280,OWN(0x10280)),('035',0x54BBE,OWN(0x54BBE)),
         ('038',0x87002,OWN(0x87002)),('038',0x870CA,OWN(0x870CA)),('043',0xCC3E,OWN(0xCC3E)),
         ('056',0x33280,OWN(0x33280)),('061',0x452C2,OWN(0x452C2)),('063',0x4B3D4,OWN(0x4B3D4)),
         ('063',0x4CAC8,OWN(0x4CAC8)),('080',0x78B8A,OWN(0x78B8A)),('080',0x7A4EC,OWN(0x7A4EC)),
         ('080',0x7A7CA,OWN(0x7A7CA)),('082',0x7F7C4,OWN(0x7F7C4)),('082',0x7F97E,OWN(0x7F97E)),
         ('098',0xC0118,OWN(0xC0118))],
    '5':[('008',0x1AA82,LOOK),('008',0x1AB06,LOOK),('008',0x1AB84,LOOK),
         ('025',0xCC5F4,OWN(0xCC5F4)),('030',0x23BBE,OWN(0x23BBE)),('033',0x5F754,OWN(0x5F754)),
         ('033',0x6092E,OWN(0x6092E)),('034',0x7AF1E,OWN(0x7AF1E)),('034',0x7E4B2,OWN(0x7E4B2)),
         ('036',0x95378,OWN(0x95378)),('038',0xD44E0,OWN(0xD44E0)),('039',0xD46F0,OWN(0xD46F0)),
         ('052',0x22C6C,OWN(0x22C6C)),('053',0x22D42,OWN(0x22D42)),('053',0x2517A,OWN(0x2517A)),
         ('053',0x25466,OWN(0x25466)),('057',0x3421A,OWN(0x3421A)),('060',0x425AE,OWN(0x425AE)),
         ('076',0x90A68,OWN(0x90A68)),('087',0xAC012,OWN(0xAC012))]}
def patch(n):
    """-> the files, in order"""
    out=[]
    for f in sorted({*AT[n],*(x[0] for x in FOE[n])}):
        s=(B.P/f'translated/{n}/68k/native_{f}.cpp').read_text('utf8')
        for g,at,call in FOE[n]:
            if g!=f:continue
            m=list(re.finditer(r'    // %06X: [^\n]*\n'%at+('' if 'own' in call else r'    \{\n'),s))
            if len(m)!=1:raise SystemExit(f'{n}, native_{f}.cpp: {at:06X} found {len(m)} times')
            s=('' if '#include "foe.h"' in s else f'#define MARGIN_GAME {n}\n#include "foe.h"\n')+s[:m[0].end()]+call+s[m[0].end():]
        if f in AT[n]:s=main_call(n,f,s)
        t=B.MADE/f'patched/{n}/native_{f}.cpp';t.parent.mkdir(parents=True,exist_ok=True);t.write_bytes(s.encode());out.append(t)
    return out
def main_call(n,f,s):
        at,call=AT[n][f];m=list(re.finditer(r'    // %06X: [^\n]*\n    \{\n'%at,s))
        if len(m)!=1:raise SystemExit(f'{n}, native_{f}.cpp: {at:06X} found {len(m)} times')
        return '#include "leavers.h"\n'+('#include "fps60.h"\n' if MADE in call else '')+('#include "margin/bridge.h"\n' if BRIDGE in call else '')+('#include "margin/lift.h"\n' if 'lift::' in call else '')+('#include "margin/ape.h"\n' if call==APE else '')+s[:m[0].end()]+call+s[m[0].end():]
if __name__=='__main__':
    for n in sys.argv[1:] or '345':print(n,*(f.name for f in patch(n)))
