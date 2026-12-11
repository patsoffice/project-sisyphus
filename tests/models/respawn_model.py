#!/usr/bin/env python3
"""Cross-model for ghw: the $25FC2 respawn chain.

Covers $25FC2, $25BAE, $25C74, $2591A, $262B2, $2637A,
$25B40 (via the windrose shape), $1B9CC, $1CC62, $1CABA,
$17CB8, and the $1BAB2 entry. Written from the Ghidra
disassembly (which corrected the decompiler twice: the
proximity metric is max + 3*(min>>3), and $1B9CC reads
bytes $14/$58) plus live Phosphor table reads. A second
transcription by the same author: it catches slips, not shared
misreadings.

Usage: python3 respawn_model.py  (prints vectors as C checks)
"""

import script_model as S

ANIM0 = 0x1100
BASE0 = 0x0800
Q3BC = 0x1300
T1E2 = 0x1320
G462 = 0x1340
G466 = 0x1344
G472 = 0x1348
G690 = 0x1350
G692 = 0x1352
G694 = 0x1354
G696 = 0x1356
G698 = 0x1358
H97E = 0x135A
S394 = 0x135C
IDX = 0x135E
TABE = 0x1360
WIN = 0x1700
D3F4 = 0x1380
D3FC = 0x1390
DISP = 0x13A0
EXTB = 0x1400
E1C28 = 0x1500
T65A = 0x1560
ED0A = 0x1600
EB3A = 0x1620
ED36 = 0x1640
ED62 = 0x1660
T76E = 0x1680
STP0 = 0x16A0
STP1 = 0x16AC
PIB = 0x16C0
R2B = 0x1800
R3B = 0x1900
KQ = 0x1A00
KT1 = 0x1A20
KCNT = 0x1A40
KACC = 0x1A42
KT2 = 0x1A44
KT3 = 0x1A60
KBASE = 0x1A80
LVL = 0x1AA0
NSL = 0x1AA2
G6A2 = 0x1AB0
C38 = E1C28 + 0x10
C42 = E1C28 + 0x1A
C36 = E1C28 + 0x0E
C2C = E1C28 + 0x04
G6A4 = 0x1AC2
G6A6 = 0x1AC4
M69E = 0x1AC6

SIGN16 = 0x8000  # word reads at/above this are negative
NONE_B = 0xFF  # ROM -1 marker for table/record bytes
SKIP_SECOND = 2  # $15884 count that skips the $3B jingle
UNQUEUE_BANK = 2  # queue bank the $18F46 splice matches
PRESET_SUB = 6  # slot +0x1A value making $25BAE/$25C74 preset +0x18
ABS_HIT = 32  # $17CB8 per-axis window: |d| at/above this misses
MODE_DEAD = 2  # cleared slot mode skipped by the grant loop
W_LO = -0x10  # respawn window low bound on the +0x20 word
W_HI = 0xF0  # respawn window high bound on the +0x20 word
T2_HIT = 2  # expected prox return for a table-2 hit
T3_HIT = 4  # expected prox return for a table-3 hit
ANIM_MODE = 2  # slot +0x1A value taking the anim-frame path
ANIM_LAST = 9  # last $25FC2 anim-frame index before wraparound
# $26094's ble goes to the $20FD2 arm, so a slot +0x56 at or
# below this takes the FD2 setup and only one above it takes FB6.
FD2_MAX = 6
ANIM_KILL56 = 0x50  # slot +0x56 above this kills in anim
ANIM_KILLD = 0x1F  # anim delta above this kills in anim
MID_KILL = 0x1F  # averaged mid above this kills in anim
E_CHAR = 0x65  # slot +0x57 'e' marker selecting the $3C jingle
CABA_PASSES = 4  # $1CABA extent passes before returning
W_PASS = 0x1000  # record word at/above this skips the $1CABA fold
W_STEP = 0x800  # record word at/above this steps through T76E
W_CONST = 0xF000  # record word at/above this takes the const fill
VEL_BUMP = 0x4000  # |slot vel| above this earns the scroll +2
ED62_EMPTY = 0x1000  # ed62 entry meaning no delta to apply
REC_MASK = 0x7F  # record byte low-7-bit mask
REC_BIAS = 0x40  # record byte bias folded into the delta
IDX_EVEN = 0x3E  # mask keeping the ed62 index even


def s16v(v):
    v &= 0xFFFF
    return v - 65536 if v >= SIGN16 else v


def engine_tables():
    st = S.base_tables()
    st["stab"] = 0x1550
    st["qcur"] = 0x1558
    st["qcap"] = 0x157F
    st["acc"] = 0x1568
    st["awt"] = 0x1570
    st["awl"] = 0x1590
    e = {
        "anim0": ANIM0,
        "base0": BASE0,
        "q3bc": Q3BC,
        "t1e2": T1E2,
        "dis": S.DIS,
        "latch": S.LATCH,
        "g462": G462,
        "g466": G466,
        "g472": G472,
        "g690": G690,
        "g692": G692,
        "g694": G694,
        "g696": G696,
        "g698": G698,
        "h97e": H97E,
        "state": S.RSTATE,
        "idx": IDX,
        "tab1e": TABE,
        "d3f4": D3F4,
        "d3fc": D3FC,
        "disp": DISP,
        "extb": EXTB,
        "e1c28": E1C28,
        "t65a": T65A,
        "ed0a": ED0A,
        "eb3a": EB3A,
        "ed36": ED36,
        "ed62": ED62,
        "t76e": T76E,
        "stp0": STP0,
        "stp1": STP1,
        "pib": PIB,
        "r2b": R2B,
        "r3b": R3B,
        "kq": KQ,
        "kt1": KT1,
        "kcnt": KCNT,
        "kacc": KACC,
        "kt2": KT2,
        "kt3": KT3,
        "kbase": KBASE,
        "lvl": LVL,
        "nsl": NSL,
        "g6a2": G6A2,
        "c38": C38,
        "c42": C42,
        "c36": C36,
        "c2c": C2C,
        "g6a4": G6A4,
        "g6a6": G6A6,
        "m69e": M69E,
        "scr062": 0x1B00,
        "scr_fd2": 0x1B10,
        "scr_faa": 0x1B20,
        "scr_fb6": 0x1B30,
        "scr_15f": 0x1B40,
        "win": 0x1700,
    }
    return st, e


def fresh():
    mem = bytearray(0x2000)
    st, e = engine_tables()
    cal = Callee(st, e)
    mem[S.LATCH] = 0xFF
    mem[S.DIS] = 0
    return mem, st, e, cal


class Callee(S.Callee):
    def __init__(self, st, e):
        super().__init__(st)
        self.e = e

    def diesound(self, mem):
        self.sound(mem, 0x3A)
        if S.u16(mem, self.e["state"]) != SKIP_SECOND:
            self.sound(mem, 0x3B)

    def killslot(self, mem, slot):
        mem[slot + 0x18] = 0
        self.unqueue(mem, self.e["kq"], self.e["kt1"], 2, S.s8(mem, slot + 0x19))

    def award9(self, mem, slot, idx):
        t = self.t
        delta = s16v(S.u16(mem, t["awt"] + (idx & 0xFF) * 2))
        S.put32(mem, slot + 0xBC, (S.s32(mem, slot + 0xBC) + delta) & 0xFFFFFFFF)
        mem[t["acc"]] = mem[t["acc"]] | ((1 << (mem[slot + 0x19] & 0x3F)) & 0xFF)
        S.put32(mem, slot + 0xD4, S.u32(mem, t["awl"] + (idx & 0xFF) * 4))
        mem[slot + 0x70] = 0
        mem[slot + 0x68] = 0
        mem[slot + 0x69] = 0xFF
        mem[slot + 0xD8] = 1


def metric(ax, ay):
    """max + 3*(min>>3) on word-wrapped |d|*16 values."""
    dx = (ax * 16) & 0xFFFF
    dy = (ay * 16) & 0xFFFF
    if dx <= dy:
        return dy + 3 * (dx >> 3)
    return dx + 3 * (dy >> 3)


def prox(mem, slot, pt, r, e):
    """Run $17CB8. pt is the (x, y) probe point. Returns 0/1/2/4."""
    x, y = pt
    n = S.u16(mem, S.NSLOTS)
    for i in range(n):
        q = e["base0"] + i * 0xE2
        if q == slot or mem[q + 0x18] == 0:
            continue
        if absdiff(mem, q, x, y, r):
            S.put32(mem, e["idx"], i)
            return 1
    for i in range(2):
        q = e["r2b"] + i * 0x7C
        if mem[q + 0x18] == 0:
            continue
        if absdiff(mem, q, x, y, r):
            S.put32(mem, e["idx"], i)
            return 2
    for i in range(4):
        q = e["r3b"] + i * 0x60
        if mem[q + 0x18] == 0:
            continue
        if absdiff(mem, q, x, y, r):
            S.put32(mem, e["idx"], i)
            return 4
    return 0


def absdiff(mem, q, x, y, r):
    dx = s16v(S.u16(mem, q + 0x0C) - x)
    if abs(dx) >= ABS_HIT:
        return False
    dy = s16v(S.u16(mem, q + 0x10) - y)
    if abs(dy) >= ABS_HIT:
        return False
    return metric(abs(dx) & 0xFFFF, abs(dy) & 0xFFFF) < r


def pubsplit(mem, disp):
    x = s16v(S.u16(mem, disp + 0x10))
    y = s16v(S.u16(mem, disp + 0x12))
    S.put16(mem, disp + 0x1E, x & 7)
    S.put16(mem, disp + 0x20, y & 7)
    S.put16(mem, disp + 0x16, (x >> 3) & 0xFFFF)
    S.put16(mem, disp + 0x18, (y >> 3) & 0xFFFF)
    S.put16(mem, disp + 0x22, 1 if (x & 7) <= (y & 7) else 0)


def bab2(mem, slot, e):
    """Run $1BAB2."""
    a1 = s16v(S.u16(mem, e["g696"]))
    a4 = s16v(S.u16(mem, e["g698"]))
    S.put16(mem, e["g690"], S.u16(mem, slot + 0x0C))
    S.put16(mem, e["g692"], S.u16(mem, slot + 0x10))
    S.put16(mem, e["g694"], S.u16(mem, slot + 0x14))
    pubsplit(mem, e["disp"])
    if a1 != s16v(S.u16(mem, e["g696"])) or a4 != s16v(S.u16(mem, e["g698"])):
        caba(mem, e)


def caba_recode(mem, e, w):
    """Resolve one $1CABA extent word through the T76E chain."""
    while True:
        if w >= W_PASS:
            break
        if w >= W_STEP:
            w = S.u16(mem, e["t76e"] + (w & 0x7FE))
            continue
        break
    return w


def caba_mid(mem, e, a4, w, out):
    """Run the $1CABA mid fill for one extent word."""
    d5 = w
    d1 = w
    d0 = (w & REC_MASK) - REC_BIAS
    d0 = s16v(d0 + s16v(S.u16(mem, a4)))
    d1 = s16v(d1 >> 6) & IDX_EVEN
    d1 = S.u16(mem, e["ed62"] + d1)
    d1 = 0 if d1 == ED62_EMPTY else s16v(d0 - d1)
    for k in range(4):
        S.put16(mem, out + k * 2, d0 if d5 & (0x1000 << k) else d1)


def caba_const(mem, e, a4, w, out):
    """Run the $1CABA constant fill for one extent word."""
    d0 = s16v((w & REC_MASK) - REC_BIAS + s16v(S.u16(mem, a4)))
    for k in range(4):
        S.put16(mem, out + k * 2, d0 & 0xFFFF)


def caba_zero(mem, out):
    """Run the $1CABA zero fill for one extent word."""
    for k in range(4):
        S.put16(mem, out + k * 2, 0)


def caba_struct(mem, pi, a4, w, out):
    """Run the $1CABA struct fill for one extent word."""
    a0 = (S.u32(mem, pi) + w) & 0xFFFFFFFF
    sv = s16v(S.u16(mem, a4) - 0x80)
    for k in range(4):
        b = S.u8(mem, a0 + k)
        S.put16(mem, out + k * 2, 0 if b == 0 else (sv + b) & 0xFFFF)


def caba(mem, e):
    """Run $1CABA."""
    s = s16v(S.u16(mem, e["g698"]) + 1 + S.u16(mem, e["g696"]) - 0x15)
    u = s & 0xFFFFFFFF
    s9 = s16v((s >> 1) + (0x15 - s16v(S.u16(mem, e["g696"]))))
    steps = e["stp1"] if s & 1 else e["stp0"]
    a4 = (e["extb"] + 2 * s) & 0xFFFFFFFF
    pi = S.u32(mem, e["pib"])
    smax = s16v(S.u16(mem, pi + 0x18))
    out = e["e1c28"]
    # d3 counts completed passes from 1, matching the addq before the compare.
    for d3 in range(1, 100):
        if s16v(s) < 0 or smax <= s16v(s):
            for k in range(4):
                S.put16(mem, out + k * 2, 0)
        else:
            d1 = u & 0xFF
            s3 = s9
            if d1 & 1:
                s3 = s16v(s3 + 0x16)
            a3 = (e["win"] + s16v(S.u16(mem, e["eb3a"] + (d1 & 0xFE)))) & 0xFFFFFFFF
            d1 = S.u8(mem, e["ed0a"] + s3)
            d1 = (d1 - 2) & 0xFFFFFFFF
            a3 = (a3 + d1) & 0xFFFFFFFF
            v = S.u32(mem, a3)
            d0 = S.u8(mem, e["ed0a"] + 0x2C + s3)
            v = (v >> (d0 & 63)) & 0x7FE
            w = S.u16(mem, e["t65a"] + v)
            w = caba_recode(mem, e, w)
            if w >= W_PASS:
                pass
            if w < W_CONST and w >= W_PASS:
                caba_mid(mem, e, a4, w, out)
            elif w >= W_CONST:
                caba_const(mem, e, a4, w, out)
            elif w == 0:
                caba_zero(mem, out)
            else:
                caba_struct(mem, pi, a4, w, out)
        s9 = s16v(s9 + s16v(S.u16(mem, steps)))
        steps += 2
        d0 = s16v(S.u16(mem, steps))
        steps += 2
        s = s16v(s + d0)
        d0 = s16v(d0 + d0)
        a4 = (a4 + d0) & 0xFFFFFFFF
        st2 = s16v(S.u16(mem, steps))
        steps += 2
        out = (out + st2 + 8) & 0xFFFFFFFF
        if d3 == CABA_PASSES:
            return


def ground(mem, rebuild, e):
    """Run $1CC62."""
    if rebuild:
        caba(mem, e)
    if s16v(S.u16(mem, e["g6a2"])) == 0:
        g4 = s16v(S.u16(mem, e["c38"]) - S.u16(mem, e["c42"]))
        g6 = s16v(S.u16(mem, e["c36"]) - S.u16(mem, e["c38"]))
    else:
        g4 = s16v(S.u16(mem, e["c36"]) - S.u16(mem, e["c2c"]))
        g6 = s16v(S.u16(mem, e["c2c"]) - S.u16(mem, e["c42"]))
    S.put16(mem, e["g6a4"], g4 & 0xFFFF)
    S.put16(mem, e["g6a6"], g6 & 0xFFFF)
    fx = s16v(S.u16(mem, e["m69e"]))
    fy = s16v(S.u16(mem, e["m69e"] + 2))
    c13 = s16v(S.u16(mem, e["c42"])) << 16
    return ((g4 * fx + g6 * fy) * 0x2000 + c13) & 0xFFFFFFFF


def windrose(mem, slot, e):
    """Run $25B40."""
    mem[slot + 0xCA] = 0
    for i in range(8):
        a = s16v(S.s8(mem, e["d3f4"] + i) << 11)
        b = s16v(S.s8(mem, e["d3fc"] + i) << 11)
        S.put16(mem, slot + 0x74 + i * 2, a & 0xFFFF)
        S.put16(mem, slot + 0x84 + i * 2, b & 0xFFFF)
        S.put16(mem, slot + 0x94 + i * 2, 0)


def scroll(mem, slot, flag, e):
    """Run $1B9CC."""
    if flag:
        S.put16(mem, e["g698"], 0xFFFF)
        S.put16(mem, e["g696"], 0xFFFF)
    bab2(mem, slot, e)
    s2 = s16v(S.u16(mem, slot + 0x14))
    c = mem[slot + 0x58]
    if c in (0x2F, 0x30, 0x31) and (S.u16(mem, e["g690"]) & 1):
        d0 = S.s32(mem, slot)
        if d0 < 0:
            d0 = -d0
        if d0 > VEL_BUMP:
            s2 = s16v(s2 + 2)
    d4 = s16v(S.u16(mem, e["g692"]) - S.u16(mem, e["g690"]) + 0x88)
    avg = (s16v(S.u16(mem, e["g690"])) + s16v(S.u16(mem, e["g692"]))) >> 1
    d2 = s16v(S.u16(mem, e["h97e"]) + s2 + 0x54 - (avg & 0xFFFF))
    i = (((d4 << 16) & 0xFFFFFFFF) + (d2 & 0xFFFF)) & 0xFFFFFFFF
    if i != S.u32(mem, slot + 0x1E) and i != S.u32(mem, slot + 0x22):
        S.put32(mem, slot + 0x26, S.u32(mem, slot + 0x22))
        S.put32(mem, slot + 0x22, S.u32(mem, slot + 0x1E))
        S.put32(mem, slot + 0x1E, i)


def near(mem, slot, e, cal):
    """Run $2637A."""
    s = s16v(S.u16(mem, e["state"]))
    tab = S.u32(mem, e["tab1e"] + (s * 4 & 0xFFFF))
    c1 = S.s8(mem, slot + 0x1D)
    best = 0x300
    a3 = tab
    while S.u8(mem, a3) != NONE_B:
        if s16v(S.u8(mem, a3 + 2)) == c1:
            u5 = s16v(S.u16(mem, slot + 0x32) - S.u8(mem, a3))
            u6 = s16v(S.u16(mem, slot + 0x34) - S.u8(mem, a3 + 1))
            m = metric(abs(u5) & 0xFFFF, abs(u6) & 0xFFFF)
            s2 = (S.u8(mem, a3) * 8 + 4) & 0xFFFF
            s3 = (S.u8(mem, a3 + 1) * 8 + 4) & 0xFFFF
            if prox(mem, slot, (s2, s3), 0x180, e) == 0 and m < best:
                S.put32(mem, e["g462"], s2)
                S.put32(mem, e["g466"], s3)
                mem[e["g472"]] = S.u8(mem, a3 + 2)
                best = m
        a3 += 4


def find(mem, slot, e, cal):
    """Run $262B2."""
    S.put32(mem, e["g462"], 0)
    S.put32(mem, e["g466"], 0)
    mem[e["g472"]] = 0xFF
    near(mem, slot, e, cal)
    if mem[e["g472"]] != NONE_B:
        return
    s = s16v(S.u16(mem, e["state"]))
    tab = S.u32(mem, e["tab1e"] + (s * 4 & 0xFFFF))
    pb = tab
    while S.u8(mem, pb) != NONE_B:
        pb += 4
    u5 = S.u8(mem, slot + 0x1D)
    if u5 != 0:
        u5 = (u5 - 1) & 0xFF
    while pb != tab - 4:
        s2 = (S.u8(mem, pb) * 8 + 4) & 0xFFFF
        s3 = (S.u8(mem, pb + 1) * 8 + 4) & 0xFFFF
        if prox(mem, slot, (s2, s3), 0x180, e) == 0 and S.u8(mem, pb + 2) == u5:
            S.put32(mem, e["g462"], s2)
            S.put32(mem, e["g466"], s3)
            mem[e["g472"]] = S.u8(mem, pb + 2)
            return
        pb -= 4


def ck(label, cond):
    print(f'    check(({cond}), "{label}");')


def hx(v, w=8):
    return "0x%08Xu" % (v & 0xFFFFFFFF)


def wrec(mem, addr, words):
    for i, wd in enumerate(words):
        S.put16(mem, addr + i * 2, wd & 0xFFFF)


def wtab(mem, addr, longs):
    for i, v in enumerate(longs):
        S.put32(mem, addr + i * 4, v & 0xFFFFFFFF)


def setup(mem, slot, e, st, cal):
    """Run $2591A."""
    find(mem, slot, e, cal)
    S.put32(mem, slot + 0x0C, (S.u32(mem, e["g462"]) << 16) & 0xFFFFFFFF)
    S.put32(mem, slot + 0x10, (S.u32(mem, e["g466"]) << 16) & 0xFFFFFFFF)
    S.put16(mem, e["g698"], 0xFFFF)
    S.put16(mem, e["g696"], 0xFFFF)
    bab2(mem, slot, e)
    g = ground(mem, 0, e)
    S.put32(mem, slot + 0x14, g & 0xFFFFFFFF)
    mem[slot + 0x1B] = mem[e["g472"]]
    S.put32(mem, slot + 0x08, 0)
    S.put32(mem, slot + 0x04, 0)
    S.put32(mem, slot + 0x00, 0)
    mem[slot + 0x56] = 0
    mem[slot + 0x36] = 0
    mem[slot + 0x58] = 0
    S.put32(mem, slot + 0x26, 0)
    S.put32(mem, slot + 0x22, 0)
    windrose(mem, slot, e)
    scroll(mem, slot, 0, e)
    S.requester(mem, slot, st, cal)


def _spawn_common(mem, slot):
    """Clear the velocity longs; preset +0x18 on the sub state."""
    S.put32(mem, slot + 0x04, 0)
    S.put32(mem, slot + 0x00, 0)
    if S.s8(mem, slot + 0x1A) == PRESET_SUB:
        mem[slot + 0x18] = 3


def spawn2(mem, slot, e, cal):
    """$25BAE with sub 2: plant the anim setup."""
    _spawn_common(mem, slot)
    cal.sound(mem, 0x38)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 2
    S.put32(mem, slot + 0x5A, e["anim0"])
    mem[slot + 0x56] = 2
    mem[slot + 0x1A] = 2


def spawn9(mem, slot, e):
    """$25BAE with sub 9: plant the script setup."""
    _spawn_common(mem, slot)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 4
    S.put32(mem, slot + 0x5A, e["scr062"])
    mem[slot + 0x1A] = 9


def spawn4(mem, slot, e, st, cal):
    """$25BAE with sub 4: full respawn with the $3C/$3D jingle."""
    _spawn_common(mem, slot)
    setup(mem, slot, e, st, cal)
    if mem[slot + 0x57] == E_CHAR:
        cal.sound(mem, 0x3C)
    else:
        cal.sound(mem, 0x3D)
    S.put32(mem, slot + 0x5A, 0)
    mem[slot + 0x1A] = 4
    S.put16(mem, slot + 0xD2, (S.u16(mem, slot + 0xD2) + 1) & 0xFFFF)


def anim_stranger(mem, slot, e, cal, d):
    """Run the $25C74 non-player drift accumulate for one tick."""
    mem[slot + 0x56] = (S.u8(mem, slot + 0x56) + (d & 0xFF)) & 0xFF
    if S.s8(mem, slot + 0x56) > ANIM_KILL56 or s16v(d) > ANIM_KILLD:
        cal.killslot(mem, slot)
        mem[slot + 0x18] = 2
        spawn2(mem, slot, e, cal)


def step_basic(mem, slot, e):
    """Plant the $25FC2 mode 1/5 start strip."""
    if S.s8(mem, slot + 0x56) <= FD2_MAX:
        mem[slot + 0x5F] = 0
        mem[slot + 0x60] = 2
        S.put32(mem, slot + 0x5A, e["scr_fd2"])
    else:
        mem[slot + 0x5F] = 0
        mem[slot + 0x60] = 2
        S.put32(mem, slot + 0x5A, e["scr_fb6"])


def step_dead(mem, slot, e, st, cal):
    """Run the $25FC2 mode 2 spent branch."""
    mem[slot + 0x67] = 0
    if slot == e["base0"] or slot == e["base0"] + 0xE2:
        S.put16(mem, slot + 0xA4, 0)
    if S.s8(mem, slot + 0x18) == MODE_DEAD:
        mem[slot + 0x18] = 0
        bank = 1 if slot == e["base0"] or slot == e["base0"] + 0xE2 else UNQUEUE_BANK
        cal.unqueue(mem, e["q3bc"], e["t1e2"], bank, S.s8(mem, slot + 0x19))
    else:
        mem[slot + 0x57] = 0x65
        spawn4(mem, slot, e, st, cal)


def step_last(mem, slot, e, cal):
    """Plant the $25FC2 last-frame strip when the anim ends."""
    if S.s8(mem, slot + 0x1A) != ANIM_MODE:
        return
    idx = s16v(((S.u32(mem, slot + 0x5A) - e["anim0"]) & 0xFFFFFFFF) >> 2)
    if idx == ANIM_LAST:
        S.put32(mem, slot + 0x62, e["scr_15f"])
        mem[slot + 0x66] = 0
        mem[slot + 0x67] = 1
        cal.sound(mem, 0x5F)


def step_end(mem, slot, e, st, cal):
    """Run the $25FC2 end-of-strip mode dispatch."""
    if S.s32(mem, S.u32(mem, slot + 0x5A)) != -1:
        return
    mode = S.s8(mem, slot + 0x1A)
    if mode in (1, 5):
        step_basic(mem, slot, e)
    elif mode == ANIM_MODE:
        f = S.s8(mem, slot + 0x56)
        if f == 0:
            mem[slot + 0x5F] = 0
            mem[slot + 0x60] = 2
            S.put32(mem, slot + 0x5A, e["scr_fd2"])
            mem[slot + 0x56] = 1
        elif f == 1:
            cal.diesound(mem)
            spawn2(mem, slot, e, cal)
        else:
            step_dead(mem, slot, e, st, cal)
    else:
        mem[slot + 0x57] = 0x65
        spawn4(mem, slot, e, st, cal)


def anim_spawn(mem, slot, e, st, cal):
    """Run the $25C74 spawn choice on the +0x20 anim word."""
    w = s16v(S.u16(mem, slot + 0x20))
    if not (W_LO < w < W_HI):
        mem[slot + 0x57] = 100
        spawn4(mem, slot, e, st, cal)
    else:
        spawn2(mem, slot, e, cal)


def anim(mem, slot, d, ctx):
    """Run $25C74. ctx bundles the (e, st, cal) triple."""
    e, st, cal = ctx
    saved = S.s8(mem, slot + 0x1A)
    player = slot == e["base0"] or slot == e["base0"] + 0xE2
    if player:
        if S.s8(mem, slot + 0x1A) == PRESET_SUB:
            mem[slot + 0x18] = 3
        mem[slot + 0x1A] = 1
    else:
        mem[slot + 0x1A] = 0x24
    sv = s16v(S.s8(mem, slot + 0x57) + s16v(d))
    sv = min(sv, 0x7F)
    mem[slot + 0x57] = sv & 0xFF
    if player:
        mid = S.s8(mem, slot + 0x56) + (
            (S.s8(mem, slot + 0x57) - S.s8(mem, slot + 0x56)) >> 1
        )
        if mid > MID_KILL:
            if saved in (1, 5):
                cal.diesound(mem)
                mem[slot + 0x5F] = 0
                mem[slot + 0x56] = 1
                mem[slot + 0x60] = 2
                S.put32(mem, slot + 0x5A, e["scr_fd2"])
            anim_spawn(mem, slot, e, st, cal)
        else:
            if saved == 1:
                return
            mem[slot + 0x5F] = 0
            mem[slot + 0x60] = 2
            S.put32(mem, slot + 0x5A, e["scr_faa"])
            cal.sound(mem, 0x39)
    else:
        anim_stranger(mem, slot, e, cal, d)


def step(mem, slot, e, st, cal):
    """Run $25FC2."""
    if S.s8(mem, slot + 0x1A) == ANIM_MODE:
        sc = S.u32(mem, slot + 0x5A)
        if e["anim0"] < sc < e["anim0"] + 0x80:
            idx = s16v((sc - e["anim0"]) >> 2)
            if idx > ANIM_LAST:
                mem[slot + 0x66] = (mem[slot + 0x66] + 1) & 0xFF
                if mem[slot + 0x66] == 1:
                    mem[slot + 0x66] = 0
                    S.put32(
                        mem, slot + 0x62, (S.u32(mem, slot + 0x62) + 4) & 0xFFFFFFFF
                    )
    mem[slot + 0x5F] = (mem[slot + 0x5F] + 1) & 0xFF
    if S.s8(mem, slot + 0x60) > S.s8(mem, slot + 0x5F):
        return
    mem[slot + 0x5F] = 0
    S.put32(mem, slot + 0x5A, (S.u32(mem, slot + 0x5A) + 4) & 0xFFFFFFFF)
    step_last(mem, slot, e, cal)
    step_end(mem, slot, e, st, cal)


def v_prox():
    slot = S.SLOT
    # P0: proximity returns across the three tables
    mem, _st, e, _cal = fresh()
    S.put16(mem, S.NSLOTS, 1)
    mem[S.BASE + 0x18] = 1
    S.put16(mem, S.BASE + 0x0C, 0x0010)
    S.put16(mem, S.BASE + 0x10, 0x0020)
    print("    /* P0: prox table 1 */")
    ck("p0 one", "rprox(mem, SLOT + 0xE2, 0x10, 0x20, 0x180, e) == 1")
    print('    check(get32(mem, IDX) == 0, "p0 idx");')
    assert prox(mem, S.SLOT + 0xE2, (0x10, 0x20), 0x180, e) == 1

    mem, _st, e, _cal = fresh()
    mem[R2B + 0x18] = 1
    S.put16(mem, R2B + 0x0C, 0x0030)
    S.put16(mem, R2B + 0x10, 0x0040)
    print("    /* P0b: prox table 2 */")
    assert prox(mem, slot, (0x30, 0x40), 0x180, e) == T2_HIT
    ck("p0b two", "rprox(mem, SLOT, 0x30, 0x40, 0x180, e) == 2")

    mem, _st, e, _cal = fresh()
    mem[R3B + 2 * 0x60 + 0x18] = 1
    S.put16(mem, R3B + 2 * 0x60 + 0x0C, 0x0050)
    S.put16(mem, R3B + 2 * 0x60 + 0x10, 0x0060)
    print("    /* P0c: prox table 3 */")
    assert prox(mem, slot, (0x50, 0x60), 0x180, e) == T3_HIT
    ck("p0c four", "rprox(mem, SLOT, 0x50, 0x60, 0x180, e) == 4")

    mem, _st, e, _cal = fresh()
    print("    /* P0d: prox miss */")
    assert prox(mem, slot, (0x10, 0x20), 0x180, e) == 0
    ck("p0d none", "rprox(mem, SLOT, 0x10, 0x20, 0x180, e) == 0")


def v_spawn():
    slot = S.SLOT
    # S2/S9: spawn sub-op plants
    mem, _st, e, cal = fresh()
    mem[slot + 0x1A] = 6
    spawn2(mem, slot, e, cal)
    print("    /* S0: spawn sub2 */")
    ck("s0 live", "mem[SLOT + 0x18] == 3")
    ck("s0 sfx", "mem[LATCH] == 0x38")
    ck("s0 ptr", f"get32(mem, SLOT + 0x5A) == {hx(ANIM0)}")
    ck("s0 mode", "mem[SLOT + 0x1A] == 2")

    mem, _st, e, cal = fresh()
    spawn9(mem, slot, e)
    print("    /* S1: spawn sub9 */")
    ck("s1 ptr", f"get32(mem, SLOT + 0x5A) == {hx(0x1B00)}")
    ck("s1 mode", "mem[SLOT + 0x1A] == 9")


def v_setup():
    slot = S.SLOT
    # T0: full level-entry setup through near()
    mem, st, e, cal = fresh()
    S.put16(mem, S.RSTATE, 0)
    S.put32(mem, TABE, 0x1600)
    mem[slot + 0x1D] = 7
    S.put16(mem, slot + 0x32, 2)
    S.put16(mem, slot + 0x34, 3)
    mem[0x1600] = 2
    mem[0x1601] = 3
    mem[0x1602] = 7
    mem[0x1603] = 0
    mem[0x1604] = 0xFF
    S.put16(mem, C38, 0x0010)
    S.put16(mem, C42, 0x0004)
    S.put16(mem, C36, 0x0020)
    S.put16(mem, M69E, 0x0002)
    S.put16(mem, M69E + 2, 0x0003)
    S.put32(mem, PIB, 0x1C00)
    S.put16(mem, 0x1C00 + 0x18, 5)
    S.put32(mem, 0x1C00 + 0x0C, 0)
    mem[D3F4] = 0x02
    setup(mem, slot, e, st, cal)
    print(f"    /* T0: setup, sounds={cal.sounds} */")
    ck("t0 x", "get32(mem, SLOT + 0x0C) == 0x00140000u")
    ck("t0 y", "get32(mem, SLOT + 0x10) == 0x001C0000u")
    ck("t0 cls", "mem[SLOT + 0x1B] == 7")
    ck("t0 gnd", "get32(mem, SLOT + 0x14) == 0x000D0000u")
    ck("t0 w74", "get16(mem, SLOT + 0x74) == 0x1000u")
    ck("t0 quiet", "mem[LATCH] == 0xFF")


def v_anim():
    # A0: player anim plants 20FAA with sound 0x39
    mem, st, e, cal = fresh()
    q = BASE0
    mem[q + 0x1A] = 3
    mem[q + 0x56] = 0
    mem[q + 0x57] = 0
    S.put16(mem, S.RSTATE, 0)
    anim(mem, q, 5, (e, st, cal))
    print("    /* A0: anim plant faa */")
    ck("a0 mode", "mem[BASE0 + 0x1A] == 1")
    ck("a0 ptr", f"get32(mem, BASE0 + 0x5A) == {hx(0x1B20)}")
    ck("a0 sfx", "mem[LATCH] == 0x39")

    # A0b: mid over the line with a safe velocity runs spawn 2
    mem, st, e, cal = fresh()
    q = BASE0
    mem[q + 0x1A] = 1
    mem[q + 0x56] = 0x10
    mem[q + 0x57] = 0x30
    S.put16(mem, q + 0x20, 0)
    S.put16(mem, S.RSTATE, 0)
    anim(mem, q, 0, (e, st, cal))
    print(f"    /* A0b: anim mid spawn2, sounds={cal.sounds} */")
    ck("a0b mode", "mem[BASE0 + 0x1A] == 2")
    ck("a0b sfx", "mem[LATCH] == 0x38")


def v_anim2():
    # A0c: wild velocity runs the full respawn setup
    mem, st, e, cal = fresh()
    q = BASE0
    mem[q + 0x1A] = 1
    mem[q + 0x19] = 7
    mem[q + 0x56] = 0x10
    mem[q + 0x57] = 0x30
    S.put16(mem, q + 0x20, 0x0100)
    S.put16(mem, S.RSTATE, 0)
    S.put32(mem, TABE, 0x1600)
    mem[q + 0x1D] = 7
    S.put16(mem, q + 0x32, 2)
    S.put16(mem, q + 0x34, 3)
    mem[0x1600] = 2
    mem[0x1601] = 3
    mem[0x1602] = 7
    mem[0x1603] = 0
    mem[0x1604] = 0xFF
    S.put16(mem, C38, 0x0010)
    S.put16(mem, C42, 0x0004)
    S.put16(mem, C36, 0x0020)
    S.put16(mem, M69E, 0x0002)
    S.put16(mem, M69E + 2, 0x0003)
    S.put32(mem, PIB, 0x1C00)
    S.put16(mem, 0x1C00 + 0x18, 5)
    S.put32(mem, 0x1C00 + 0x0C, 0)
    mem[D3F4] = 0x02
    anim(mem, q, 0, (e, st, cal))
    print(f"    /* A0c: anim wild setup, sounds={cal.sounds} */")
    ck("a0c v57", "mem[BASE0 + 0x57] == 100")
    ck("a0c mode", "mem[BASE0 + 0x1A] == 4")
    ck("a0c d2", "get16(mem, BASE0 + 0xD2) == 1")
    ck("a0c last", "mem[LATCH] == 0x3D")

    # A1: foreign slot with a big step kills and respawns
    mem, st, e, cal = fresh()
    q = BASE0 + 0x100
    mem[q + 0x1A] = 3
    mem[q + 0x19] = 9
    mem[KQ] = 0xFF
    anim(mem, q, 0x20, (e, st, cal))
    print(f"    /* A1: anim kill, sounds={cal.sounds} */")
    ck("a1 mode", "mem[BASE0 + 0x100 + 0x1A] == 2")
    ck("a1 dead", "mem[BASE0 + 0x100 + 0x18] == 2")
    ck("a1 last", "mem[LATCH] == 0x38")


def v_step():
    slot = S.SLOT
    # R0: step-up counter inside the window
    mem, st, e, cal = fresh()
    mem[slot + 0x1A] = 2
    S.put32(mem, slot + 0x5A, ANIM0 + 0x28)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 1
    S.put32(mem, slot + 0x62, 0x100)
    mem[slot + 0x66] = 0
    step(mem, slot, e, st, cal)
    print("    /* R0: step counter */")
    ck("r0 cnt", "mem[SLOT + 0x66] == 0")
    ck("r0 ptr", "get32(mem, SLOT + 0x62) == 0x104u")
    ck("r0 adv", f"get32(mem, SLOT + 0x5A) == {hx(ANIM0 + 0x2C)}")

    # R1: frame 9 plants the 0x15F script with sound
    mem, st, e, cal = fresh()
    mem[slot + 0x1A] = 2
    S.put32(mem, slot + 0x5A, ANIM0 + 0x20)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 1
    mem[slot + 0x20] = 0
    step(mem, slot, e, st, cal)
    print("    /* R1: frame 9 plant */")
    ck("r1 tab", f"get32(mem, SLOT + 0x62) == {hx(0x1B40)}")
    ck("r1 f67", "mem[SLOT + 0x66] == 0 && mem[SLOT + 0x67] == 1")
    ck("r1 sfx", "mem[LATCH] == 0x5F")


def v_step2():
    slot = S.SLOT
    # R2: mode 1 end of script replants by the counter byte
    mem, st, e, cal = fresh()
    mem[slot + 0x1A] = 1
    S.put32(mem, slot + 0x5A, 0x1B50)
    S.put32(mem, 0x1B54, 0xFFFFFFFF)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 1
    mem[slot + 0x56] = 5
    step(mem, slot, e, st, cal)
    print("    /* R2: mode1 replant */")
    ck("r2 ptr", f"get32(mem, SLOT + 0x5A) == {hx(0x1B30)}")
    ck("r2 mode", "mem[SLOT + 0x5F] == 0 && mem[SLOT + 0x60] == 2")

    # R3: mode 2 counter 0 replants and bumps the flavor
    mem, st, e, cal = fresh()
    mem[slot + 0x1A] = 2
    S.put32(mem, slot + 0x5A, 0x1B50)
    S.put32(mem, 0x1B54, 0xFFFFFFFF)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 1
    mem[slot + 0x56] = 0
    step(mem, slot, e, st, cal)
    print("    /* R3: mode2 replant */")
    ck("r3 ptr", f"get32(mem, SLOT + 0x5A) == {hx(0x1B10)}")
    ck("r3 flv", "mem[SLOT + 0x56] == 1")

    # R4: mode 2 counter 1 dies and respawns
    mem, st, e, cal = fresh()
    mem[slot + 0x1A] = 2
    mem[slot + 0x19] = 7
    S.put32(mem, slot + 0x5A, 0x1B50)
    S.put32(mem, 0x1B54, 0xFFFFFFFF)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 1
    mem[slot + 0x56] = 1
    S.put16(mem, S.RSTATE, 3)
    step(mem, slot, e, st, cal)
    print(f"    /* R4: mode2 death, sounds={cal.sounds} */")
    ck("r4 mode", "mem[SLOT + 0x1A] == 2")
    ck("r4 last", "mem[LATCH] == 0x38")


def v_step3():
    # R5: stranger slot unqueues bank 2 on death
    mem, st, e, cal = fresh()
    q = BASE0 + 0x100
    mem[q + 0x1A] = 2
    mem[q + 0x19] = 5
    mem[q + 0x18] = 2
    S.put32(mem, q + 0x5A, 0x1B50)
    S.put32(mem, 0x1B54, 0xFFFFFFFF)
    mem[q + 0x5F] = 0
    mem[q + 0x60] = 1
    mem[q + 0x56] = 2
    S.put16(mem, S.RSTATE, 0)
    mem[e["q3bc"]] = 0
    mem[e["q3bc"] + 1] = 0xFF
    S.put32(mem, e["t1e2"], 0x1400)
    mem[0x1400] = 2
    mem[0x1401] = 5
    step(mem, q, e, st, cal)
    print(f"    /* R5: unqueue bank2, sounds={cal.sounds} */")
    ck("r5 q", "mem[Q3BC] == 0xFF && mem[0x1400] == 0")
    ck("r5 live", "mem[BASE0 + 0x100 + 0x18] == 0")


def v_step4():
    slot = S.SLOT
    # R6: other modes ride the 0x65 respawn
    mem, st, e, cal = fresh()
    mem[slot + 0x1A] = 7
    mem[slot + 0x19] = 7
    S.put32(mem, slot + 0x5A, 0x1B50)
    S.put32(mem, 0x1B54, 0xFFFFFFFF)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 1
    S.put16(mem, S.RSTATE, 0)
    S.put32(mem, TABE, 0x1600)
    mem[slot + 0x1D] = 7
    S.put16(mem, slot + 0x32, 2)
    S.put16(mem, slot + 0x34, 3)
    mem[0x1600] = 2
    mem[0x1601] = 3
    mem[0x1602] = 7
    mem[0x1603] = 0
    mem[0x1604] = 0xFF
    S.put16(mem, C38, 0x0010)
    S.put16(mem, C42, 0x0004)
    S.put16(mem, C36, 0x0020)
    S.put16(mem, M69E, 0x0002)
    S.put16(mem, M69E + 2, 0x0003)
    S.put32(mem, PIB, 0x1C00)
    S.put16(mem, 0x1C00 + 0x18, 5)
    S.put32(mem, 0x1C00 + 0x0C, 0)
    mem[D3F4] = 0x02
    step(mem, slot, e, st, cal)
    print(f"    /* R6: other mode setup, sounds={cal.sounds} */")
    ck("r6 flv", "mem[SLOT + 0x57] == 0x65")
    ck("r6 mode", "mem[SLOT + 0x1A] == 4")


def v_near():
    slot = S.SLOT
    # F0: near misses, the backward scan plants from the tail
    mem, _st, e, cal = fresh()
    S.put32(mem, TABE, 0x1600)
    mem[0x1600] = 4
    mem[0x1601] = 5
    mem[0x1602] = 9
    mem[0x1603] = 0
    mem[0x1604] = 0x10
    mem[0x1605] = 0x10
    mem[0x1606] = 7
    mem[0x1607] = 0
    mem[0x1608] = 0xFF
    mem[slot + 0x1D] = 8
    S.put16(mem, slot + 0x32, 2)
    S.put16(mem, slot + 0x34, 3)
    mem[S.BASE + 0x18] = 1
    S.put16(mem, S.BASE + 0x0C, 0x0024)
    S.put16(mem, S.BASE + 0x10, 0x002C)
    S.put16(mem, S.NSLOTS, 1)
    find(mem, slot, e, cal)
    print("    /* F0: backward plant */")
    ck("f0 x", "get32(mem, G462) == 0x84u")
    ck("f0 y", "get32(mem, G466) == 0x84u")
    ck("f0 cls", "mem[G472] == 7")


def v_extent():
    # G0: extent rebuild fills zeros through the struct path
    mem, _st, e, _cal = fresh()
    S.put16(mem, G696, 0)
    S.put16(mem, G698, 0x14)
    S.put16(mem, EB3A, 0x0020)
    mem[ED0A + 0x15] = 2
    mem[ED0A + 0x41] = 0
    S.put32(mem, 0x1720, 0)
    S.put16(mem, T65A, 0)
    S.put32(mem, PIB, 0x1C00)
    S.put16(mem, 0x1C00 + 0x18, 5)
    caba(mem, e)
    print("    /* G0: caba zeros */")
    ck("g0 w0", "get16(mem, E1C28) == 0 && get16(mem, E1C28 + 30) == 0")

    # G0b: the 0xF000 path fills a constant
    mem, _st, e, _cal = fresh()
    S.put16(mem, G696, 0)
    S.put16(mem, G698, 0x14)
    S.put16(mem, EB3A, 0x0020)
    mem[ED0A + 0x15] = 2
    mem[ED0A + 0x41] = 0
    S.put32(mem, WIN + 0x20, 0x12345678)
    S.put16(mem, T65A + 0x678, 0xF123)
    S.put16(mem, EXTB, 0x0100)
    S.put32(mem, PIB, 0x1C00)
    S.put16(mem, 0x1C00 + 0x18, 5)
    caba(mem, e)
    print("    /* G0b: caba const fill */")
    ck("g0b w0", "get16(mem, E1C28) == 0xE3u")
    ck("g0b w30", "get16(mem, E1C28 + 30) == 0xE3u")


def v_publish():
    slot = S.SLOT
    # B0a: publish without a scroll move skips the rebuild
    mem, _st, e, _cal = fresh()
    e2 = dict(e)
    e2["disp"] = 0x1C20
    S.put16(mem, slot + 0x0C, 0x0018)
    S.put16(mem, slot + 0x10, 0x0028)
    S.put16(mem, slot + 0x14, 0x0038)
    S.put16(mem, G696, 5)
    S.put16(mem, G698, 7)
    bab2(mem, slot, e2)
    print("    /* B0a: publish quiet */")
    ck("b0a pub", "get16(mem, G690) == 0x18u && get16(mem, G692) == 0x28u")
    ck("b0a idx", "get16(mem, 0x1C20 + 0x16) == 3")
    ck("b0a calm", "get16(mem, G696) == 5")

    # B0b: aliased publish moves the scroll and rebuilds zeros
    mem, _st, e, _cal = fresh()
    S.put16(mem, slot + 0x0C, 0x0018)
    S.put16(mem, slot + 0x10, 0x0028)
    S.put16(mem, slot + 0x14, 0x0038)
    S.put16(mem, G696, 0x14)
    S.put16(mem, G698, 0x14)
    S.put16(mem, EB3A, 0x0020)
    mem[ED0A + 0x15] = 2
    mem[ED0A + 0x41] = 0
    S.put32(mem, 0x1720, 0)
    S.put16(mem, T65A, 0)
    S.put32(mem, PIB, 0x1C00)
    S.put16(mem, 0x1C00 + 0x18, 5)
    e3 = dict(e)
    e3["disp"] = G696 - 0x16
    bab2(mem, slot, e3)
    print("    /* B0b: publish rebuilds */")
    ck("b0b scroll", "get16(mem, G696) == 3")
    ck("b0b out", "get16(mem, E1C28) == 0 && get16(mem, E1C28 + 6) == 0")


def v_scroll():
    slot = S.SLOT
    # SC0: scroll packs the height and shifts history
    mem, _st, e, _cal = fresh()
    S.put16(mem, slot + 0x14, 0x0010)
    mem[slot + 0x58] = 0
    S.put32(mem, slot, 0)
    S.put16(mem, G690, 0x0100)
    S.put16(mem, G692, 0x0200)
    S.put16(mem, H97E, 0x0040)
    S.put32(mem, slot + 0x1E, 0x11111111)
    S.put32(mem, slot + 0x22, 0x22222222)
    S.put32(mem, slot + 0x26, 0x33333333)
    e4 = dict(e)
    e4["disp"] = 0x1C20
    scroll(mem, slot, 0, e4)
    print("    /* SC0: scroll pack */")
    ck("sc0 same", "get16(mem, G696) == 0 && get16(mem, G698) == 0")
    ck("sc0 new", "get32(mem, SLOT + 0x1E) == 0x008800A4u")
    ck(
        "sc0 shift",
        "get32(mem, SLOT + 0x22) == 0x11111111u && "
        + "get32(mem, SLOT + 0x26) == 0x22222222u",
    )

    # SC0b: fast marble with odd low bit bumps the slice
    mem, _st, e, _cal = fresh()
    S.put16(mem, slot + 0x14, 0x0010)
    mem[slot + 0x58] = 0x30
    S.put32(mem, slot, 0x00005000)
    S.put16(mem, G690, 0x0001)
    S.put16(mem, G692, 0x0200)
    S.put16(mem, H97E, 0x0040)
    S.put32(mem, slot + 0x1E, 0x11111111)
    S.put32(mem, slot + 0x22, 0x22222222)
    S.put32(mem, slot + 0x26, 0x33333333)
    mem[slot + 0x0C] = 0
    S.put16(mem, slot + 0x0C, 0x0001)
    e4 = dict(e)
    e4["disp"] = 0x1C20
    scroll(mem, slot, 0, e4)
    print("    /* SC0b: scroll bump */")
    ck("sc0b new", "get32(mem, SLOT + 0x1E) == 0x008700A6u")


def v_dir():
    slot = S.SLOT
    # W0: direction init from the ROM byte tables
    mem, _st, e, _cal = fresh()
    for i, (a, b) in enumerate(
        [
            (0x02, 0x02),
            (0x02, 0xFE),
            (0x00, 0xFC),
            (0xFE, 0xFE),
            (0xFC, 0xFE),
            (0x00, 0x00),
            (0x04, 0x02),
            (0x00, 0x04),
        ]
    ):
        mem[D3F4 + i] = a
        mem[D3FC + i] = b
    windrose(mem, slot, e)
    print("    /* W0: windrose */")
    ck("w0 a", "get16(mem, SLOT + 0x74) == 0x1000u")
    ck("w0 b", "get16(mem, SLOT + 0x84) == 0x1000u")
    ck(
        "w0 z",
        "get16(mem, SLOT + 0x74 + 14) == 0x2000u && "
        + "get16(mem, SLOT + 0x94) == 0 && mem[SLOT + 0xCA] == 0",
    )


def v_ground():
    # H0: ground from the flat cells
    mem, _st, e, _cal = fresh()
    S.put16(mem, G6A2, 0)
    S.put16(mem, C38, 0x0010)
    S.put16(mem, C42, 0x0004)
    S.put16(mem, C36, 0x0020)
    S.put16(mem, M69E, 0x0002)
    S.put16(mem, M69E + 2, 0x0003)
    g = ground(mem, 0, e)
    print(f"    /* H0: ground flat, got=0x{g:X} */")
    ck("h0 ret", "rground(mem, 0, e) == 0x000D0000u")
    ck("h0 g4", "get16(mem, G6A4) == 12")
    ck("h0 g6", "get16(mem, G6A6) == 16")

    # H0b: ground from the sloped cells
    mem, _st, e, _cal = fresh()
    S.put16(mem, G6A2, 1)
    S.put16(mem, C36, 0x0020)
    S.put16(mem, C2C, 0x0008)
    S.put16(mem, C42, 0x0004)
    S.put16(mem, M69E, 0x0002)
    S.put16(mem, M69E + 2, 0x0003)
    g = ground(mem, 0, e)
    print(f"    /* H0b: ground slope, got=0x{g:X} */")
    ck("h0b ret", "rground(mem, 0, e) == 0x000B8000u")

    # H0c: rebuild runs the zero-fill then grounds out at zero
    mem, _st, e, _cal = fresh()
    S.put16(mem, G696, 0)
    S.put16(mem, G698, 0x14)
    S.put16(mem, EB3A, 0x0020)
    mem[ED0A + 0x15] = 2
    mem[ED0A + 0x41] = 0
    S.put32(mem, 0x1720, 0)
    S.put16(mem, T65A, 0)
    S.put32(mem, PIB, 0x1C00)
    S.put16(mem, 0x1C00 + 0x18, 5)
    S.put16(mem, M69E, 0x0002)
    S.put16(mem, M69E + 2, 0x0003)
    g = ground(mem, 1, e)
    print(f"    /* H0c: ground rebuild, got=0x{g:X} */")
    ck("h0c ret", "rground(mem, 1, e) == 0")
    ck("h0c out", "get16(mem, E1C28) == 0")


def run_vectors():
    v_prox()
    v_spawn()
    v_setup()
    v_anim()
    v_anim2()
    v_step()
    v_step2()
    v_step3()
    v_step4()
    v_near()
    v_extent()
    v_publish()
    v_scroll()
    v_dir()
    v_ground()


if __name__ == "__main__":
    print("    /* generated by tests/models/respawn_model.py */")
    run_vectors()
