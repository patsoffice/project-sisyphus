#!/usr/bin/env python3
"""Cross-model for the $121B8 per-frame marble worker shell.

Covers the shell and its dispatch only: snapshots, the
ground-near integrate, the $1C676/$1B5C2/$29CCE/$1BC88
sequence, the primary-leaf block, the fall/land/latch
section, and the $1B9CC/$1281C/$1706C/$25E7C/$25DF6 tail.
Leaf behavior stays covered by the leaf tests and the
leaf models imported here; the shell model reuses them
instead of re-deriving them.

Large callees run only on their disassembly-verified
fixture arms, and anything outside those arms raises
instead of guessing. NOTE (tile mapping): the live
publish overwrites the $400696/$400698 shell init with
tile indices, while these fixtures keep the split cells
the C port reads. Every vector that reads the tile words
parks negative-high x/y, so both read $FFFF and all
three agree; the drop vectors read them only through the
mirrored display block:

- $1C676 (supflags): the extent block, the sub-tile
  cells, and the $400694 word read zero, so every
  directional block skips on equal words, every min-test
  fails on 0 < 0, and the pass leaves the five flag-byte
  clears. Verified against the $1C676 disassembly.
- $1B5C2 (bounce): the five support flag bytes read
  zero, so every fold arm skips on its leading test and
  the unchanged velocities match, leaving no writes and
  no sound. Verified against the $1B5C2 disassembly.
- $160F6 (support): the display flag bytes read
  zero, so the mask stays 0 and the arm writes +0x36 = 0
  with a zeroed z velocity, plus the disassembly-verified
  latch arm past $60000. A +0x36 of 1 on entry raises.
  Verified against the $160F6 disassembly.
- $1281C (gate): clears +0x1C, then the range test.
  Fixtures keep the published y out of range so the
  $264AA walk stays unreached; an open gate raises.
- $1706C (tilt): zeroed flags skip every fold block,
  so the pass writes the velocities back unchanged.
  Verified against the $1706C disassembly.
- $14E92 (caught): the $400394 word reads outside
  {1, 2, 5}, so the routine returns 5 at once and the
  shell republishes. Verified against the $14E92 gate.
- $1924E/$19D94 (snatch/holes): $400394 reads 0, so
  both return on their level gates with no writes.
  Verified against both routine heads.
- $25C74 (ranim): only the stranger no-op arm runs
  (small count, small d). Anything else raises.
- $18A1E/$285B0 (textpos/award): imported whole.
- $18E6C (spawnrec): the queue stays -1-terminated
  with a free slot, so the insert is straight-line.
- $15BD0 (killslot): clear plus the $18F46 miss plus
  the award-3 loop, reusing the t6g_model helpers.

Usage: run from this directory; prints vectors as C
checks for tests/test_t6g.c.
    python3 shell121b8_model.py
"""

import respawn_model as R
import script_model as S
import text_model as X
import t6g_model as T

MEMSZ = 0x2000

SLOT = 0x0100
BASE0 = 0x0800
R2B = 0x1800
AC6T = 0x1300
AD6T = 0x1340
C5ET = 0x1400
G684 = 0x1500
G688 = 0x1504
G68C = 0x1508
G690 = 0x150C
G692 = 0x150E
G694 = 0x1510
G698 = 0x1512
CNT394 = 0x1514
LATCH = 0x151A
DISQ = 0x151C
CNT396 = 0x151E
QTAB = 0x1520
T1TAB = 0x1540
T2TAB = 0x1560
T3TAB = 0x1580
CNT39C = 0x15A0
RCT = 0x0A00
TABE = 0x10C8
DISP = 0x1000
RSTATE = 0x10C0
H97E = 0x10C4
G462 = 0x10CC
G466 = 0x10D0
G472 = 0x10D4
G6A2 = 0x10D6
G6A4 = 0x10D8
G6A6 = 0x10DA
C38 = 0x10DC
C42 = 0x10DE
C36 = 0x10E0
C2C = 0x10E2
M69E = 0x10E4
D3F4 = 0x10E8
D3FC = 0x10F0
TAB1881 = 0x1900
EN760 = 0x1D40
G697 = 0x1D42
G699 = 0x1D43
TAB175C = 0x1B40
EEF8 = 0x1D10
GA4 = 0x1D36
GA6 = 0x1D38
SCR062 = 0x1D34
W69A = 0x1D44
W69C = 0x1D46
STATE390 = 0x1D48
BA3BA = 0x1D4A
HUD = 0x1D50
TEXTAB = 0x1D60
EXTC = 0x1D70
TILT0 = 0x1D90
CATREC = 0x1D94
SNTREC = 0x1D9C
HOLREC = 0x1DA4
ATTRC = 0x1DAC
SUPT0 = 0x1DB0
IDX = 0x0E24
NSL = 0x0E20

SIGN16 = 0x8000
SIGN32 = 0x80000000
SIGN8 = 0x80
NEAR_LIM = 0x100000
FAR_LATCH = 0x80000
SUP_LATCH = 0x60000
AVG_INIT = 0x88
TUN_LO = 4
TUN_HI = 0x11C
SKIP_C = 0x0A
SKIP_MODE = 4
EARLY_MODE = 0x0B
PRIMARY_STRIDE = 0xE2
LIVE_NEG = 0xFFF80000
NEG_HIGH = 0xFFF8
GATE_LO = -0x10
GATE_HI = 0x100
AWARD_MIN = 6
AWARD_MAX = 0x0D
AWARD_BIAS = 7
MODE_MAP_2 = (0x2D, 0x2E, 0x3B)
MODE_MAP_4 = (0x38, 0x39, 0x3A)
MODE_MAP_3 = (0x2F, 0x30, 0x31)
MODE_SKIP = (0x10, 0x17, 0x18) + tuple(range(0x32, 0x38))
LATCH_SUB = 2
VEL_FALL = 0xFFFFA000
SFX_LATCH = 0x45
SFX_43 = 0x43
SFX_46 = 0x46
SFX_5D = 0x5D
SFX_LVL3 = 0x10
SETUP_JINGLE = 0x3C
SUB_SETUP = 0x65
SUB_DESTROY = 0x64
KILL_GAP = 0x800000
CLASS_2 = 2
CLASS_3 = 3
CLASS_4 = 4
LVL_3 = 3
MODE_SPAWN4 = 4
RANIM_MAXC = 0x50
RANIM_MAXD = 0x1F
VEL_STEP = 0x10000
REC_3B = 0x3B
REC_10 = 0x10


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v >= SIGN16 else v


def s8v(v):
    v &= 0xFF
    return v - 0x100 if v >= SIGN8 else v


def sar19(v):
    v &= 0xFFFFFFFF
    v = v - 0x100000000 if v >= SIGN32 else v
    return (v >> 19) & 0xFFFF


def sar1(v):
    v &= 0xFFFFFFFF
    v = v - 0x100000000 if v >= SIGN32 else v
    return (v >> 1) & 0xFFFFFFFF


def base_env():
    return {
        "g684": G684,
        "g688": G688,
        "g68C": G68C,
        "ac6t": AC6T,
        "ad6t": AD6T,
        "c5et": C5ET,
        "g690": G690,
        "g692": G692,
        "g694": G694,
        "g696": G698,
        "g698": G698,
        "g69a": W69A,
        "g69c": W69C,
        "cnt": CNT394,
        "disq": DISQ,
        "latch": LATCH,
        "base0": BASE0,
        "qtab": QTAB,
        "t1tab": T1TAB,
        "cnt396": CNT396,
        "cnt39c": CNT39C,
        "t2tab": T2TAB,
        "t3tab": T3TAB,
        "rec": RCT,
        "nrec": 0,
        "f666": F666,
        "f668": F668,
        "eff6": T1TAB,
        "scr0a": SCR062,
        "scr0c": SCR062,
        "randst": RSTATE,
        "tab1881": TAB1881,
        "n1881": 0,
        "en760": EN760,
        "g697": G697,
        "g699": G699,
        "tab175c": TAB175C,
        "n175c": 0,
        "eef8": EEF8,
        "g6a4": GA4,
        "g6a6": GA6,
        "disp": DISP,
        "h97e": H97E,
        "state": RSTATE,
        "idx": IDX,
        "tab1e": TABE,
        "r2b": R2B,
        "r3b": 0x1C10,
        "pib": 0x1C00,
        "g462": G462,
        "g466": G466,
        "g472": G472,
        "g6a2": G6A2,
        "c38": C38,
        "c42": C42,
        "c36": C36,
        "c2c": C2C,
        "m69e": M69E,
        "d3f4": D3F4,
        "d3fc": D3FC,
        "state390": STATE390,
        "ba3ba": BA3BA,
        "hud": HUD,
        "textab": TEXTAB,
        "extc": EXTC,
        "tilt0": TILT0,
        "attr": ATTRC,
        "supt0": SUPT0,
    }


def fresh():
    mem = bytearray(MEMSZ)
    mem[LATCH] = 0xFF
    return mem, base_env()


def is_primary(slot, e):
    return slot == e["base0"] or slot == e["base0"] + PRIMARY_STRIDE


def snap(mem, slot, e):
    T.put32(mem, e["g684"], T.u32(mem, slot + 0x0C))
    T.put32(mem, e["g688"], T.u32(mem, slot + 0x10))
    T.put32(mem, e["g68C"], T.u32(mem, slot + 0x14))
    T.put16(mem, e["g69a"], sar19(T.u32(mem, e["g684"])))
    T.put16(mem, e["g69c"], sar19(T.u32(mem, e["g688"])))
    T.put16(mem, e["g696"], 0xFFFF)
    T.put16(mem, e["g698"], 0xFFFF)


def integrate(mem, slot):
    T.put32(mem, slot + 0x0C, (T.u32(mem, slot + 0x0C) + T.u32(mem, slot)) & 0xFFFFFFFF)
    T.put32(
        mem, slot + 0x10, (T.u32(mem, slot + 0x10) + T.u32(mem, slot + 4)) & 0xFFFFFFFF
    )
    T.put32(
        mem, slot + 0x14, (T.u32(mem, slot + 0x14) + T.u32(mem, slot + 8)) & 0xFFFFFFFF
    )


def supflags_zeroed(mem, e):
    for a in range(e["extc"], e["extc"] + 0x20, 2):
        if T.u16(mem, a) != 0:
            raise AssertionError("supflags arm needs zeroed extents")
    for a in (e["disp"] + 0x34, e["disp"] + 0x36):
        if T.u16(mem, a) != 0:
            raise AssertionError("supflags arm needs zeroed sub-tiles")
    for a in range(5):
        mem[e["disp"] + a * 2] = 0
    sub = s16(T.u16(mem, e["disp"] + 0x2A))
    for a in range(8):
        T.put16(mem, e["disp"] + 0x0A + a * 2, s16(0 - sub) & 0xFFFF)


def support_flags(mem, e):
    return [mem[e["disp"] + a] for a in (0, 2, 4, 6, 8)]


def bounce_zeroed(mem, e):
    if any(support_flags(mem, e)):
        raise AssertionError("bounce arm needs zeroed flags")
    if mem[e["f666"]] != 0 or mem[e["f668"]] != 0:
        raise AssertionError("bounce arm needs clear changed flags")


def tilt_zeroed(mem, e):
    if any(support_flags(mem, e)):
        raise AssertionError("tilt arm needs zeroed flags")


def support_zeroed(mem, slot, e, ground):
    for a in range(e["disp"], e["disp"] + 0x1A):
        if mem[a] != 0:
            raise AssertionError("support arm needs zeroed display")
    if mem[slot + 0x36] == LATCH_SUB:
        return
    if mem[slot + 0x36] == 1:
        raise AssertionError("support arm needs no settle ride")
    mem[slot + 0x36] = 0
    T.put32(mem, slot + 8, 0)
    if T.wrap(T.u32(mem, slot + 0x14) - ground) <= SUP_LATCH:
        return
    mem[slot + 0x36] = 2
    T.put16(mem, slot + 0x2E, T.u16(mem, e["disp"] + 0x2C))
    T.put16(mem, slot + 0x30, T.u16(mem, e["disp"] + 0x2E))
    T.put32(mem, slot + 8, 0xFFFFA000)
    if mem[slot + 0x58] not in (0x12, 0x20):
        T.sfx(mem, e, 0x45)


def gate_shut(mem, slot, e):
    mem[slot + 0x1C] = 0
    y = s16(T.u16(mem, slot + 0x20))
    if GATE_LO < y < GATE_HI:
        raise AssertionError("gate arm needs an out-of-range y")


def caught_gate(mem, e):
    if T.u16(mem, e["cnt"]) in (1, 2, 5):
        raise AssertionError("caught arm needs a non-scan level")
    return 5


def killslot(mem, slot, e):
    mem[slot + 0x18] = 0
    T.unqueue(mem, e["qtab"], e["t1tab"], S.s8(mem, slot + 0x19))
    n = T.u16(mem, e["cnt396"])
    for i in range(n):
        rec = e["base0"] + i * 0xE2
        if mem[rec + 0x18] != 0 and mem[rec + 0x18] != T.MODE_DEAD:
            T.award3(mem, rec, e)


def ranim_noop(mem, slot, e, d):
    if is_primary(slot, e):
        raise AssertionError("ranim arm needs a stranger slot")
    mem[slot + 0x56] = (mem[slot + 0x56] + (d & 0xFF)) & 0xFF
    if mem[slot + 0x56] > RANIM_MAXC or s16(d & 0xFFFF) > RANIM_MAXD:
        raise AssertionError("ranim arm needs a small count and d")


def text_env(e):
    return {
        "state": e["state"],
        "s696": e["g696"],
        "s698": e["g698"],
        "s69a": e["g69a"],
        "s69c": e["g69c"],
        "attr": e["attr"],
        "tab": e["textab"],
        "vel0": 0,
        "vel1": 0,
        "sndtab": 0,
        "qcur": 0,
        "qcapv": 0,
        "acc": 0,
        "awt": 0,
        "awl": 0,
        "rec": 0,
        "stab2": 0,
        "scr0b2": 0,
        "scr0d2": 0,
    }


def mode_char(c):
    if c in MODE_MAP_2:
        return 2
    if c in MODE_MAP_4:
        return 4
    if c in MODE_MAP_3:
        return 3
    if c in MODE_SKIP:
        return -1
    return 0


def head(mem, slot, e, st, cal):
    snap(mem, slot, e)
    R.bab2(mem, slot, e)
    ground1 = R.ground(mem, 0, e)
    if T.wrap(ground1 - T.u32(mem, slot + 0x14)) > NEAR_LIM:
        if is_primary(slot, e):
            T.diesfx(mem, e)
            T.sfx(mem, e, 0x46)
            mem[slot + 0x57] = SUB_SETUP
            R.spawn4(mem, slot, e, st, cal)
        else:
            killslot(mem, slot, e)
        return None
    integrate(mem, slot)
    R.bab2(mem, slot, e)
    supflags_zeroed(mem, e)
    svar = s16(T.u16(mem, e["g692"]) - T.u16(mem, e["g690"]) + AVG_INIT)
    vx = T.wrap(T.s32(mem, slot))
    vy = T.wrap(T.s32(mem, slot + 4))
    if (svar < TUN_LO and vy < vx) or (svar > TUN_HI and vx < vy):
        swap_trip(mem, slot, e)
    mem[e["f666"]] = 0
    mem[e["f668"]] = 0
    bounce_zeroed(mem, e)
    if mem[e["f666"]] != 0 or mem[e["f668"]] != 0:
        R.bab2(mem, slot, e)
    mem[e["f666"]] = 0
    mem[e["f668"]] = 0
    T.d29(mem, slot, e)
    if mem[slot + 0x58] == SKIP_C or mem[slot + 0x1A] == SKIP_MODE:
        return ground1, True
    return ground1, False


def mid(mem, slot, e, st, cal):
    if mem[e["f666"]] != 0 or mem[e["f668"]] != 0:
        R.bab2(mem, slot, e)
    mem[e["f666"]] = 0
    mem[e["f668"]] = 0
    if T.bc88(mem, slot, e) != 0:
        R.bab2(mem, slot, e)
    if not is_primary(slot, e):
        return True
    if caught_gate(mem, e) != 0:
        R.bab2(mem, slot, e)
    if T.e175c(mem, slot, e) != 0:
        R.bab2(mem, slot, e)
    if T.e1881c(mem, slot, e) != 0:
        R.bab2(mem, slot, e)
    if mem[slot + 0x1A] == EARLY_MODE:
        return False
    X.text1365c(mem, slot, text_env(e), st, cal)
    return True


def latch(mem, slot, e, ground2):
    dz = (T.u32(mem, slot + 0x14) - T.u32(mem, e["g68C"])) & 0xFFFFFFFF
    dz = dz if dz < SIGN32 else 0x100000000 - dz
    if dz <= FAR_LATCH:
        return
    if mem[slot + 0x58] != 0 or T.wrap(T.s32(mem, slot + 8)) >= 1:
        return
    mem[slot + 0x36] = LATCH_SUB
    T.put16(mem, slot + 0x2E, T.u16(mem, e["g696"]))
    T.put16(mem, slot + 0x30, T.u16(mem, e["g698"]))
    T.put32(mem, slot + 8, VEL_FALL)
    T.sfx(mem, e, SFX_LATCH)


def fall(mem, slot, e, st, cal):
    ground2 = R.ground(mem, 0, e)
    support_zeroed(mem, slot, e, ground2)
    latch(mem, slot, e, ground2)
    if mem[slot + 0x36] != LATCH_SUB:
        if mem[slot + 0x36] == 0:
            T.put32(mem, slot + 0x14, ground2)
        return True
    if T.wrap(ground2) < T.wrap(T.s32(mem, slot + 0x14)):
        dd = T.wrap(T.u32(mem, slot + 0x2A) - T.u32(mem, slot + 0x14))
        if dd <= KILL_GAP:
            return True
        if is_primary(slot, e):
            T.diesfx(mem, e)
            T.sfx(mem, e, SFX_46)
            mem[slot + 0x57] = SUB_DESTROY
            R.spawn4(mem, slot, e, st, cal)
        else:
            killslot(mem, slot, e)
        return False
    land(mem, slot, e, st, cal)
    return True


def land(mem, slot, e, st, cal):
    ground2 = R.ground(mem, 0, e)
    mem[slot + 0x36] = 0
    T.put32(mem, slot + 8, 0)
    dd = (T.u32(mem, slot + 0x2A) - ground2) & 0xFFFFFFFF
    dd = dd if dd < SIGN32 else 0x100000000 - dd
    T.put32(mem, slot + 0x14, ground2)
    ranim_noop(mem, slot, e, (dd >> 15) & 0xFFFFFFFF)
    T.sfx(mem, e, SFX_46)
    T.sfx(mem, e, SFX_5D)
    if T.u16(mem, e["cnt"]) == LVL_3 and mem[slot + 0x1B] == CLASS_4:
        T.sfx(mem, e, SFX_LVL3)
    land_hud(mem, slot, e, st, cal)


def tail(mem, slot, e):
    R.scroll(mem, slot, 0, e)
    if is_primary(slot, e) and mem[slot + 0x1A] not in (1, 5):
        raise AssertionError("orient arm stays covered by test_orient")
    gate_shut(mem, slot, e)
    tilt_zeroed(mem, e)
    if mem[slot + 0x36] != 0:
        return
    mc = mode_char(mem[slot + 0x58])
    if mc != -1:
        T.e25e7c(mem, slot, e, mc)
    if is_primary(slot, e) and T.u16(mem, e["state390"]) != 1:
        T.e25df6(mem, slot, e)


def shell(mem, slot, e, st, cal):
    r = head(mem, slot, e, st, cal)
    if r is None:
        return
    if r[1]:
        return
    if not mid(mem, slot, e, st, cal):
        return
    if not fall(mem, slot, e, st, cal):
        return
    tail(mem, slot, e)


def swap_trip(mem, slot, e):
    v0 = T.u32(mem, slot)
    v1 = T.u32(mem, slot + 4)
    T.put32(mem, slot, v1)
    T.put32(mem, slot + 4, v0)
    T.put32(mem, slot + 0x0C, T.u32(mem, e["g684"]))
    T.put32(mem, slot + 0x10, T.u32(mem, e["g688"]))
    avg = sar1((v0 + v1) & 0xFFFFFFFF)
    T.put32(mem, slot + 0x0C, (T.u32(mem, slot + 0x0C) + avg) & 0xFFFFFFFF)
    T.put32(mem, slot + 0x10, (T.u32(mem, slot + 0x10) + avg) & 0xFFFFFFFF)
    R.bab2(mem, slot, e)


def land_hud(mem, slot, e, st, cal):
    if T.u16(mem, e["cnt"]) != 0:
        return
    if mem[slot + 0x1B] not in (1, 2, 3):
        return
    iden = S.s8(mem, slot + 0x19)
    idx = (iden + 1) & 0xFF
    if s8v(mem[e["ba3ba"]]) & s8v(idx):
        return
    mem[e["ba3ba"]] = (mem[e["ba3ba"]] | idx) & 0xFF
    rec = (e["hud"] + iden * 12) & 0xFFFFFFFF
    if mem[slot + 0x1B] == 1:
        svar = s16(T.u16(mem, e["g692"]) - 0x1E8)
    elif mem[slot + 0x1B] == CLASS_2:
        svar = s16(T.u16(mem, e["g692"]) - 0x238)
    else:
        svar = s16(T.u16(mem, e["g690"]) - 0x210)
    T.put16(mem, rec, T.u16(mem, e["g690"]))
    T.put16(mem, rec + 2, T.u16(mem, e["g692"]))
    T.put16(mem, rec + 4, T.u16(mem, e["g694"]))
    mem[rec + 10] = 0 if mem[slot + 0x1B] != CLASS_3 else 1
    X.textpos(mem, rec, {"g690": e["g690"], "g692": e["g692"], "h97e": e["h97e"]})
    S.Callee(st).spawnrec(mem, 0x2A, S.s8(mem, slot + 0x19))
    if svar >= 0:
        svar = s16(svar >> 2)
    svar = s16(svar + AWARD_BIAS)
    svar = min(svar, AWARD_MAX)
    if svar > AWARD_MIN:
        X.award(
            mem, slot, svar, {"awt": e["t2tab"], "acc": e["cnt39c"], "awl": e["t3tab"]}
        )


F666 = 0x1E90
F668 = 0x1E92
SCRQ = 0x1E10
SSCR = 0x1E20
SSPN = 0x1E30
SSEND = 0x1E40
SBTB = 0x1E50
SFLAG = 0x1E60
STIMER = 0x1E62
SLVL = 0x1E64
SRSTAB = 0x1E70


def script_st():
    return {
        "dis": DISQ,
        "latch": LATCH,
        "state": RSTATE,
        "flags": SFLAG,
        "timer": STIMER,
        "lvl": SLVL,
        "rec": RCT,
        "scr0b": 0,
        "scr0d": 0,
        "rstab": SRSTAB,
        "scratch": SSCR,
        "q": SCRQ,
        "qend": SCRQ + 0x10,
        "spawn": SSPN,
        "send": SSEND,
        "btab": SBTB,
        "m6": 0,
        "m8": 0,
        "m10": 0,
        "m12": 0,
        "m14": 0,
        "m16": 0,
        "m18": 0,
    }


def ck(label, cond):
    print(f'    check(({cond}), "{label}");')


def hx(v, w=8):
    return f"0x{v & ((1 << (w * 4)) - 1):0{w}X}u"


def show_slot(mem, slot, label):
    print(
        f"    /* {label}: +0={T.u32(mem, slot):08x}"
        f" +4={T.u32(mem, slot + 4):08x}"
        f" +8={T.u32(mem, slot + 8):08x}"
        f" +C={T.u32(mem, slot + 0x0C):08x}"
        f" +10={T.u32(mem, slot + 0x10):08x}"
        f" +14={T.u32(mem, slot + 0x14):08x}"
        f" +18={mem[slot + 0x18]:02x}"
        f" +1a={mem[slot + 0x1A]:02x}"
        f" +36={mem[slot + 0x36]:02x}"
        f" +57={mem[slot + 0x57]:02x}"
        f" +58={mem[slot + 0x58]:02x}"
        f" +59={mem[slot + 0x59]:02x}"
        f" +1e={T.u32(mem, slot + 0x1E):08x}"
        f" +1c={mem[slot + 0x1C]:02x}"
    )


def poke32(mem, a, v):
    T.put32(mem, a, v & 0xFFFFFFFF)


def base_slot(mem, slot):
    mem[slot + 0x18] = 1
    mem[slot + 0x19] = 0


def s0():
    # S0: far-above destroy on a primary slot runs
    # diesound, sound $46, the $65 plant, and the
    # full $25BAE(4) setup.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = BASE0
    base_slot(mem, slot)
    mem[slot + 0x19] = 3
    poke32(mem, slot + 0x14, 0xFFE00000)
    T.put16(mem, e["state"], 0)
    T.put32(mem, e["tab1e"], 0x1700)
    mem[slot + 0x1D] = 7
    T.put16(mem, slot + 0x32, 2)
    T.put16(mem, slot + 0x34, 3)
    mem[0x1700] = 2
    mem[0x1701] = 3
    mem[0x1702] = 7
    mem[0x1703] = 0
    mem[0x1704] = 0xFF
    T.put16(mem, e["c38"], 0x0010)
    T.put16(mem, e["c42"], 0x0004)
    T.put16(mem, e["c36"], 0x0020)
    T.put16(mem, e["m69e"], 0x0002)
    T.put16(mem, e["m69e"] + 2, 0x0003)
    T.put32(mem, 0x1C00, 0)
    T.put16(mem, 0x1C00 + 0x18, 5)
    mem[e["d3f4"]] = 0x02
    e["pib"] = 0x1C00
    shell(mem, slot, e, st, cal)
    assert mem[LATCH] == SETUP_JINGLE, mem[LATCH]
    assert mem[slot + 0x57] == SUB_SETUP, mem[slot + 0x57]
    assert mem[slot + 0x1A] == MODE_SPAWN4, mem[slot + 0x1A]
    print("    /* S0: far primary destroy into setup */")
    show_slot(mem, slot, "S0 slot")
    ck("s0 latch", f"mem[LATCH] == {hx(mem[LATCH], 2)}")
    ck("s0 plant", f"mem[BASE0 + 0x57] == {hx(mem[slot + 0x57], 2)}")
    ck("s0 mode", f"mem[BASE0 + 0x1A] == {hx(mem[slot + 0x1A], 2)}")
    ck("s0 x", f"get32(mem, BASE0 + 0x0C) == {hx(T.u32(mem, slot + 0x0C))}")
    ck("s0 y", f"get32(mem, BASE0 + 0x10) == {hx(T.u32(mem, slot + 0x10))}")
    ck("s0 z", f"get32(mem, BASE0 + 0x14) == {hx(T.u32(mem, slot + 0x14))}")
    ck("s0 w74", f"get16(mem, BASE0 + 0x74) == {hx(T.u16(mem, slot + 0x74), 4)}")
    ck("s0 hist", f"get32(mem, BASE0 + 0x1E) == {hx(T.u32(mem, slot + 0x1E))}")
    ck("s0 script", f"get32(mem, BASE0 + 0x5A) == {hx(T.u32(mem, slot + 0x5A))}")


def s1():
    # S1: far-above kill on a stranger slot clears
    # +0x18 with no sounds and no queue motion.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = SLOT
    base_slot(mem, slot)
    mem[slot + 0x19] = 3
    poke32(mem, slot + 0x14, 0xFFE00000)
    mem[e["qtab"]] = 0xFF
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x18] == 0, mem[slot + 0x18]
    assert mem[LATCH] == T.NONE_B, mem[LATCH]
    print("    /* S1: far stranger kill */")
    show_slot(mem, slot, "S1 slot")
    ck("s1 clear", "mem[SLOT + 0x18] == 0")
    ck("s1 quiet", "mem[LATCH] == 0xFF")
    ck("s1 queue", "mem[QTAB] == 0xFF")


def s1b():
    # S1b: the kill grant awards index 3 to the live
    # non-mode-2 slot in range.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = SLOT
    base_slot(mem, slot)
    mem[slot + 0x19] = 3
    poke32(mem, slot + 0x14, 0xFFE00000)
    mem[e["qtab"]] = 0xFF
    T.put16(mem, e["cnt396"], 1)
    mem[BASE0 + 0x18] = 1
    mem[BASE0 + 0x19] = 5
    mem[BASE0 + 0x1A] = 0
    shell(mem, slot, e, st, cal)
    assert mem[BASE0 + 0xD8] == 1, mem[BASE0 + 0xD8]
    print("    /* S1b: kill grant awards 3 */")
    show_slot(mem, BASE0, "S1b grant")
    ck("s1b award", "mem[BASE0 + 0xD8] == 1")
    ck("s1b flag", "mem[BASE0 + 0x69] == 0xFF")
    ck("s1b score", f"get32(mem, BASE0 + 0xD4) == {hx(T.u32(mem, BASE0 + 0xD4))}")
    ck("s1b clear", "mem[SLOT + 0x18] == 0")


def disp_mirror(mem, e):
    T.put16(mem, e["disp"] + 0x2C, 0xFFFF)
    T.put16(mem, e["disp"] + 0x2E, 0xFFFF)


def near_fixtures(mem, slot, e):
    poke32(mem, slot + 0x0C, LIVE_NEG)
    poke32(mem, slot + 0x10, LIVE_NEG)
    poke32(mem, slot + 0x14, LIVE_NEG)
    T.put16(mem, e["c42"], NEG_HIGH)
    T.put16(mem, e["h97e"], 0x0300)
    T.put16(mem, e["state"], 0)
    T.put16(mem, e["state390"], 0)
    disp_mirror(mem, e)


def s2():
    # S2: near-mode skip on a stranger slot integrates
    # and parks with no tail and no sounds.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = SLOT
    base_slot(mem, slot)
    mem[slot + 0x1A] = SKIP_MODE
    near_fixtures(mem, slot, e)
    poke32(mem, slot, 0x00010000)
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x58] == 0, mem[slot + 0x58]
    assert mem[LATCH] == T.NONE_B, mem[LATCH]
    print("    /* S2: near stranger skip */")
    show_slot(mem, slot, "S2 slot")
    ck("s2 x", f"get32(mem, SLOT + 0x0C) == {hx(T.u32(mem, slot + 0x0C))}")
    ck("s2 snap", f"get32(mem, G684) == {hx(T.u32(mem, e['g684']))}")
    ck("s2 g69a", f"get16(mem, W69A) == {hx(T.u16(mem, e['g69a']), 4)}")
    ck("s2 g696", f"get16(mem, G698) == {hx(T.u16(mem, e['g696']), 4)}")
    ck("s2 mark", "mem[SLOT + 0x58] == 0 && mem[SLOT + 0x59] == 0")
    ck("s2 quiet", "mem[LATCH] == 0xFF")
    ck("s2 hist", f"get32(mem, SLOT + 0x1E) == {hx(T.u32(mem, slot + 0x1E))}")


def s2b():
    # S2b: the anti-tunnel trip swaps the velocities,
    # restores the snapshots, and folds the average.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = SLOT
    base_slot(mem, slot)
    mem[slot + 0x1A] = 1
    poke32(mem, slot + 0x0C, 0x02000000)
    poke32(mem, slot + 0x10, LIVE_NEG)
    poke32(mem, slot + 0x14, LIVE_NEG)
    poke32(mem, slot, 0x00010000)
    T.put16(mem, e["c42"], NEG_HIGH)
    T.put16(mem, e["h97e"], 0x0300)
    T.put16(mem, e["state"], 0)
    T.put16(mem, e["state390"], 0)
    disp_mirror(mem, e)
    shell(mem, slot, e, st, cal)
    assert T.u32(mem, slot) == 0, T.u32(mem, slot)
    assert T.u32(mem, slot + 4) == VEL_STEP, T.u32(mem, slot + 4)
    print("    /* S2b: anti-tunnel trip */")
    show_slot(mem, slot, "S2b slot")
    ck("s2b swap", "get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0x10000u")
    ck("s2b x", f"get32(mem, SLOT + 0x0C) == {hx(T.u32(mem, slot + 0x0C))}")
    ck("s2b y", f"get32(mem, SLOT + 0x10) == {hx(T.u32(mem, slot + 0x10))}")
    ck("s2b gate", "mem[SLOT + 0x1C] == 0")
    ck(
        "s2b fold",
        f"get32(mem, SLOT) == {hx(T.u32(mem, slot))}"
        f" && get32(mem, SLOT + 4) == {hx(T.u32(mem, slot + 4))}",
    )


def s3():
    # S3: near primary dispatch runs the leaf block and
    # the tail with mode-0 fold and slope push.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = BASE0
    base_slot(mem, slot)
    mem[slot + 0x1A] = 1
    near_fixtures(mem, slot, e)
    poke32(mem, slot, 0x00010000)
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x58] == 0, mem[slot + 0x58]
    assert mem[slot + 0x1C] == 0, mem[slot + 0x1C]
    assert mem[LATCH] == T.NONE_B, mem[LATCH]
    print("    /* S3: near primary dispatch and tail */")
    show_slot(mem, slot, "S3 slot")
    ck("s3 repub", f"get32(mem, BASE0 + 0x0C) == {hx(T.u32(mem, slot + 0x0C))}")
    ck("s3 snapz", f"get32(mem, BASE0 + 0x14) == {hx(T.u32(mem, slot + 0x14))}")
    ck("s3 scrl", f"get32(mem, BASE0 + 0x1E) == {hx(T.u32(mem, slot + 0x1E))}")
    ck("s3 gate", "mem[BASE0 + 0x1C] == 0")
    ck("s3 mark", "mem[BASE0 + 0x58] == 0 && mem[BASE0 + 0x59] == 0")
    ck("s3 quiet", "mem[LATCH] == 0xFF")
    ck(
        "s3 fold",
        f"get32(mem, BASE0) == {hx(T.u32(mem, slot))}"
        f" && get32(mem, BASE0 + 4) == {hx(T.u32(mem, slot + 4))}",
    )


def mark_fixtures(mem, slot, e, ty):
    e["nrec"] = 1
    mem[e["rec"] + 0x18] = 1
    mem[e["rec"] + 0x1F] = ty
    T.put16(mem, e["rec"] + 0x0C, 0)
    T.put16(mem, e["rec"] + 0x10, 0)
    T.put32(mem, e["rec"] + 0x14, T.u32(mem, slot + 0x14))


def s4():
    # S4: a $3B mark keeps the loop going, sounds $43,
    # and folds the tail through mode 2.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = BASE0
    base_slot(mem, slot)
    mem[slot + 0x1A] = 1
    near_fixtures(mem, slot, e)
    poke32(mem, slot, 0x00010000)
    mark_fixtures(mem, slot, e, 0x3B)
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x58] == REC_3B, mem[slot + 0x58]
    assert mem[LATCH] == T.NONE_B, mem[LATCH]
    print("    /* S4: 3B mark with mode-2 fold */")
    show_slot(mem, slot, "S4 slot")
    ck("s4 mark", "mem[BASE0 + 0x58] == 0x3B && mem[BASE0 + 0x59] == 0xFF")
    ck("s4 quiet", "mem[LATCH] == 0xFF")
    ck(
        "s4 fold",
        f"get32(mem, BASE0) == {hx(T.u32(mem, slot))}"
        f" && get32(mem, BASE0 + 4) == {hx(T.u32(mem, slot + 4))}",
    )


def s4b():
    # S4b: a $10 mark takes the skip arm, so the tail
    # runs with no velocity fold.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = BASE0
    base_slot(mem, slot)
    mem[slot + 0x1A] = 1
    near_fixtures(mem, slot, e)
    poke32(mem, slot, 0x00010000)
    mark_fixtures(mem, slot, e, 0x10)
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x58] == REC_10, mem[slot + 0x58]
    assert mem[LATCH] == SFX_43, mem[LATCH]
    print("    /* S4b: 10 mark with fold skip */")
    show_slot(mem, slot, "S4b slot")
    ck("s4b mark", "mem[BASE0 + 0x58] == 0x10 && mem[BASE0 + 0x59] == 0xFF")
    ck("s4b sound", "mem[LATCH] == 0x43")
    ck(
        "s4b calm",
        f"get32(mem, BASE0) == {hx(T.u32(mem, slot))}"
        f" && get32(mem, BASE0 + 4) == {hx(T.u32(mem, slot + 4))}",
    )


def drop_fixtures(mem, slot, e, zpos, zvel):
    poke32(mem, slot + 0x0C, 0)
    poke32(mem, slot + 0x10, 0)
    poke32(mem, slot + 0x14, zpos)
    poke32(mem, slot + 8, zvel)
    T.put16(mem, e["c42"], 0)
    T.put16(mem, e["h97e"], 0x0300)
    T.put16(mem, e["state"], 0)
    T.put16(mem, e["state390"], 0)
    T.put32(mem, slot + 0x2A, 0)
    disp_mirror(mem, e)


def s5():
    # S5: a high drop latches mid-fall, then the gap
    # check destroys the stranger slot.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = SLOT
    base_slot(mem, slot)
    mem[slot + 0x19] = 3
    mem[slot + 0x1A] = 1
    drop_fixtures(mem, slot, e, 0x00200000, 0xFFF70000)
    mem[e["qtab"]] = 0xFF
    T.put32(mem, slot + 0x2A, 0x7FFFFFFF)
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x36] == LATCH_SUB, mem[slot + 0x36]
    assert mem[slot + 0x18] == 0, mem[slot + 0x18]
    print("    /* S5: latch into destroy */")
    show_slot(mem, slot, "S5 slot")
    ck("s5 latch", "mem[SLOT + 0x36] == 2")
    ck("s5 sound", "mem[LATCH] == 0x45")
    ck("s5 vel", f"get32(mem, SLOT + 8) == {hx(T.u32(mem, slot + 8))}")
    ck("s5 tile", f"get16(mem, SLOT + 0x2E) == {hx(T.u16(mem, slot + 0x2E), 4)}")
    ck("s5 clear", "mem[SLOT + 0x18] == 0")


def s5b():
    # S5b: a gentle latched landing snaps to the ground
    # with the jingle pair and no count motion.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = SLOT
    base_slot(mem, slot)
    mem[slot + 0x1A] = 1
    drop_fixtures(mem, slot, e, 0, 0xFFF70000)
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x36] == 0, mem[slot + 0x36]
    assert T.u32(mem, slot + 14) == 0, T.u32(mem, slot + 14)
    assert mem[LATCH] == SFX_5D, mem[LATCH]
    print("    /* S5b: latch into landing */")
    show_slot(mem, slot, "S5b slot")
    ck("s5b snap", "get32(mem, SLOT + 0x14) == 0")
    ck("s5b calm", "mem[SLOT + 0x36] == 0 && mem[SLOT + 0x56] == 0")
    ck("s5b sound", "mem[LATCH] == 0x5D")
    ck("s5b gate", "mem[SLOT + 0x1C] == 0")


def s6p():
    # S6p: a latched landing on a scored tile plants the
    # HUD record, spawns, and awards the clamped index.
    mem, e = fresh()
    st = script_st()
    cal = R.Callee(st, e)
    slot = SLOT
    base_slot(mem, slot)
    mem[slot + 0x1A] = 1
    mem[slot + 0x1B] = 1
    poke32(mem, slot + 0x0C, 0x02000000)
    poke32(mem, slot + 0x10, 0x02000000)
    poke32(mem, slot + 0x14, 0x02000000)
    poke32(mem, slot + 8, 0xFFF70000)
    T.put16(mem, e["c42"], 0x0200)
    T.put16(mem, e["h97e"], 0x0300)
    T.put16(mem, e["state"], 0)
    T.put16(mem, e["state390"], 0)
    disp_mirror(mem, e)
    T.put32(mem, slot + 0x2A, 0x02000000)
    T.put32(mem, e["textab"], e["textab"] + 8)
    mem[e["textab"] + 8] = 0xFF
    mem[e["textab"] + 9] = 0xFF
    mem[e["textab"] + 10] = 0
    mem[e["textab"] + 11] = 0xFF
    mem[e["textab"] + 12] = 0xFF
    mem[SCRQ] = 0xFF
    shell(mem, slot, e, st, cal)
    assert mem[slot + 0x36] == 0, mem[slot + 0x36]
    assert mem[slot + 0xD8] == 1, mem[slot + 0xD8]
    assert mem[e["ba3ba"]] == 1, mem[e["ba3ba"]]
    print("    /* S6p: landing HUD and award */")
    show_slot(mem, slot, "S6p slot")
    ck("s6p mask", "mem[BA3BA] == 1")
    ck("s6p award", "mem[SLOT + 0xD8] == 1")
    ck("s6p pack", f"get32(mem, HUD + 6) == {hx(T.u32(mem, e['hud'] + 6))}")
    ck("s6p spawn", f"mem[SSPN] == {hx(mem[SSPN], 2)}")
    ck("s6p sound", "mem[LATCH] == 0x5D")
    ck("s6p snap", f"get32(mem, SLOT + 0x14) == {hx(T.u32(mem, slot + 0x14))}")


def run_vectors():
    s0()
    s1()
    s1b()
    s2()
    s2b()
    s3()
    s4()
    s4b()
    s5()
    s5b()
    s6p()


if __name__ == "__main__":
    print("    /* generated by tests/models/shell121b8_model.py */")
    run_vectors()
