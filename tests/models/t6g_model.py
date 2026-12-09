#!/usr/bin/env python3
"""Cross-model for t6g: the $29CCE worker.

Covers $2648C (slot publish), $1216A (absolute value),
$13A98 (bounded RNG with fixed $4003A6 state), $1BC88
(proximity slot swap), $1CD00 (plane projection), and
the $29CCE dispatch arms. Written from the Ghidra
disassembly (trust the disassembly over the decompile)
plus live Phosphor reads of the ROM tables: a second
transcription by the same author that catches slips, not
shared misreadings.

Usage: python3 t6g_model.py  (prints vectors as C checks)
"""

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
CNT = 0x1514
ST3A = 0x1516
LATCH = 0x151A
DISQ = 0x151C
CNT396 = 0x151E
QTAB = 0x1520
T1TAB = 0x1540
T2TAB = 0x1560
T3TAB = 0x1580
CNT39C = 0x15A0
FDE = 0x15C0

SIGN16 = 0x8000  # word reads at/above this are negative
SIGN32 = 0x80000000  # long reads at/above this are negative
SIGN8 = 0x80  # byte reads at/above this are negative
NONE_B = 0xFF  # ROM -1 marker for flag/queue bytes
HIT_DXY = 7  # bc88 record window half-extent in x and y
HIT_DZ = 14  # bc88 record window half-extent in z
SKIP_SECOND = 2  # $400394 count that skips the $3B jingle
MODE_DEAD = 2  # slot mode the grant loop and attr path skip
MODE_KILL = 2  # slot mode selecting the $1CD00 kill branch
UNQUEUE_BANK = 2  # queue bank the $18F46 splice matches
PRESET_SUB = 6  # slot +0x1A value making $25BAE preset +0x18
PROX_SKIP = 0x0A  # slot +0x58 value skipping the $1BC88 scan
METRIC_MAX = 0x70  # proximity metric at/above this misses
EXTENT_LO = 0x800  # flag words above this take the -$1000 extent
EXTENT_HI = 0x7FFF  # flag words at/below this take the extent
DOT_MIN = 0x400  # |dot| below this folds to negate-or-kill
KILL_D = 0x100000  # |slot+0x14 - slot+0x2A| above this kills


def u16(mem, a):
    return (mem[a] << 8) | mem[a + 1]


def s16(mem, a):
    v = u16(mem, a)
    return v - 0x10000 if v >= SIGN16 else v


def u32(mem, a):
    return (mem[a] << 24) | (mem[a + 1] << 16) | (mem[a + 2] << 8) | mem[a + 3]


def put16(mem, a, v):
    mem[a] = (v >> 8) & 0xFF
    mem[a + 1] = v & 0xFF


def put32(mem, a, v):
    mem[a] = (v >> 24) & 0xFF
    mem[a + 1] = (v >> 16) & 0xFF
    mem[a + 2] = (v >> 8) & 0xFF
    mem[a + 3] = v & 0xFF


def wrap(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v >= SIGN32 else v


def wrap16(v):
    v &= 0xFFFF
    return v - 0x10000 if v >= SIGN16 else v


# $2648C: publish G684/688/68C into slot+0x0C/+0x10/+0x14.
def copy684(mem, slot, e):
    put32(mem, slot + 0x0C, u32(mem, e["g684"]))
    put32(mem, slot + 0x10, u32(mem, e["g688"]))
    put32(mem, slot + 0x14, u32(mem, e["g68C"]))


# $1216A: absolute value of a long (matches sis_abs32,
# including the INT32_MIN wrap).
def labs32(v):
    v = wrap(v)
    return wrap(0 - v) if v < 0 else v


# $13A98: bounded RNG. state is the $4003A6 word, bound is
# the stack long (low word used). D0 high word passes
# through untouched, modeled by d0hi. The reduction uses
# a signed greater-than compare, not an unsigned one.
def randb(state, bound, d0hi=0):
    d0 = ((d0hi << 16) | state) & 0xFFFFFFFF
    mask = 0xFFFF0000
    work = bound & 0xFFFF
    while True:
        lo = d0 & 0xFF
        hi = (d0 >> 8) & 0xFF
        mixed = (lo ^ hi) & 0xFF
        if mixed == 0:
            mixed = 0x40
        x = (mixed >> 6) & 1
        lo16 = d0 & 0xFFFF
        lo16 = ((lo16 << 1) & 0xFFFF) | x
        d0 = (d0 & 0xFFFF0000) | lo16
        mask = ((mask << 1) | (mask >> 31)) & 0xFFFFFFFF
        work = (work >> 1) & 0xFFFF
        if work == 0:
            break
    state = d0 & 0xFFFF
    if bound == 0:
        return state, d0
    r = (d0 & 0xFFFF) & (mask & 0xFFFF)
    n = bound & 0xFFFF
    while True:
        rs = r - 0x10000 if r >= SIGN16 else r
        ns = n - 0x10000 if n >= SIGN16 else n
        if ns > rs:
            break
        r = (r - n) & 0xFFFF
    return state, (d0 & 0xFFFF0000) | r


def ck(label, cond):
    print(f'    check(({cond}), "{label}");')


def fresh():
    mem = bytearray(MEMSZ)
    mem[LATCH] = 0xFF
    e = {
        "base0": BASE0,
        "g684": G684,
        "g688": G688,
        "g68C": G68C,
        "g690": G690,
        "g692": G692,
        "g694": G694,
        "g698": G698,
        "cnt": CNT,
        "st3a": ST3A,
        "latch": LATCH,
        "disq": DISQ,
        "cnt396": CNT396,
        "qtab": QTAB,
        "t1tab": T1TAB,
        "t2tab": T2TAB,
        "t3tab": T3TAB,
        "cnt39c": CNT39C,
        "ac6t": AC6T,
        "ad6t": AD6T,
        "c5et": C5ET,
        "fde": FDE,
    }
    return mem, e


def poke_ad6(mem, e):
    for i, v in enumerate(AD6):
        mem[e["ad6t"] + i] = v


def v_copy(mem, e):
    put32(mem, e["g684"], 0x11111111)
    put32(mem, e["g688"], 0x22222222)
    put32(mem, e["g68C"], 0x33333333)
    copy684(mem, SLOT, e)
    print("    /* C0: 2648C publish */")
    ck("c0 x", "get32(mem, SLOT + 0x0C) == 0x11111111u")
    ck("c0 y", "get32(mem, SLOT + 0x10) == 0x22222222u")
    ck("c0 z", "get32(mem, SLOT + 0x14) == 0x33333333u")


def v_abs():
    print("    /* A0: 1216A absolute value */")
    for v, want in [
        (0, 0),
        (5, 5),
        (-5, 5),
        (-1, 1),
        (0x7FFFFFFF, 0x7FFFFFFF),
        (-0x80000000, -0x80000000),
    ]:
        got = labs32(v)
        assert got == want, (v, got, want)
        ck(f"a0 {v & 0xFFFFFFFF}", f"sis_abs32({wrap(v)}) == {wrap(want)}")


def v_rand():
    print("    /* R0: 13A98 bounded RNG (state, bound -> state, res) */")
    for st, bound, d0hi in [
        (0x1234, 0x2000, 0),
        (0, 2, 0),
        (0xFFFF, 0, 0),
        (0x8000, 0xA000, 0),
        (0x4000, 1, 0),
        (0x1234, 0xA000, 0),
    ]:
        ns, res = randb(st, bound, d0hi)
        print(
            f"    /* R0: check({bound}, 0x{st:04x}, "
            f"0x{res & 0xFFFF:04x}, 0x{ns:04x}) */"
        )


def s8(mem, a):
    v = mem[a]
    return v - 0x100 if v >= SIGN8 else v


# $24AD6 velocity bytes 0..49 (live ROM read).
AD6 = [
    8,
    8,
    9,
    9,
    10,
    11,
    12,
    13,
    0,
    13,
    0,
    14,
    0,
    15,
    0,
    16,
    0,
    17,
    0,
    18,
    0,
    19,
    0,
    20,
    0,
    21,
    0,
    22,
    0,
    23,
    0,
    24,
    0,
    25,
    0,
    26,
    0,
    27,
    0,
    28,
    0,
    29,
    0,
    30,
    0,
    31,
    0,
    32,
    0,
    33,
]


def metric16(ax, ay):
    x = (ax << 4) & 0xFFFF
    y = (ay << 4) & 0xFFFF
    if x <= y:
        return (y + 3 * (x >> 3)) & 0xFFFF
    return (x + 3 * (y >> 3)) & 0xFFFF


# $15D10: nearest-record search over the 6-byte table at
# slot+0x72. Plants the best record address at slot+0x6E.
# d6in models the entry D6 (caller residue on all-miss).
def nearest(mem, slot, d6in=0):
    d5 = (
        wrap(
            (
                u32(mem, slot + 0x0C)
                if u32(mem, slot + 0x0C) < SIGN32
                else u32(mem, slot + 0x0C) - 0x100000000
            )
            >> 19
        )
        & 0xFFFF
    )
    d4 = (
        wrap(
            (
                u32(mem, slot + 0x10)
                if u32(mem, slot + 0x10) < SIGN32
                else u32(mem, slot + 0x10) - 0x100000000
            )
            >> 19
        )
        & 0xFFFF
    )
    best = 0x400
    at = d6in
    a1 = u32(mem, slot + 0x72)
    while True:
        if s8(mem, a1) == -1 or s8(mem, a1 + 1) == -1:
            break
        dx = wrap16(d5 - s8(mem, a1))
        dy = wrap16(d4 - s8(mem, a1 + 1))
        m = metric16(abs(dx), abs(dy))
        if m < best:
            best = m
            at = a1
        a1 += 6
    put32(mem, slot + 0x6E, at)
    return at


# $158AC: sound request. Latch takes the id unless the
# disable word is set (id forced 0, latch untouched).
def sfx(mem, e, sid):
    if mem[e["disq"]] != 0:
        return 0
    mem[e["latch"]] = sid & 0xFF
    return 1


# $15884: death jingle, 0x3A always plus 0x3B unless the
# $400394 count word is 2.
def diesfx(mem, e):
    sfx(mem, e, 0x3A)
    if u16(mem, e["cnt"]) != SKIP_SECOND:
        sfx(mem, e, 0x3B)


# $285B0 with idx 3: add t2[3] to the score, plant t3[3],
# flag the id bit, set the mode latches.
def award3(mem, rec, e):
    dv = u16(mem, e["t2tab"] + 3 * 2)
    put32(mem, rec + 0xBC, (u32(mem, rec + 0xBC) + dv) & 0xFFFFFFFF)
    mem[e["cnt39c"]] = mem[e["cnt39c"]] | ((1 << (mem[rec + 0x19] & 0x3F)) & 0xFF)
    put32(mem, rec + 0xD4, u32(mem, e["t3tab"] + 12))
    mem[rec + 0x70] = 0
    mem[rec + 0x68] = 0
    mem[rec + 0x69] = 0xFF
    mem[rec + 0xD8] = 1


# $15BD0 grant half: award-3 to every live non-mode-2
# slot, trip count is the cnt396 word.
def grant(mem, e):
    n = u16(mem, e["cnt396"])
    i = 0
    while i != n:
        rec = e["base0"] + i * 0xE2
        if mem[rec + 0x18] != 0 and mem[rec + 0x18] != MODE_DEAD:
            award3(mem, rec, e)
        i += 1


# $25BAE with sub 2: clear vels, plant the setup block.
# The +0x18 in the decompile is undefined4 arithmetic,
# so it lands on the +0x60 byte like the C port.
def rspawn2(mem, slot, e):
    put32(mem, slot, 0)
    put32(mem, slot + 4, 0)
    if mem[slot + 0x1A] == PRESET_SUB:
        mem[slot + 0x18] = 3
    sfx(mem, e, 0x38)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 2
    put32(mem, slot + 0x5A, e["fde"])
    mem[slot + 0x56] = 2
    mem[slot + 0x1A] = 2


def v_near():
    print("    /* N0: 15D10 nearest pick */")
    mem, _ = fresh()
    put32(mem, SLOT + 0x0C, 0x00100000)
    put32(mem, SLOT + 0x10, 0x00200000)
    tab = 0x0600
    put32(mem, SLOT + 0x72, tab)
    mem[tab + 0] = 0xF0
    mem[tab + 1] = 0x10
    mem[tab + 6] = 0x10
    mem[tab + 7] = 0x20
    mem[tab + 12] = 0xFF
    at = nearest(mem, SLOT)
    print(f"    /* N0: at=0x{at:04x} */")
    ck("n0 at", f"get32(mem, SLOT + 0x6E) == 0x{at:04X}u")


# $1BC88 candidate check: live record in the probe window
# with the proximity metric under the cap.
def hit_found(mem, slot, e, a3):
    if mem[a3 + 0x18] != 1:
        return False
    dx = wrap16(s16(mem, e["g690"]) - s16(mem, a3 + 0x0C))
    dy = wrap16(s16(mem, e["g692"]) - s16(mem, a3 + 0x10))
    dz = wrap16(s16(mem, e["g694"]) - s16(mem, a3 + 0x14))
    if not (-HIT_DXY <= dx <= HIT_DXY):
        return False
    if not (-HIT_DXY <= dy <= HIT_DXY):
        return False
    if not (-HIT_DZ <= dz <= HIT_DZ):
        return False
    if mem[a3 + 0x1A] in (4, 2, 0xB):
        return False
    if mem[slot + 0x58] == PROX_SKIP:
        return False
    return metric16(abs(dx), abs(dy)) < METRIC_MAX


# $160D4 inline: plant the retarget block on a live slot.
def retarget_slot(mem, slot, e):
    if s16(mem, slot + 0x6C) == -1:
        put16(mem, slot + 0x6C, 0x96)
    mem[slot + 0x1A] = 0x24
    mem[slot + 0x56] = (mem[slot + 0x56] + 0x14) & 0xFF
    mem[slot + 0x1A] = 0x23
    nearest(mem, slot)
    put32(mem, slot + 0x68, 0x70000)


# $1BC88 velocity impulse: the $24AD6 byte at the slot
# word, shifted up, quadrupled on a class mismatch.
def step_mag(mem, e, base, d3, d2):
    w = abs(wrap16(u16(mem, base)))
    mag = s8(mem, e["ad6t"] + w) << 12
    if d3 != d2:
        mag = (mag * 4) & 0xFFFFFFFF
    return mag


# $1BC88 kill tail: diesound plus the sub-2 plant for a
# player candidate, grant plus latched mode 2 plus the
# sub-2 plant for a stranger.
def kill_tail(mem, slot, e, a3, d2):
    if wrap16(s16(mem, e["g694"]) - s16(mem, a3 + 0x14)) < 0:
        return
    if mem[slot + 0x36] == 0:
        return
    if d2 == 0:
        grant(mem, e)
        mem[a3 + 0x18] = 2
        rspawn2(mem, a3, e)
    else:
        diesfx(mem, e)
        rspawn2(mem, a3, e)


# $1BC88: proximity slot swap. Returns found flag; publishes,
# swaps, velocity exchange, retarget/sfx/kill calls.
def bc88(mem, slot, e):
    cnt = u16(mem, e["cnt"])
    d6n = 4 if cnt in (1, 3, 5) else 2
    g684 = u32(mem, e["g684"])
    g688 = u32(mem, e["g688"])
    g68c = u32(mem, e["g68C"])
    found = 0
    for i in range(d6n):
        a3 = u32(mem, e["ac6t"] + i * 4)
        if a3 == slot:
            continue
        if not hit_found(mem, slot, e, a3):
            continue
        found = 1
        d3 = 1 if slot in (e["base0"], e["base0"] + 0xE2) else 0
        d2 = 1 if a3 in (e["base0"], e["base0"] + 0xE2) else 0
        put32(mem, slot + 0x0C, g684)
        put32(mem, slot + 0x10, g688)
        put32(mem, slot + 0x14, g68c)
        t0 = u32(mem, slot)
        t4 = u32(mem, slot + 0x04)
        put32(mem, slot, u32(mem, a3))
        put32(mem, slot + 0x04, u32(mem, a3 + 0x04))
        put32(mem, a3, t0)
        put32(mem, a3 + 0x04, t4)
        # Both halves compare slot against candidate: above
        # takes the negated impulse, otherwise the plain
        # table impulse.
        for woff, coff in ((0, 0x0C), (4, 0x10)):
            mag = step_mag(mem, e, slot + woff, d3, d2)
            if wrap(u32(mem, slot + coff)) > wrap(u32(mem, a3 + coff)):
                d = wrap(0 - mag)
            else:
                d = mag
            put32(mem, slot + woff, (u32(mem, slot + woff) - d) & 0xFFFFFFFF)
        for woff, coff in ((0, 0x0C), (4, 0x10)):
            mag = step_mag(mem, e, a3 + woff, d3, d2)
            if wrap(u32(mem, slot + coff)) > wrap(u32(mem, a3 + coff)):
                d = wrap(0 - mag)
            else:
                d = mag
            put32(mem, a3 + woff, (u32(mem, a3 + woff) + d) & 0xFFFFFFFF)
        if d3 == 0:
            retarget_slot(mem, slot, e)
        if d2 == 0:
            retarget_slot(mem, a3, e)
        sfx(mem, e, 0x32 if d3 == 0 or d2 == 0 else 0x37)
        kill_tail(mem, slot, e, a3, d2)
    return found


def show_mem(mem, e, slot, label):
    print(
        f"    /* {label}: +0={u32(mem, slot):08x} +4={u32(mem, slot + 4):08x} +C={u32(mem, slot + 0x0C):08x} +10={u32(mem, slot + 0x10):08x} +14={u32(mem, slot + 0x14):08x} */"
    )


def b0():
    # B0: miss, candidate far. Nothing written, returns 0.
    print("    /* B0: bc88 miss */")
    mem, e = fresh()
    poke_ad6(mem, e)
    put16(mem, e["cnt"], 0)
    put32(mem, e["ac6t"], R2B)
    put32(mem, e["ac6t"] + 4, R2B + 0x7C)
    mem[R2B + 0x18] = 1
    put32(mem, R2B + 0x0C, 0x01000000)
    put32(mem, R2B + 0x10, 0x01000000)
    put32(mem, R2B + 0x14, 0x01000000)
    put16(mem, e["g690"], 0)
    put16(mem, e["g692"], 0)
    put16(mem, e["g694"], 0)
    mem[e["latch"]] = 0xFF
    got = bc88(mem, SLOT, e)
    assert got == 0, got
    ck("b0 ret", "bc88(mem, SLOT, &t) == 0")
    ck("b0 latch", "mem[LATCH] == 0xFF")
    ck("b0 slot", "get32(mem, SLOT) == 0")


def b1():
    # B1: hit, both players. Publish, swap, velocity, sfx 0x37.
    print("    /* B1: bc88 player hit */")
    mem, e = fresh()
    poke_ad6(mem, e)
    put16(mem, e["cnt"], 0)
    put32(mem, e["ac6t"], BASE0)
    put32(mem, e["ac6t"] + 4, BASE0 + 0xE2)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put16(mem, e["g690"], 0x10)
    put16(mem, e["g692"], 0x20)
    put16(mem, e["g694"], 0x30)
    put32(mem, BASE0, 0x0005)
    put32(mem, BASE0 + 4, 0x0006)
    mem[BASE0 + 0x58] = 0
    mem[BASE0 + 0x36] = 0
    mem[BASE0 + 0xE2 + 0x18] = 1
    put32(mem, BASE0 + 0xE2 + 0x0C, 0x00100000)
    put32(mem, BASE0 + 0xE2 + 0x10, 0x00200000)
    put32(mem, BASE0 + 0xE2 + 0x14, 0x00300000)
    mem[BASE0 + 0xE2 + 0x1A] = 0
    put32(mem, BASE0 + 0xE2, 0x0007)
    put32(mem, BASE0 + 0xE2 + 4, 0x0008)
    mem[e["latch"]] = 0xFF
    got = bc88(mem, BASE0, e)
    assert got == 1, got
    show_mem(mem, e, BASE0, "B1 slot")
    show_mem(mem, e, BASE0 + 0xE2, "B1 cand")
    ck("b1 ret", "bc88(mem, BASE0, &t) == 1")
    ck("b1 latch", "mem[LATCH] == 0x37")
    ck("b1 calm", "get32(mem, BASE0 + 0x68) == 0 && " + "mem[BASE0 + 0x1A] == 0")
    ck(
        "b1 pub",
        "get32(mem, BASE0 + 0x0C) == 0x00300000u && "
        + "get32(mem, BASE0 + 0x10) == 0x00400000u && "
        + "get32(mem, BASE0 + 0x14) == 0x00500000u",
    )
    ck(
        "b1 swap",
        "get32(mem, BASE0) == 0x00008007u && " + "get32(mem, BASE0 + 4) == 0x00008008u",
    )
    ck(
        "b1 vel",
        "get32(mem, BASE0 + 0xE2) == 0xFFFF8005u && "
        + "get32(mem, BASE0 + 0xE2 + 4) == 0xFFFF8006u",
    )


def b2():
    # B2: hit, slot retargets. Publish, swap, velocity,
    # nearest plant, sfx 0x32.
    print("    /* B2: bc88 retarget hit */")
    mem, e = fresh()
    poke_ad6(mem, e)
    put16(mem, e["cnt"], 0)
    put32(mem, e["ac6t"], BASE0)
    put32(mem, e["ac6t"] + 4, R2B + 0x7C)
    put16(mem, e["g690"], 0x10)
    put16(mem, e["g692"], 0x20)
    put16(mem, e["g694"], 0x30)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, SLOT, 0x0005)
    put32(mem, SLOT + 4, 0x0006)
    mem[SLOT + 0x58] = 0
    mem[SLOT + 0x36] = 0
    mem[SLOT + 0x6C] = 0xFF
    mem[SLOT + 0x6C + 1] = 0xFF
    tab = 0x0600
    put32(mem, SLOT + 0x72, tab)
    mem[tab] = 0
    mem[tab + 1] = 0
    mem[tab + 6] = 20
    mem[tab + 7] = 20
    mem[tab + 12] = 0xFF
    mem[BASE0 + 0x18] = 1
    put32(mem, BASE0 + 0x0C, 0x00100000)
    put32(mem, BASE0 + 0x10, 0x00200000)
    put32(mem, BASE0 + 0x14, 0x00300000)
    mem[BASE0 + 0x1A] = 0
    put32(mem, BASE0, 0x0007)
    put32(mem, BASE0 + 4, 0x0008)
    mem[e["latch"]] = 0xFF
    got = bc88(mem, SLOT, e)
    assert got == 1, got
    show_mem(mem, e, SLOT, "B2 slot")
    show_mem(mem, e, BASE0, "B2 cand")
    ck("b2 ret", "bc88(mem, SLOT, &t) == 1")
    ck("b2 latch", "mem[LATCH] == 0x32")
    ck(
        "b2 retarget",
        "get32(mem, SLOT + 0x68) == 0x70000u && "
        + "get32(mem, SLOT + 0x6E) == 0x0600u && "
        + "mem[SLOT + 0x1A] == 0x23 && "
        + "get16(mem, SLOT + 0x6C) == 0x96u && "
        + "mem[SLOT + 0x56] == 0x14",
    )
    ck(
        "b2 pub",
        "get32(mem, SLOT + 0x0C) == 0x00300000u && "
        + "get32(mem, SLOT + 0x10) == 0x00400000u && "
        + "get32(mem, SLOT + 0x14) == 0x00500000u",
    )
    ck(
        "b2 swap",
        "get32(mem, SLOT) == 0x00020007u && " + "get32(mem, SLOT + 4) == 0x00020008u",
    )
    ck(
        "b2 vel",
        "get32(mem, BASE0) == 0xFFFE0005u && " + "get32(mem, BASE0 + 4) == 0xFFFE0006u",
    )


def b3():
    # B3: hit, candidate player, tail runs the death
    # jingle and the sub-2 plant. Latch ends at 0x38.
    print("    /* B3: bc88 player-candidate tail */")
    mem, e = fresh()
    poke_ad6(mem, e)
    put16(mem, e["cnt"], 1)
    put32(mem, e["ac6t"], BASE0)
    put32(mem, e["ac6t"] + 4, R2B + 0x7C)
    put16(mem, e["g690"], 0x10)
    put16(mem, e["g692"], 0x20)
    put16(mem, e["g694"], 0x30)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, SLOT, 0x0005)
    put32(mem, SLOT + 4, 0x0006)
    mem[SLOT + 0x58] = 0
    mem[SLOT + 0x36] = 1
    mem[SLOT + 0x6C] = 0xFF
    mem[SLOT + 0x6C + 1] = 0xFF
    tab = 0x0600
    put32(mem, SLOT + 0x72, tab)
    mem[tab] = 0
    mem[tab + 1] = 0
    mem[tab + 6] = 20
    mem[tab + 7] = 20
    mem[tab + 12] = 0xFF
    mem[BASE0 + 0x18] = 1
    put32(mem, BASE0 + 0x0C, 0x00100000)
    put32(mem, BASE0 + 0x10, 0x00200000)
    put32(mem, BASE0 + 0x14, 0x00300000)
    mem[BASE0 + 0x1A] = 0
    put32(mem, BASE0, 0x0007)
    put32(mem, BASE0 + 4, 0x0008)
    mem[e["disq"]] = 0
    mem[e["latch"]] = 0xFF
    got = bc88(mem, SLOT, e)
    assert got == 1, got
    show_mem(mem, e, SLOT, "B3 slot")
    show_mem(mem, e, BASE0, "B3 cand")
    ck("b3 ret", "bc88(mem, SLOT, &t) == 1")
    ck("b3 latch", "mem[LATCH] == 0x38")
    ck(
        "b3 vel",
        "get32(mem, SLOT) == 0x00020007u && " + "get32(mem, SLOT + 4) == 0x00020008u",
    )
    ck(
        "b3 cand",
        "get32(mem, BASE0) == 0 && "
        + "get32(mem, BASE0 + 4) == 0 && "
        + "mem[BASE0 + 0x18] == 1 && "
        + "mem[BASE0 + 0x1A] == 2 && "
        + "mem[BASE0 + 0x56] == 2 && "
        + "get32(mem, BASE0 + 0x5A) == 0x15C0u && "
        + "mem[BASE0 + 0x5F] == 0 && mem[BASE0 + 0x60] == 2",
    )


def b4():
    # B4: hit, candidate stranger, tail grants, latches
    # mode 2, and plants sub-2. Latch ends at 0x38.
    print("    /* B4: bc88 stranger-candidate tail */")
    mem, e = fresh()
    poke_ad6(mem, e)
    put16(mem, e["cnt"], 1)
    put32(mem, e["ac6t"], R2B)
    put32(mem, e["ac6t"] + 4, R2B + 0x7C)
    put16(mem, e["g690"], 0x10)
    put16(mem, e["g692"], 0x20)
    put16(mem, e["g694"], 0x30)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, BASE0, 0x0005)
    put32(mem, BASE0 + 4, 0x0006)
    mem[BASE0 + 0x58] = 0
    mem[BASE0 + 0x36] = 1
    mem[BASE0 + 0x18] = 1
    mem[BASE0 + 0x19] = 5
    put32(mem, BASE0 + 0xBC, 0)
    mem[R2B + 0x18] = 1
    put32(mem, R2B + 0x0C, 0x00100000)
    put32(mem, R2B + 0x10, 0x00200000)
    put32(mem, R2B + 0x14, 0x00300000)
    mem[R2B + 0x1A] = 0
    mem[R2B + 0x6C] = 0xFF
    mem[R2B + 0x6C + 1] = 0xFF
    tab = 0x0600
    put32(mem, R2B + 0x72, tab)
    mem[tab] = 0
    mem[tab + 1] = 0
    mem[tab + 6] = 20
    mem[tab + 7] = 20
    mem[tab + 12] = 0xFF
    put32(mem, R2B, 0x0007)
    put32(mem, R2B + 4, 0x0008)
    mem[e["disq"]] = 0
    mem[e["latch"]] = 0xFF
    put16(mem, e["cnt396"], 1)
    mem[e["cnt39c"]] = 0
    put16(mem, e["t2tab"] + 6, 1000)
    put32(mem, e["t3tab"] + 12, 0x0002233A)
    got = bc88(mem, BASE0, e)
    assert got == 1, got
    show_mem(mem, e, BASE0, "B4 slot")
    show_mem(mem, e, R2B, "B4 cand")
    ck("b4 ret", "bc88(mem, BASE0, &t) == 1")
    ck("b4 latch", "mem[LATCH] == 0x38")
    ck(
        "b4 vel",
        "get32(mem, BASE0) == 0x00020007u && " + "get32(mem, BASE0 + 4) == 0x00020008u",
    )
    ck(
        "b4 grant",
        "get32(mem, BASE0 + 0xBC) == 1000u && "
        + "mem[CNT39C] == 0x20 && "
        + "get32(mem, BASE0 + 0xD4) == 0x0002233Au && "
        + "mem[BASE0 + 0xD8] == 1",
    )
    ck(
        "b4 cand",
        "get32(mem, R2B) == 0 && "
        + "get32(mem, R2B + 4) == 0 && "
        + "mem[R2B + 0x18] == 2 && "
        + "mem[R2B + 0x1A] == 2 && "
        + "mem[R2B + 0x56] == 2 && "
        + "get32(mem, R2B + 0x5A) == 0x15C0u && "
        + "get32(mem, R2B + 0x68) == 0x70000u && "
        + "get32(mem, R2B + 0x6E) == 0x0600u && "
        + "get16(mem, R2B + 0x6C) == 0x96u",
    )


def b5():
    # B5: hit where the slot velocity is below the
    # candidate, so both halves take the plain impulse.
    print("    /* B5: bc88 keep-velocity */")
    mem, e = fresh()
    poke_ad6(mem, e)
    put16(mem, e["cnt"], 0)
    put32(mem, e["ac6t"], BASE0)
    put32(mem, e["ac6t"] + 4, BASE0 + 0xE2)
    put32(mem, e["g684"], 0x00000005)
    put32(mem, e["g688"], 0x00000006)
    put32(mem, e["g68C"], 0x00000007)
    put16(mem, e["g690"], 0x10)
    put16(mem, e["g692"], 0x20)
    put16(mem, e["g694"], 0x30)
    put32(mem, BASE0, 0x0005)
    put32(mem, BASE0 + 4, 0x0006)
    mem[BASE0 + 0x58] = 0
    mem[BASE0 + 0x36] = 0
    mem[BASE0 + 0xE2 + 0x18] = 1
    put32(mem, BASE0 + 0xE2 + 0x0C, 0x00100000)
    put32(mem, BASE0 + 0xE2 + 0x10, 0x00200000)
    put32(mem, BASE0 + 0xE2 + 0x14, 0x00300000)
    mem[BASE0 + 0xE2 + 0x1A] = 0
    put32(mem, BASE0 + 0xE2, 0x0007)
    put32(mem, BASE0 + 0xE2 + 4, 0x0008)
    mem[e["latch"]] = 0xFF
    got = bc88(mem, BASE0, e)
    assert got == 1, got
    show_mem(mem, e, BASE0, "B5 slot")
    show_mem(mem, e, BASE0 + 0xE2, "B5 cand")
    ck("b5 ret", "bc88(mem, BASE0, &t) == 1")
    ck("b5 latch", "mem[LATCH] == 0x37")
    ck(
        "b5 keep",
        "get32(mem, BASE0) == 0xFFFF8007u && "
        + "get32(mem, BASE0 + 4) == 0xFFFF8008u && "
        + "get32(mem, BASE0 + 0xE2) == 0x8005u && "
        + "get32(mem, BASE0 + 0xE2 + 4) == 0x8006u",
    )


def v_bc88():
    b0()
    b1()
    b2()
    b3()
    b4()
    b5()


def s32(mem, a):
    return wrap(u32(mem, a))


# $1CD00 negate arm: negate the position, publish the
# velocity globals.
def cd00_negate(mem, slot, e):
    put32(mem, slot, wrap(0 - s32(mem, slot)) & 0xFFFFFFFF)
    put32(mem, slot + 4, wrap(0 - s32(mem, slot + 4)) & 0xFFFFFFFF)
    put32(mem, slot + 8, wrap(0 - s32(mem, slot + 8)) & 0xFFFFFFFF)
    put32(mem, slot + 0x0C, u32(mem, e["g684"]))
    put32(mem, slot + 0x10, u32(mem, e["g688"]))
    put32(mem, slot + 0x14, u32(mem, e["g68C"]))


# $1CD00 project arm: publish, fold the delta in, apply it.
# proj is the (word, x1, y1, z1) factor bundle.
def cd00_project(mem, slot, e, a0, proj):
    word, _x1, _y1, _z1 = proj
    put32(mem, slot + 0x0C, u32(mem, e["g684"]))
    put32(mem, slot + 0x10, u32(mem, e["g688"]))
    put32(mem, slot + 0x14, u32(mem, e["g68C"]))
    # muls.w reads the low word of the shift.
    v0 = wrap16((wrap(s32(mem, slot)) >> 7) & 0xFFFF)
    v1 = wrap16((wrap(s32(mem, slot + 4)) >> 7) & 0xFFFF)
    v2 = wrap16((wrap(s32(mem, slot + 8)) >> 7) & 0xFFFF)
    s = wrap(v0 * word + v1 * s16(mem, a0 + 2) + v2 * s16(mem, a0 + 4))
    s = wrap(s >> 8) & 0xFFFF
    if s >= SIGN16:
        s -= 0x10000
    put32(mem, slot, (u32(mem, slot) - wrap(word * s)) & 0xFFFFFFFF)
    put32(
        mem,
        slot + 4,
        (u32(mem, slot + 4) - wrap(s16(mem, a0 + 2) * s)) & 0xFFFFFFFF,
    )
    put32(
        mem,
        slot + 8,
        (u32(mem, slot + 8) - wrap(s16(mem, a0 + 4) * s)) & 0xFFFFFFFF,
    )


# $1CD00 kill arm: the death jingle, then clear plus the
# grant loop for a stranger slot.
def cd00_kill(mem, slot, e):
    diesfx(mem, e)
    sfx(mem, e, 0x46)
    if slot == e["base0"] or slot == e["base0"] + 0xE2:
        mem[slot + 0x57] = 0x64
        d29_setup(mem, slot, e)
        d29_setup4(mem, slot, e)
        return 1
    # $15BD0 with clear and grant: the live
    # slot is cleared, not the $400684 cell.
    mem[slot + 0x18] = 0
    unqueue(mem, e["qtab"], e["t1tab"], mem[slot + 0x19])
    grant(mem, e)
    return 1


# $1CD00: plane projection over the $24C5E entry table.
# Returns 0 or 1. args: slot, rec, flag byte.
# Table record (16 bytes): word, word, word, pad*2,
# bound bytes +6..+0xB, sub bytes +0xC/+0xD/+0xE.
# Only the no-killspawn branches are modeled; the
# $1CF40 kill/spawn-4 branch is hand-traced in the C
# test straight from the disassembly.
def cd00(mem, slot, rec, flag, e):
    if (flag & 0xFF) == NONE_B:
        return 0
    s11 = wrap16(s16(mem, rec + 0x0C) + 8)
    s12 = wrap16(s16(mem, rec + 0x10) + 8)
    x1 = wrap16(s11 - s16(mem, e["g690"]))
    y1 = wrap16(s12 - s16(mem, e["g692"]))
    z1 = wrap16(s16(mem, rec + 0x14) - s16(mem, e["g694"]))
    x2 = wrap16(s11 - s16(mem, e["g684"]))
    y2 = wrap16(s12 - s16(mem, e["g688"]))
    z2 = wrap16(s16(mem, rec + 0x14) - s16(mem, e["g68C"]))
    a0 = u32(mem, e["c5et"] + (flag & 0xFF) * 4)
    while True:
        # The word is signed: muls.w and ble both read it so.
        word = s16(mem, a0)
        e6 = 0
        if EXTENT_LO < word <= EXTENT_HI:
            word = wrap16(word - 0x1000)
            e6 = 1
        in1 = (
            s8(mem, a0 + 6) <= x1 <= s8(mem, a0 + 7)
            and s8(mem, a0 + 8) <= y1 <= s8(mem, a0 + 9)
            and s8(mem, a0 + 0xA) <= z1 <= s8(mem, a0 + 0xB)
        )
        in2 = (
            s8(mem, a0 + 6) <= x2 <= s8(mem, a0 + 7)
            and s8(mem, a0 + 8) <= y2 <= s8(mem, a0 + 9)
            and s8(mem, a0 + 0xA) <= z2 <= s8(mem, a0 + 0xB)
        )
        if in1 or in2:
            d5 = (
                s16(mem, a0 + 4) * wrap16(z1 - s8(mem, a0 + 0xE))
                + s16(mem, a0 + 2) * wrap16(y1 - s8(mem, a0 + 0xD))
                + word * wrap16(x1 - s8(mem, a0 + 0xC))
            )
            d6 = (
                s16(mem, a0 + 4) * wrap16(z2 - s8(mem, a0 + 0xE))
                + s16(mem, a0 + 2) * wrap16(y2 - s8(mem, a0 + 0xD))
                + word * wrap16(x2 - s8(mem, a0 + 0xC))
            )
            d5 = wrap(d5)
            d6 = wrap(d6)
            a5 = abs(d5)
            a6 = abs(d6)
            if a5 < DOT_MIN or a6 < DOT_MIN or ((d5 ^ d6) & SIGN32) != 0:
                if a6 >= DOT_MIN:
                    cd00_project(mem, slot, e, a0, (word, x1, y1, z1))
                elif mem[slot + 0x36] != MODE_KILL:
                    cd00_negate(mem, slot, e)
                    return 0
                else:
                    d = abs(wrap(s32(mem, slot + 0x14) - s32(mem, slot + 0x2A)))
                    if d <= KILL_D:
                        cd00_negate(mem, slot, e)
                        return 0
                    return cd00_kill(mem, slot, e)
        a0 += 0x10
        if e6 != 0:
            return 0


def unqueue(mem, q, t1, mode):
    e = q
    while True:
        if mem[e] == NONE_B or e >= q + 0x1F:
            return 0
        ent = u32(mem, t1 + s8(mem, e) * 4)
        if mem[ent] == UNQUEUE_BANK and mem[ent + 1] == mode:
            break
        e += 1
    mem[ent] = 0
    a3 = e + 1
    while mem[a3] != NONE_B and a3 < q + 0x1F:
        a3 += 1
    a3 -= 1
    while e < a3:
        mem[e] = mem[e + 1]
        e += 1
    mem[e] = 0xFF
    return 1


def f0():
    # F0: flag -1 exits at once.
    print("    /* F0: cd00 flag -1 */")
    mem, e = fresh()
    got = cd00(mem, SLOT, R2B, 0xFF, e)
    assert got == 0, got
    ck("f0 ret", "cd00(mem, SLOT, R2B, 0xFF, &t) == 0")
    ck("f0 slot", "get32(mem, SLOT) == 0")


def f1():
    # F1: bounds miss on both entries, returns 0.
    print("    /* F1: cd00 bound miss */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 16),
        (7, 24),
        (8, 16),
        (9, 24),
        (0xA, 16),
        (0xB, 24),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, tab + 0x10, 0x900)
    put16(mem, tab + 0x12, 0x100)
    put16(mem, tab + 0x14, 0x100)
    for o, v in (
        (0x16, 16),
        (0x17, 24),
        (0x18, 16),
        (0x19, 24),
        (0x1A, 16),
        (0x1B, 24),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 0, got
    ck("f1 ret", "cd00(mem, SLOT, R2B, 0, &t) == 0")
    ck("f1 slot", "get32(mem, SLOT) == 0")


def f2():
    # F2: match, negate and publish, returns 0.
    print("    /* F2: cd00 negate */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, SLOT, 0x00000005)
    put32(mem, SLOT + 4, 0x00000006)
    put32(mem, SLOT + 8, 0x00000007)
    mem[SLOT + 0x36] = 0
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 0, got
    print(
        f"    /* F2 slot: +0={u32(mem, SLOT):08x} +4={u32(mem, SLOT + 4):08x} +8={u32(mem, SLOT + 8):08x} */"
    )
    ck("f2 ret", "cd00(mem, SLOT, R2B, 0, &t) == 0")
    ck(
        "f2 neg",
        "get32(mem, SLOT) == 0xFFFFFFFB && "
        + "get32(mem, SLOT + 4) == 0xFFFFFFFA && "
        + "get32(mem, SLOT + 8) == 0xFFFFFFF9",
    )
    ck(
        "f2 pub",
        "get32(mem, SLOT + 0x0C) == 0x00300000u && "
        + "get32(mem, SLOT + 0x10) == 0x00400000u && "
        + "get32(mem, SLOT + 0x14) == 0x00500000u",
    )


def f3():
    # F3: match, project path, loop ends on the next entry.
    print("    /* F3: cd00 project */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, tab + 0x10, 0x900)
    for o, v in ((0x16, 16), (0x17, 24)):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x01000000)
    put32(mem, SLOT, 0x00100000)
    put32(mem, SLOT + 4, 0x00200000)
    put32(mem, SLOT + 8, 0x00300000)
    mem[SLOT + 0x36] = 0
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 0, got
    print(
        f"    /* F3 slot: +0={u32(mem, SLOT):08x} +4={u32(mem, SLOT + 4):08x} +8={u32(mem, SLOT + 8):08x} +C={u32(mem, SLOT + 0x0C):08x} */"
    )
    ck("f3 ret", "cd00(mem, SLOT, R2B, 0, &t) == 0")
    ck(
        "f3 pub",
        "get32(mem, SLOT + 0x0C) == 0x01000000u && "
        + "get32(mem, SLOT + 0x10) == 0 && "
        + "get32(mem, SLOT + 0x14) == 0",
    )
    ck(
        "f3 proj",
        "get32(mem, SLOT) == 0x00500000u && "
        + "get32(mem, SLOT + 4) == 0x00600000u && "
        + "get32(mem, SLOT + 8) == 0x00700000u",
    )


def f4():
    # F4: match, small $1216A delta folds to negate.
    # High words carry the set-2 values, so the G68x
    # longs hold 8 in the high word.
    print("    /* F4: cd00 delta fold */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x00080000)
    put32(mem, e["g688"], 0x00080000)
    put32(mem, e["g68C"], 0x00000000)
    put32(mem, SLOT, 0x00000005)
    put32(mem, SLOT + 4, 0x00000006)
    put32(mem, SLOT + 8, 0x00000007)
    put32(mem, SLOT + 0x14, 0x00000100)
    put32(mem, SLOT + 0x2A, 0x00000000)
    mem[SLOT + 0x36] = 2
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 0, got
    ck("f4 ret", "cd00(mem, SLOT, R2B, 0, &t) == 0")
    ck("f4 neg", "get32(mem, SLOT) == 0xFFFFFFFB")
    ck("f4 pub", "get32(mem, SLOT + 0x0C) == 0x00080000u")


def f4b():
    # F4b: project then killspawn on the next entry.
    print("    /* F4b: cd00 project to kill */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, SLOT, 0x00000005)
    put32(mem, SLOT + 4, 0x00000006)
    put32(mem, SLOT + 8, 0x00000007)
    put32(mem, SLOT + 0x14, 0x00300000)
    put32(mem, SLOT + 0x2A, 0x00000000)
    mem[SLOT + 0x36] = 2
    mem[e["disq"]] = 0
    mem[e["latch"]] = 0xFF
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    mem[e["qtab"]] = 0xFF
    put16(mem, e["cnt396"], 0)
    put16(mem, e["cnt"], 5)
    mem[SLOT + 0x19] = 0
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 1, got
    ck("f4b ret", "cd00(mem, SLOT, R2B, 0, &t) == 1")
    ck("f4b latch", "mem[LATCH] == 0x46")
    ck("f4b clear", "mem[SLOT + 0x18] == 0")


def f5():
    # F5: killspawn with an empty queue and no grant records.
    print("    /* F5: cd00 killspawn quiet */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, SLOT, 0x00000005)
    put32(mem, SLOT + 4, 0x00000006)
    put32(mem, SLOT + 8, 0x00000007)
    put32(mem, SLOT + 0x14, 0x00300000)
    put32(mem, SLOT + 0x2A, 0x00000000)
    mem[SLOT + 0x36] = 2
    mem[e["disq"]] = 0
    mem[e["latch"]] = 0xFF
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    mem[e["qtab"]] = 0xFF
    put16(mem, e["cnt396"], 0)
    put16(mem, e["cnt"], 5)
    mem[SLOT + 0x19] = 0
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 1, got
    ck("f5 ret", "cd00(mem, SLOT, R2B, 0, &t) == 1")
    ck("f5 latch", "mem[LATCH] == 0x46")
    ck("f5 clear", "mem[SLOT + 0x18] == 0")
    ck("f5 queue", "mem[QTAB] == 0xFF")


def f5b():
    # F5b: killspawn with a queue splice.
    print("    /* F5b: cd00 unqueue splice */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, SLOT, 0x00000005)
    put32(mem, SLOT + 4, 0x00000006)
    put32(mem, SLOT + 8, 0x00000007)
    put32(mem, SLOT + 0x14, 0x00300000)
    put32(mem, SLOT + 0x2A, 0x00000000)
    mem[SLOT + 0x36] = 2
    mem[e["disq"]] = 0
    mem[e["latch"]] = 0xFF
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    mem[e["qtab"]] = 5
    mem[e["qtab"] + 1] = 0xFF
    put32(mem, e["t1tab"] + 20, 0x0700)
    mem[0x0700] = 2
    mem[0x0701] = 20
    put16(mem, e["cnt396"], 0)
    put16(mem, e["cnt"], 5)
    mem[SLOT + 0x19] = 20
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 1, got
    ck("f5b ret", "cd00(mem, SLOT, R2B, 0, &t) == 1")
    ck("f5b splice", "mem[QTAB] == 0xFF && mem[0x0700] == 0")
    ck("f5b latch", "mem[LATCH] == 0x46")


def f5c():
    # F5c: killspawn with one grant award.
    print("    /* F5c: cd00 grant award */")
    mem, e = fresh()
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x00300000)
    put32(mem, e["g688"], 0x00400000)
    put32(mem, e["g68C"], 0x00500000)
    put32(mem, SLOT, 0x00000005)
    put32(mem, SLOT + 4, 0x00000006)
    put32(mem, SLOT + 8, 0x00000007)
    put32(mem, SLOT + 0x14, 0x00300000)
    put32(mem, SLOT + 0x2A, 0x00000000)
    mem[SLOT + 0x36] = 2
    mem[e["disq"]] = 0
    mem[e["latch"]] = 0xFF
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    mem[e["qtab"]] = 0xFF
    put16(mem, e["cnt396"], 1)
    mem[e["base0"] + 0x18] = 1
    mem[e["base0"] + 0x19] = 5
    put32(mem, e["base0"] + 0xBC, 0)
    mem[e["cnt39c"]] = 0
    put16(mem, e["t2tab"] + 6, 1000)
    put32(mem, e["t3tab"] + 12, 0x0002233A)
    put16(mem, e["cnt"], 5)
    mem[SLOT + 0x19] = 0
    got = cd00(mem, SLOT, R2B, 0, e)
    assert got == 1, got
    ck("f5c ret", "cd00(mem, SLOT, R2B, 0, &t) == 1")
    ck(
        "f5c award",
        "get32(mem, BASE0 + 0xBC) == 1000u && "
        + "mem[CNT39C] == 0x20 && "
        + "get32(mem, BASE0 + 0xD4) == 0x0002233Au && "
        + "mem[BASE0 + 0x70] == 0 && mem[BASE0 + 0x68] == 0 && "
        + "mem[BASE0 + 0x69] == 0xFF && mem[BASE0 + 0xD8] == 1",
    )


def f6():
    # F6: kill gate takes the player spawn-4 plant.
    print("    /* F6: cd00 player spawn-4 */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    put32(mem, e["c5et"], 0x0600)
    tab = 0x0600
    put16(mem, tab, 0x100)
    put16(mem, tab + 2, 0x100)
    put16(mem, tab + 4, 0x100)
    for o, v in (
        (6, 0xF8),
        (7, 8),
        (8, 0xF8),
        (9, 8),
        (0xA, 0xF8),
        (0xB, 8),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[tab + o] = v
    put16(mem, e["g690"], 8)
    put16(mem, e["g692"], 8)
    put16(mem, e["g694"], 0)
    put32(mem, e["g684"], 0x00080000)
    put32(mem, e["g688"], 0x00080000)
    put32(mem, e["g68C"], 0x00000000)
    put32(mem, BASE0, 0x00000005)
    put32(mem, BASE0 + 4, 0x00000006)
    put32(mem, BASE0 + 8, 0x00000007)
    put32(mem, BASE0 + 0x14, 0x00300000)
    put32(mem, BASE0 + 0x2A, 0x00000000)
    mem[BASE0 + 0x36] = 2
    mem[BASE0 + 0x18] = 1
    mem[e["disq"]] = 0
    mem[e["latch"]] = 0xFF
    put32(mem, R2B + 0x0C, 0)
    put32(mem, R2B + 0x10, 0)
    put32(mem, R2B + 0x14, 0)
    put16(mem, e["cnt"], 5)
    got = cd00(mem, BASE0, R2B, 0, e)
    assert got == 1, got
    show_d29(mem, BASE0, e, "F6 slot")
    ck("f6 ret", "cd00(mem, BASE0, R2B, 0, &t) == 1")
    ck(
        "f6 spawn",
        "mem[BASE0 + 0x57] == 0x64 && mem[BASE0 + 0x1A] == 4 && get16(mem, BASE0 + 0xD2) == 1u",
    )
    ck("f6 latch", "mem[LATCH] == 0x3D")
    ck(
        "f6 setup",
        f"get32(mem, BASE0 + 0x0C) == 0x{u32(mem, BASE0 + 0x0C):08X}u && get32(mem, BASE0 + 0x10) == 0x{u32(mem, BASE0 + 0x10):08X}u && get32(mem, BASE0 + 0x14) == 0 && mem[BASE0 + 0x18] == 1 && mem[BASE0 + 0x36] == 0",
    )
    ck(
        "f6 vel",
        "get32(mem, BASE0) == 0 && get32(mem, BASE0 + 4) == 0 && get32(mem, BASE0 + 8) == 0",
    )
    ck("f6 scroll", f"get32(mem, BASE0 + 0x1E) == 0x{u32(mem, BASE0 + 0x1E):08X}u")


def v_cd00():
    f0()
    f1()
    f2()
    f3()
    f4()
    f4b()
    f5()
    f5b()
    f5c()
    f6()


S29_L3 = 3
S29_NONE = -1
TAB1881 = 0x1900
EN760 = 0x1D40
G697 = 0x1D42
G699 = 0x1D43
TAB175C = 0x1B40
EEF8 = 0x1D10
SCR062 = 0x1D34
S29_NIL = 0xFFFFFFFF


def e1881c_fresh():
    mem, e = d29_fresh()
    e.update(
        {
            "en760": EN760,
            "g697": G697,
            "g699": G699,
            "tab1881": TAB1881,
            "n1881": 1,
            "tab175c": TAB175C,
            "n175c": 7,
            "eef8": EEF8,
            "scr062": SCR062,
        }
    )
    return mem, e


def e1881c(mem, slot, e):
    i1 = (u32(mem, e["g684"]) >> 19) & 0xFF
    i2 = (u32(mem, e["g688"]) >> 19) & 0xFF
    found = 0
    if u16(mem, e["cnt"]) != S29_L3 or mem[e["en760"]] == 0:
        return 0
    for i in range(e["n1881"]):
        rec = e["tab1881"] + i * 0x10
        if s16(mem, rec + 2) != S29_NONE:
            continue
        if mem[e["g697"]] != mem[rec + 4] or mem[e["g699"]] != mem[rec + 5]:
            continue
        put32(mem, slot + 0x0C, u32(mem, e["g684"]))
        put32(mem, slot + 0x10, u32(mem, e["g688"]))
        if (
            i1 == mem[rec + 4]
            and i2 == mem[rec + 5]
            and s16(mem, rec + 6) == s16(mem, slot + 0x14)
        ):
            st = u16(mem, e["randst"])
            st, d0 = randb(st, 2)
            st, d1 = randb(st, 2)
            put16(mem, e["randst"], st)
            put32(mem, slot + 8, 0x70000)
            put32(mem, slot + 0x14, (u32(mem, slot + 0x14) + 0xC0000) & 0xFFFFFFFF)
            h0 = wrap(s32(mem, slot)) >> 1
            h1 = wrap(s32(mem, slot + 4)) >> 1
            put32(mem, slot, (wrap((-0x6000 if d0 == 0 else 0x6000) + h0)) & 0xFFFFFFFF)
            put32(
                mem,
                slot + 4,
                (wrap((-0x6000 if d1 == 0 else 0x6000) + h1)) & 0xFFFFFFFF,
            )
            mem[slot + 0x36] = 2
            sfx(mem, e, 0x45)
        else:
            dd = wrap(s16(mem, slot + 0x14) - s16(mem, rec + 6))
            if dd < S29_FOLD:
                put32(mem, slot, (0 - u32(mem, slot)) & 0xFFFFFFFF)
                put32(mem, slot + 4, (0 - u32(mem, slot + 4)) & 0xFFFFFFFF)
        found = 1
    return found


def e0():
    # E0: level gate shut returns 0.
    print("    /* E0: 1881c shut */")
    mem, e = e1881c_fresh()
    got = e1881c(mem, SLOT, e)
    assert got == 0, got
    ck("e0 shut", "e1881c(mem, SLOT, &t) == 0")


def e1():
    # E1: no column match returns 0.
    print("    /* E1: 1881c miss */")
    mem, e = e1881c_fresh()
    put16(mem, e["cnt"], 3)
    mem[e["en760"]] = 1
    got = e1881c(mem, SLOT, e)
    assert got == 0, got
    ck("e1 miss", "e1881c(mem, SLOT, &t) == 0")


def e2():
    # E2: column match with a far height folds.
    print("    /* E2: 1881c fold */")
    mem, e = e1881c_fresh()
    put16(mem, e["cnt"], 3)
    mem[e["en760"]] = 1
    mem[e["g697"]] = 5
    mem[e["g699"]] = 7
    put16(mem, e["tab1881"] + 2, 0xFFFF)
    mem[e["tab1881"] + 4] = 5
    mem[e["tab1881"] + 5] = 7
    put16(mem, e["tab1881"] + 6, 9)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 4, 6)
    put32(mem, SLOT + 0x14, 0x00090000)
    got = e1881c(mem, SLOT, e)
    assert got == 1, got
    ck(
        "e2 fold",
        "get32(mem, SLOT) == 0xFFFFFFFBu && get32(mem, SLOT + 4) == 0xFFFFFFFAu",
    )


def e3():
    # E3: full match plants the response.
    print("    /* E3: 1881c plant */")
    mem, e = e1881c_fresh()
    put16(mem, e["cnt"], 3)
    mem[e["en760"]] = 1
    mem[e["g697"]] = 5
    mem[e["g699"]] = 7
    put32(mem, e["g684"], 0x280000)
    put32(mem, e["g688"], 0x380000)
    put16(mem, e["tab1881"] + 2, 0xFFFF)
    mem[e["tab1881"] + 4] = 5
    mem[e["tab1881"] + 5] = 7
    put16(mem, e["tab1881"] + 6, 9)
    put32(mem, SLOT, 0x00010000)
    put32(mem, SLOT + 4, 0x00020000)
    put32(mem, SLOT + 0x14, 0x00090000)
    put16(mem, e["randst"], 0)
    mem[e["disq"]] = 0
    got = e1881c(mem, SLOT, e)
    assert got == 1, got
    show_d29(mem, SLOT, e, "E3 slot")
    ck(
        "e3 pub",
        f"get32(mem, SLOT + 0x0C) == 0x{u32(mem, SLOT + 0x0C):08X}u && get32(mem, SLOT + 0x10) == 0x{u32(mem, SLOT + 0x10):08X}u",
    )
    ck(
        "e3 vel",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )
    ck("e3 mode", "mem[SLOT + 0x36] == 2 && mem[LATCH] == 0x45")


def v_1881c():
    e0()
    e1()
    e2()
    e3()


def e175c(mem, slot, e):
    if u16(mem, e["cnt"]) not in (2, 5):
        return 0
    gx = wrap16(s16(mem, e["g690"]) - 3)
    gy = wrap16(s16(mem, e["g692"]) - 3)
    stb = 0
    for i in range(e["n175c"]):
        rec = e["tab175c"] + i * 0x42
        if mem[rec + 0x18] == 0:
            continue
        pb = u32(mem, rec + 0x3A)
        q = u32(mem, pb)
        if q == S29_NIL:
            b4, b5, s6, s18 = -2, -2, 12, 12
        else:
            b4 = mem[q + 4] if mem[q + 4] < SIGN8 else mem[q + 4] - 0x100
            b5 = mem[q + 5] if mem[q + 5] < SIGN8 else mem[q + 5] - 0x100
            s6 = mem[q + 6] if mem[q + 6] < SIGN8 else mem[q + 6] - 0x100
            s18 = mem[q + 7] if mem[q + 7] < SIGN8 else mem[q + 7] - 0x100
        s7 = wrap16(b4 + s16(mem, rec + 0x0C))
        d2 = wrap16(s7 + s6)
        s9 = wrap16(b5 + s16(mem, rec + 0x10))
        d3 = wrap16(s9 + s18)
        stb = (s7 + s6) & 0xFF
        hit_x = (s7 <= gx <= d2) or (s7 <= wrap16(gx + 6) <= d2)
        if hit_x:
            hit_y = (s9 <= gy <= d3) or (s9 <= wrap16(gy + 6) <= d3)
            if hit_y:
                mem[slot + 0x5F] = 0
                mem[slot + 0x60] = 4
                put32(mem, slot + 0x5A, e["scr062"])
                mem[slot + 0x1A] = 9
                sfx(mem, e, 0x5E)
                mem[slot + 0x58] = mem[rec + 0x19]
                mem[rec + 0x25] = 0x1C
                return 1
    return stb - 0x100 if stb >= SIGN8 else stb


def h0():
    # H0: level gate shut returns 0.
    print("    /* H0: 175c8 shut */")
    mem, e = e1881c_fresh()
    got = e175c(mem, SLOT, e)
    assert got == 0, got
    ck("h0 shut", "e175c(mem, SLOT, &t) == 0")


def h1():
    # H1: no live record returns 0.
    print("    /* H1: 175c8 dead */")
    mem, e = e1881c_fresh()
    put16(mem, e["cnt"], 2)
    got = e175c(mem, SLOT, e)
    assert got == 0, got
    ck("h1 dead", "e175c(mem, SLOT, &t) == 0")


def h2():
    # H2: live -1 record overlaps the marble window.
    print("    /* H2: 175c8 hit */")
    mem, e = e1881c_fresh()
    put16(mem, e["cnt"], 2)
    mem[e["tab175c"] + 0x18] = 1
    put32(mem, e["tab175c"] + 0x3A, A1P)
    put32(mem, A1P, S29_NIL)
    mem[e["tab175c"] + 0x19] = 0x0B
    mem[e["disq"]] = 0
    got = e175c(mem, SLOT, e)
    assert got == 1, got
    ck("h2 hit", "e175c(mem, SLOT, &t) == 1")
    ck(
        "h2 plant",
        "mem[SLOT + 0x58] == 0x0B && mem[SLOT + 0x1A] == 9 && mem[LATCH] == 0x5E",
    )
    ck("h2 rec", "mem[TAB175C + 0x25] == 0x1C")


def h3():
    # H3: live record outside the window misses.
    print("    /* H3: 175c8 miss */")
    mem, e = e1881c_fresh()
    put16(mem, e["cnt"], 2)
    mem[e["tab175c"] + 0x18] = 1
    put32(mem, e["tab175c"] + 0x3A, A1P)
    put32(mem, A1P, S29_NIL)
    put16(mem, e["tab175c"] + 0x0C, 100)
    got = e175c(mem, SLOT, e)
    want = (98 + 12) & 0xFF
    assert got == want, got
    ck("h3 miss", "e175c(mem, SLOT, &t) == 0x6E")


def v_175c8():
    h0()
    h1()
    h2()
    h3()


def e25e7c(mem, slot, e, mode):
    u6 = u32(mem, slot)
    u3 = u32(mem, slot + 4)
    if u6 >= SIGN32:
        u6 = (0 - u6) & 0xFFFFFFFF
    if u3 >= SIGN32:
        u3 = (0 - u3) & 0xFFFFFFFF
    if u3 < u6:
        t = (u3 >> 3) & 0xFFFF
        m = (u6 + t * 3) & 0xFFFFFFFF
    else:
        t = (u6 >> 3) & 0xFFFF
        m = (u3 + t * 3) & 0xFFFFFFFF
    u1 = (m >> 15) & 0xF
    e0 = s16(mem, e["eef8"] + u1 * 2)
    e1 = s16(mem, e["eef8"] + (u1 + 1) * 2)
    df = wrap16(e1 - e0)
    k = (m >> 12) & 7
    u3 = (e0 + ((df * k) >> 3)) & 0xFFFFFFFF
    m = max(m, S29_MINM)
    dvs = (m >> 8) & 0xFFFF
    if dvs == 0:
        return
    if mode == S29_M2:
        t4 = (u3 * 4) & 0xFFFFFFFF
        i4 = 0 if t4 >= m else (m - t4) & 0xFFFFFFFF
        i7 = i4
    elif mode == S29_M3:
        i7 = 0 if u3 >= m else (m - u3) & 0xFFFFFFFF
        t5 = (u3 + u3 * 4) & 0xFFFFFFFF
        i4 = 0 if t5 >= m else (m - t5) & 0xFFFFFFFF
    elif mode == S29_M4:
        su3 = u3 - 0x100000000 if u3 >= SIGN32 else u3
        i4 = (m + (su3 >> 2)) & 0xFFFFFFFF
        i7 = i4
    else:
        i4 = 0 if u3 >= m else (m - u3) & 0xFFFFFFFF
        i7 = i4
    dvd = (i4 << 6) & 0xFFFFFFFF
    q = dvd // dvs
    s2 = wrap16(dvd & 0xFFFF) if q > S29_QMAX else wrap16(q)
    if mode == S29_M3:
        dvd7 = (i7 << 6) & 0xFFFFFFFF
        q7 = dvd7 // dvs
        s5 = wrap16(dvd7 & 0xFFFF) if q7 > S29_QMAX else wrap16(q7)
    else:
        s5 = s2
    v0 = wrap16((u32(mem, slot) >> 8) & 0xFFFF)
    v1 = wrap16((u32(mem, slot + 4) >> 8) & 0xFFFF)
    put32(mem, slot, ((v0 * s2) >> 6) & 0xFFFFFFFF)
    put32(mem, slot + 4, ((v1 * s5) >> 6) & 0xFFFFFFFF)


def poke_eef8(mem, e):
    for i, v in enumerate(EEF8V):
        put16(mem, e["eef8"] + i * 2, v)


def g0():
    # G0: mode 0 folds the pair through the curve.
    print("    /* G0: 25e7c mode0 */")
    mem, e = e1881c_fresh()
    poke_eef8(mem, e)
    put32(mem, SLOT, 0x00010000)
    put32(mem, SLOT + 4, 0x00004000)
    e25e7c(mem, SLOT, e, 0)
    show_d29(mem, SLOT, e, "G0 slot")
    ck(
        "g0 fold",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )


def g1():
    # G1: mode 2 with a small curve value.
    print("    /* G1: 25e7c mode2 */")
    mem, e = e1881c_fresh()
    poke_eef8(mem, e)
    put32(mem, SLOT, 0x00010000)
    put32(mem, SLOT + 4, 0)
    e25e7c(mem, SLOT, e, 2)
    show_d29(mem, SLOT, e, "G1 slot")
    ck(
        "g1 fold",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0",
    )


def g3():
    # G3: mode 0 overflows the quotient, keeping the
    # dividend low word like the divu hardware.
    print("    /* G3: 25e7c overflow */")
    mem, e = e1881c_fresh()
    poke_eef8(mem, e)
    put32(mem, SLOT, 0x01010000)
    put32(mem, SLOT + 4, 0)
    e25e7c(mem, SLOT, e, 0)
    show_d29(mem, SLOT, e, "G3 slot")
    ck(
        "g3 over",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0",
    )


def g2():
    # G2: mode 4 adds the quarter curve.
    print("    /* G2: 25e7c mode4 */")
    mem, e = e1881c_fresh()
    poke_eef8(mem, e)
    put32(mem, SLOT, 0x00000100)
    put32(mem, SLOT + 4, 0x00000100)
    e25e7c(mem, SLOT, e, 4)
    show_d29(mem, SLOT, e, "G2 slot")
    ck(
        "g2 add",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )


def v_25e7c():
    g0()
    g1()
    g2()
    g3()


GA4 = 0x1D36
GA6 = 0x1D38


def e25df6(mem, slot, e):
    a = s16(mem, e["g6a4"])
    b = s16(mem, e["g6a6"])
    aa = -a if a < 0 else a
    if (aa & 0xFFFF) > S29_SHF:
        a = wrap16(a << 2)
    bb = -b if b < 0 else b
    if (bb & 0xFFFF) > S29_SHF:
        b = wrap16(b << 2)
    put16(mem, e["g6a4"], a & 0xFFFF)
    put16(mem, e["g6a6"], b & 0xFFFF)
    da = (a << 11) & 0xFFFFFFFF
    db = (b << 11) & 0xFFFFFFFF
    if u16(mem, e["cnt"]) == S29_L4:
        put32(mem, slot, (u32(mem, slot) + da) & 0xFFFFFFFF)
        put32(mem, slot + 4, (u32(mem, slot + 4) + db) & 0xFFFFFFFF)
    else:
        put32(mem, slot, (u32(mem, slot) - da) & 0xFFFFFFFF)
        put32(mem, slot + 4, (u32(mem, slot + 4) - db) & 0xFFFFFFFF)


def j_fresh():
    mem, e = e1881c_fresh()
    e.update({"g6a4": GA4, "g6a6": GA6})
    return mem, e


def j_show(mem, e, label):
    print(
        f"    /* J: 25df6 {label}: slot +0={u32(mem, SLOT):08x} +4={u32(mem, SLOT + 4):08x} ga4={u16(mem, e['g6a4']):04x} ga6={u16(mem, e['g6a6']):04x} */"
    )


def j0():
    # J0: non-4 level subtracts the unshifted words.
    print("    /* J0: 25df6 sub small */")
    mem, e = j_fresh()
    put16(mem, e["cnt"], 0)
    put16(mem, e["g6a4"], 3)
    put16(mem, e["g6a6"], 0xFFFB)
    put32(mem, SLOT, 0x00010000)
    put32(mem, SLOT + 4, 0x00020000)
    e25df6(mem, SLOT, e)
    j_show(mem, e, "j0")
    ck(
        "j0 sub",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )
    ck(
        "j0 cells",
        f"get16(mem, GA4) == 0x{u16(mem, e['g6a4']):04X} && get16(mem, GA6) == 0x{u16(mem, e['g6a6']):04X}",
    )


def j1():
    # J1: level 4 adds the quadrupled words.
    print("    /* J1: 25df6 add shift */")
    mem, e = j_fresh()
    put16(mem, e["cnt"], 4)
    put16(mem, e["g6a4"], 12)
    put16(mem, e["g6a6"], 0xFFF3)
    put32(mem, SLOT, 0)
    put32(mem, SLOT + 4, 0)
    e25df6(mem, SLOT, e)
    j_show(mem, e, "j1")
    ck(
        "j1 add",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )
    ck(
        "j1 cells",
        f"get16(mem, GA4) == 0x{u16(mem, e['g6a4']):04X} && get16(mem, GA6) == 0x{u16(mem, e['g6a6']):04X}",
    )


def j2():
    # J2: 11 is the shift boundary, level 4 adds.
    print("    /* J2: 25df6 add edge */")
    mem, e = j_fresh()
    put16(mem, e["cnt"], 4)
    put16(mem, e["g6a4"], 11)
    put16(mem, e["g6a6"], 0xFFF5)
    put32(mem, SLOT, 0x00010000)
    put32(mem, SLOT + 4, 0x00010000)
    e25df6(mem, SLOT, e)
    j_show(mem, e, "j2")
    ck(
        "j2 add",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )
    ck(
        "j2 cells",
        f"get16(mem, GA4) == 0x{u16(mem, e['g6a4']):04X} && get16(mem, GA6) == 0x{u16(mem, e['g6a6']):04X}",
    )


def j3():
    # J3: a shifted negative word subtracts back up.
    print("    /* J3: 25df6 sub neg shift */")
    mem, e = j_fresh()
    put16(mem, e["cnt"], 0)
    put16(mem, e["g6a4"], 0xFFF4)
    put16(mem, e["g6a6"], 5)
    put32(mem, SLOT, 0)
    put32(mem, SLOT + 4, 0)
    e25df6(mem, SLOT, e)
    j_show(mem, e, "j3")
    ck(
        "j3 sub",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )
    ck(
        "j3 cells",
        f"get16(mem, GA4) == 0x{u16(mem, e['g6a4']):04X} && get16(mem, GA6) == 0x{u16(mem, e['g6a6']):04X}",
    )


def v_25df6():
    j0()
    j1()
    j2()
    j3()


# $29CCE dispatcher model. Mirrors sis_29cce arm for
# arm; small callees are modeled (rprox hit test,
# rground fold, rbab2 publish, the rsetup chain over
# the dispatcher fixtures, the $0A script advance past
# the one-word stop script). The $25BAE sub-4 tail is
# its explicit writes; the setup internals behind it
# are covered by the respawn tests.
RCT = 0x0A00
SCRX = 0x0C00
SCR0C = 0x0C40
EFF = 0x0D00
ENT2 = 0x0C80
TABY = 0x0E00
NSL = 0x0E20
IDX = 0x0E24
R3B = 0x0E40
RST = 0x0E28
F666 = 0x0E30
F668 = 0x0E32
A5P = 0x0E60
A1P = 0x0E70
TABM = 0x0E80
DISP = 0x1000
RSTATE = 0x10C0
H97E = 0x10C4
TABE = 0x10C8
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

# $29CCE gate immediates. Bounds ride in (lo, hi)
# tuples so the checks below name no literals; the
# level-word gates stay scalar.
S29_METRIC = 0x38
S29_SPAN = 3
S29_CNT2 = 2
S29_T0A = 0x0A
S29_TAB_B = 0x22016
S29_TAB_D = 0x220A6
S29_S40 = 0x3F40
S29_S77 = 0x3F77
S29_S60 = 0x3F60
S29_S80 = 0x3F80
S29_SAF = 0x3FAF
S29_SA0 = 0x3FA0
S29_S95 = 0x3F95
S29_S74 = 0x3F74
S29_SE0 = 0x3FE0
S29_SC4 = 0x3FC4
S29_SC3 = 0x3FC3
S29_SPAWN = 0x65
S29_FOLD = 12
S29_M2 = 2
S29_M3 = 3
S29_M4 = 4
S29_MINM = 0x100
S29_QMAX = 0xFFFF
# $25DF6 immediates: the add-level word and the shift
# edge past which a cell quadruples.
S29_L4 = 4
S29_SHF = 11
EEF8V = (
    512,
    1024,
    1792,
    3072,
    4096,
    8192,
    12288,
    16384,
    20480,
    20480,
    20480,
    20480,
    20480,
    20480,
    20480,
    20480,
    1,
)
B0A = (-8, 7)
FAR_B = ((-12, 27), (-32, -9))
NEAR_B = ((-12, 27), (-8, 15))
MID_B = ((0, 15), (-15, -10))
FAR_D = ((-32, -9), (-12, 27))
NEAR_D = ((-8, 15), (-12, 27))
MID_D = ((-15, -10), (0, 15))
IN_B = ((-12, 27), (-8, 15), (-12, 27), (-8, 15))
IN_D = ((-8, 15), (-12, 27), (-12, 27), (-8, 15))
B12_O = ((-2, 2), (-1, 4))
B12_I = ((0, 2), (0, 3))
B13 = ((-24, 31), (-16, 23))
B13_D1 = (0, 2)
B15 = ((-24, 39), (-24, 39))
B16 = ((-16, 31), (-16, 23))
B17 = (-17, 0)
B18 = (-17, 0)
B1A_O = ((-11, -1), (-7, 31))
B1A_I = ((-7, -1), (25, 31))
B1B_O = ((-7, 31), (-11, -1))
B1B_I = ((-7, -1), (25, 31))
B1C_O = ((-7, 31), (-7, 3))
B1C_I = ((-7, -1), (25, 31))
B1D_O = ((-7, 3), (-7, 31))
B1D_I = ((-7, -1), (25, 31))
B1E_O = ((-11, 93), (-13, -1))
B1E_I = ((-11, -5), (87, 93))
B1F_O = ((-13, -1), (-11, 83))
B1F_I = ((-11, -5), (77, 83))
B20_O = ((-2, 2), (-1, 4))
B20_I = ((0, 2), (0, 3))
B21 = ((-1, 3), (-1, 2))
B22 = (1, 1)
B2324 = ((-16, 31), (-24, 39))
B25 = ((0, 1), (0, 1))
B2627 = ((-24, 39), (-24, 39))


def tdiv(a, b):
    q = abs(a) // abs(b)
    return -q if (a < 0) != (b < 0) else q


def in_win(v, b):
    return b[0] <= v <= b[1]


def out_win(v, b):
    return v < b[0] or b[1] < v


def d29_fresh():
    mem, e = fresh()
    e["g696"] = G698
    e.update(
        {
            "rec": RCT,
            "nrec": 1,
            "f666": F666,
            "f668": F668,
            "eff6": EFF,
            "scr0a": SCRX,
            "scr0c": SCR0C,
            "randst": RST,
            "nslots": NSL,
            "idx": IDX,
            "r2b": R2B,
            "r3b": R3B,
            "disp": DISP,
            "rstate": RSTATE,
            "h97e": H97E,
            "tabe": TABE,
            "g462": G462,
            "g466": G466,
            "g472": G472,
            "g6a2": G6A2,
            "g6a4": G6A4,
            "g6a6": G6A6,
            "c38": C38,
            "c42": C42,
            "c36": C36,
            "c2c": C2C,
            "m69e": M69E,
            "d3f4": D3F4,
            "d3fc": D3FC,
        }
    )
    return mem, e


def d29_hit(mem, q, x, y, r):
    dx = wrap16(u16(mem, q + 0x0C) - (x & 0xFFFF))
    if dx < 0:
        dx = -dx
    if (dx & 0xFFFF) >> S29_SPAN > S29_SPAN:
        return False
    dy = wrap16(u16(mem, q + 0x10) - (y & 0xFFFF))
    if dy < 0:
        dy = -dy
    if (dy & 0xFFFF) >> S29_SPAN > S29_SPAN:
        return False
    return metric16(dx, dy) < r


def d29_prox(mem, slot, e, q):
    x, y, r = q
    n = u16(mem, e["nslots"])
    for i in range(n):
        a3 = e["base0"] + i * 0xE2
        if a3 != slot and mem[a3 + 0x18] != 0 and d29_hit(mem, a3, x, y, r):
            put32(mem, e["idx"], i)
            return 1
    for i in range(2):
        a3 = e["r2b"] + i * 0x7C
        if mem[a3 + 0x18] != 0 and d29_hit(mem, a3, x, y, r):
            put32(mem, e["idx"], i)
            return 2
    for i in range(4):
        a3 = e["r3b"] + i * 0x60
        if mem[a3 + 0x18] != 0 and d29_hit(mem, a3, x, y, r):
            put32(mem, e["idx"], i)
            return 4
    return 0


def d29_ground(mem, e):
    if s16(mem, e["g6a2"]) == 0:
        g4 = wrap16(s16(mem, e["c38"]) - s16(mem, e["c42"]))
        g6 = wrap16(s16(mem, e["c36"]) - s16(mem, e["c38"]))
    else:
        g4 = wrap16(s16(mem, e["c36"]) - s16(mem, e["c2c"]))
        g6 = wrap16(s16(mem, e["c2c"]) - s16(mem, e["c42"]))
    put16(mem, e["g6a4"], g4)
    put16(mem, e["g6a6"], g6)
    c13 = s16(mem, e["c42"]) << 16
    return wrap(
        (g4 * s16(mem, e["m69e"]) + g6 * s16(mem, e["m69e"] + 2)) * 0x2000 + c13
    )


def d29_bab2(mem, slot, e):
    put16(mem, e["g690"], (u32(mem, slot + 0x0C) >> 16) & 0xFFFF)
    put16(mem, e["g692"], (u32(mem, slot + 0x10) >> 16) & 0xFFFF)
    put16(mem, e["g694"], (u32(mem, slot + 0x14) >> 16) & 0xFFFF)
    put16(mem, e["disp"] + 0x10, u16(mem, slot + 0x0C))
    put16(mem, e["disp"] + 0x12, u16(mem, slot + 0x10))
    x = s16(mem, e["disp"] + 0x10)
    y = s16(mem, e["disp"] + 0x12)
    put16(mem, e["disp"] + 0x1E, x & 7)
    put16(mem, e["disp"] + 0x20, y & 7)
    put16(mem, e["disp"] + 0x16, (x >> 3) & 0xFFFF)
    put16(mem, e["disp"] + 0x18, (y >> 3) & 0xFFFF)
    put16(mem, e["disp"] + 0x22, 1 if (x & 7) <= (y & 7) else 0)


def d29_rnear(mem, slot, e, tab):
    c1 = mem[slot + 0x1D]
    a3 = tab
    best = 0x300
    while mem[a3] != NONE_B:
        if mem[a3 + 2] == c1:
            u5 = wrap16(s16(mem, slot + 0x32) - mem[a3])
            u6 = wrap16(s16(mem, slot + 0x34) - mem[a3 + 1])
            up = u5 if u5 >= 0 else -u5
            uq = u6 if u6 >= 0 else -u6
            xp = (up * 16) & 0xFFFF
            xq = (uq * 16) & 0xFFFF
            m = xq + 3 * (xp >> 3) if xp <= xq else xp + 3 * (xq >> 3)
            hit = d29_prox(mem, slot, e, (mem[a3] * 8 + 4, mem[a3 + 1] * 8 + 4, 0x180))
            if hit == 0 and m < best:
                put32(mem, e["g462"], mem[a3] * 8 + 4)
                put32(mem, e["g466"], mem[a3 + 1] * 8 + 4)
                mem[e["g472"]] = mem[a3 + 2]
                best = m
        a3 += 4


def d29_setup(mem, slot, e):
    s = s16(mem, e["rstate"])
    tab = u32(mem, e["tabe"] + ((s * 4) & 0xFFFF))
    put32(mem, e["g462"], 0)
    put32(mem, e["g466"], 0)
    mem[e["g472"]] = NONE_B
    d29_rnear(mem, slot, e, tab)
    if mem[e["g472"]] == NONE_B:
        pb = tab
        while mem[pb] != NONE_B:
            pb += 4
        u5 = mem[slot + 0x1D]
        if u5 != 0:
            u5 -= 1
        while pb != tab - 4 and pb >= 0:
            hit = d29_prox(mem, slot, e, (mem[pb] * 8 + 4, mem[pb + 1] * 8 + 4, 0x180))
            if hit == 0 and mem[pb + 2] == u5:
                put32(mem, e["g462"], mem[pb] * 8 + 4)
                put32(mem, e["g466"], mem[pb + 1] * 8 + 4)
                mem[e["g472"]] = mem[pb + 2]
                break
            pb -= 4
    put32(mem, slot + 0x0C, (u32(mem, e["g462"]) << 16) & 0xFFFFFFFF)
    put32(mem, slot + 0x10, (u32(mem, e["g466"]) << 16) & 0xFFFFFFFF)
    put16(mem, e["g698"], 0xFFFF)
    put16(mem, e["g696"], 0xFFFF)
    d29_bab2(mem, slot, e)
    put32(mem, slot + 0x14, d29_ground(mem, e) & 0xFFFFFFFF)
    mem[slot + 0x1B] = mem[e["g472"]]
    put32(mem, slot + 0x08, 0)
    put32(mem, slot + 0x04, 0)
    put32(mem, slot + 0x00, 0)
    mem[slot + 0x56] = 0
    mem[slot + 0x36] = 0
    mem[slot + 0x58] = 0
    put32(mem, slot + 0x26, 0)
    put32(mem, slot + 0x22, 0)
    d29_wind0(mem, slot)
    d29_rscroll(mem, slot, e)


def d29_setup4(mem, slot, e):
    if mem[slot + 0x57] == S29_SPAWN:
        sfx(mem, e, 0x3C)
    else:
        sfx(mem, e, 0x3D)
    put32(mem, slot + 0x5A, 0)
    mem[slot + 0x1A] = 4
    put16(mem, slot + 0xD2, (u16(mem, slot + 0xD2) + 1) & 0xFFFF)


def d29_wind0(mem, slot):
    mem[slot + 0xCA] = 0
    for i in range(8):
        mem[slot + 0x74 + i * 2] = 0
        mem[slot + 0x75 + i * 2] = 0
        mem[slot + 0x84 + i * 2] = 0
        mem[slot + 0x85 + i * 2] = 0
        mem[slot + 0x94 + i * 2] = 0
        mem[slot + 0x95 + i * 2] = 0


def d29_rscroll(mem, slot, e):
    # The 0x2F-class bump never fires here: the setup
    # plants +0x58 at 0 two writes back, so the class
    # gate stays shut and s2 rides through unchanged.
    d29_bab2(mem, slot, e)
    s2 = s16(mem, slot + 0x14)
    d4 = wrap16(s16(mem, e["g692"]) - s16(mem, e["g690"]) + 0x88)
    avg = (s16(mem, e["g690"]) + s16(mem, e["g692"])) >> 1
    d2 = wrap16(s16(mem, e["h97e"]) + s2 + 0x54 - (avg & 0xFFFF))
    i = ((d4 & 0xFFFF) << 16) | (d2 & 0xFFFF)
    if i != u32(mem, slot + 0x1E) and i != u32(mem, slot + 0x22):
        put32(mem, slot + 0x26, u32(mem, slot + 0x22))
        put32(mem, slot + 0x22, u32(mem, slot + 0x1E))
        put32(mem, slot + 0x1E, i)


def d29_steer(mem, slot, adj, neg, sh):
    d6, a0y = adj
    m = metric16(abs(d6), abs(a0y))
    s19 = 0
    s23 = 0
    if m != 0:
        dvd0 = ((d6 & 0xFFFF) << 16) & 0xFFFFFFFF
        dvd1 = ((a0y & 0xFFFF) << 16) & 0xFFFFFFFF
        if dvd0 >= SIGN32:
            dvd0 -= 0x100000000
        if dvd1 >= SIGN32:
            dvd1 -= 0x100000000
        if neg:
            dvd0 = wrap(0 - dvd0)
            dvd1 = wrap(0 - dvd1)
        dvs = m if m < SIGN16 else m - 0x10000
        s19 = wrap16(tdiv(dvd0, dvs))
        s23 = wrap16(tdiv(dvd1, dvs))
    put32(mem, slot, (u32(mem, slot) + (s19 << sh)) & 0xFFFFFFFF)
    put32(mem, slot + 4, (u32(mem, slot + 4) + (s23 << sh)) & 0xFFFFFFFF)


def d29_cont(c):
    return c in (
        0x00,
        0x10,
        0x3B,
        0x17,
        0x18,
        0x32,
        0x33,
        0x34,
        0x35,
        0x36,
        0x37,
        0x2D,
        0x2E,
        0x38,
        0x39,
        0x3A,
        0x2F,
        0x30,
        0x31,
    )


def d29_sndset(c):
    return c in (
        0x10,
        0x17,
        0x18,
        0x32,
        0x33,
        0x34,
        0x35,
        0x36,
        0x37,
    )


def d29_spawn4(mem, slot, e):
    mem[slot + 0x57] = 0x65
    d29_setup(mem, slot, e)
    d29_setup4(mem, slot, e)


def d29_arm_05(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if metric16(abs(d6), abs(a0y)) < S29_METRIC:
        mem[e["f668"]] = 1
        mem[e["f666"]] = 1
        sfx(mem, e, 0x42)
    return 0


def d29_plant_0a(mem, slot, e, rec):
    put32(mem, slot + 0x0C, u32(mem, rec + 0x0C))
    put32(mem, slot + 0x10, u32(mem, rec + 0x10))
    put32(mem, slot + 0x14, (u32(mem, slot + 0x14) - 0x30000) & 0xFFFFFFFF)
    put32(mem, slot + 8, 0xA0000)
    st = u16(mem, e["randst"])
    st, d0 = randb(st, 0x2000)
    put32(mem, slot, (d0 & 0xFFFF) - 0x1000 & 0xFFFFFFFF)
    st, d0 = randb(st, 0xA000)
    put32(mem, slot + 4, (-0x25000 - (d0 & 0xFFFF)) & 0xFFFFFFFF)
    put16(mem, e["randst"], st)
    mem[slot + 0x36] = 2
    diesfx(mem, e)
    mem[slot + 0x1A] = 3
    mem[slot + 0x58] = 0x0A
    mem[slot + 0x59] = 0x0F
    put32(mem, rec + 0x36, e["scr0a"])
    put32(mem, rec + 0x36, u32(mem, rec + 0x36) + 2)


def d29_arm_0a(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if mem[rec + 0x1A] == 0:
        copy684(mem, slot, e)
        return 0
    if not in_win(d6, B0A) or not in_win(a0y, B0A):
        return 0
    if u32(mem, slot + 8) != 0:
        return 0
    if u32(mem, rec + 0x3E) != u32(mem, rec + 0x46):
        return 0
    if s16(mem, rec + 0x1C) != 0:
        return 0
    if u16(mem, e["cnt396"]) == S29_CNT2:
        ident = 1 - (
            mem[slot + 0x19] if mem[slot + 0x19] < SIGN8 else mem[slot + 0x19] - 0x100
        )
        ent = u32(mem, e["eff6"] + (ident * 4 & 0xFFFFFFFF))
        if mem[ent + 0x18] == 1 and mem[ent + 0x58] == S29_T0A:
            copy684(mem, slot, e)
            put32(mem, slot + 4, 0)
            put32(mem, slot, 0)
            return 0
    d29_plant_0a(mem, slot, e, rec)
    return 0


def d29_arm_0b(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if mem[rec + 0x1A] == 0:
        return 0
    if u32(mem, rec + 0x46) != S29_TAB_B:
        return 0
    if d29_far(d6, a0y, FAR_B):
        return d29_inner(mem, slot, e, w, IN_B)
    if d29_far(d6, a0y, MID_B):
        d29_steer(mem, slot, (d6 - 8, a0y + 12), False, 2)
    else:
        mem[slot + 0x1A] = 10
        mem[slot + 0x57] = 0x20
        mem[slot + 0x58] = mem[rec + 0x19]
    return 0


def d29_arm_0c(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if mem[rec + 0x1A] == 0:
        return 0
    a5 = u32(mem, rec + 0x3E)
    a1 = u32(mem, a5)
    b4 = mem[a1 + 4] if mem[a1 + 4] < SIGN8 else mem[a1 + 4] - 0x100
    b5 = mem[a1 + 5] if mem[a1 + 5] < SIGN8 else mem[a1 + 5] - 0x100
    b6 = mem[a1 + 6] if mem[a1 + 6] < SIGN8 else mem[a1 + 6] - 0x100
    b7 = mem[a1 + 7] if mem[a1 + 7] < SIGN8 else mem[a1 + 7] - 0x100
    w16 = 3 - b4
    w17 = 3 - b5
    w6 = -(b4 + b6 + 3)
    w18 = -(b5 + b7 + 3)
    if not in_win(d6, (w6, w16 - 1)) or not in_win(a0y, (w18, w17 - 1)):
        mem[e["f666"]] = 1
        mem[e["f668"]] = 1
        return 0
    rc, r10 = w[5], w[6]
    l16 = wrap16(rc - s16(mem, e["g684"]))
    l18 = wrap16(r10 - s16(mem, e["g688"]))
    if not in_win(l16, (w6, w16 - 1)) or not in_win(l18, (w18, w17 - 1)):
        mem[e["f666"]] = 1
        mem[e["f668"]] = 1
        return 0
    e6 = d6 + 4
    e0 = a0y + 4
    m = metric16(abs(e6), abs(e0))
    if m == 0:
        s19, s23 = 0x1000, 0
    else:
        dvd0 = wrap(0 - (((e6 & 0xFFFF) << 16) & 0xFFFFFFFF))
        dvd1 = wrap(0 - (((e0 & 0xFFFF) << 16) & 0xFFFFFFFF))
        dvs = m if m < SIGN16 else m - 0x10000
        s19 = wrap16(tdiv(dvd0, dvs))
        s23 = wrap16(tdiv(dvd1, dvs))
    put32(mem, slot, (s19 << 6) & 0xFFFFFFFF)
    put32(mem, slot + 4, (s23 << 6) & 0xFFFFFFFF)
    if mem[slot + 0x1A] != 1:
        mem[slot + 0x5F] = 0
        mem[slot + 0x60] = 2
        put32(mem, slot + 0x5A, e["scr0c"])
        sfx(mem, e, 0x39)
    mem[slot + 0x1A] = 1
    if slot != e["base0"] and slot != e["base0"] + 0xE2:
        mem[slot + 0x1A] = 0x24
    mem[slot + 0x57] = 0x3C
    mem[slot + 0x56] = 0
    return 0


def d29_arm_0d(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if mem[rec + 0x1A] == 0:
        return 0
    if u32(mem, rec + 0x46) != S29_TAB_D:
        return 0
    if d29_far(d6, a0y, FAR_D):
        return d29_inner(mem, slot, e, w, IN_D)
    if d29_far(d6, a0y, MID_D):
        d29_steer(mem, slot, (d6 + 12, a0y - 8), False, 2)
    else:
        mem[slot + 0x1A] = 10
        mem[slot + 0x57] = 0x20
        mem[slot + 0x58] = mem[rec + 0x19]
    return 0


def d29_arm_none(mem, slot, e, rec, w):
    return 0


def d29_far(d6, a0y, b):
    return out_win(d6, b[0]) or out_win(a0y, b[1])


def d29_mark(mem, slot, rec, w, b):
    if (
        in_win(w[2], b[0])
        and in_win(w[3], b[1])
        and (not b[2] or u32(mem, rec + 0x14) == u32(mem, slot + 0x14))
    ):
        mem[slot + 0x58] = mem[rec + 0x1F]
        mem[slot + 0x59] = 0xFF
    return 0


D29_MARKS = {
    0x10: ((0, 15), (0, 13), False),
    0x17: ((0, 0), (-17, 0), False),
    0x18: ((-17, 0), (0, 0), False),
    0x2D: ((0, 19), (0, 13), True),
    0x2E: ((0, 1), (0, 2), True),
    0x2F: ((0, 9), (0, 19), True),
    0x30: ((0, 18), (0, 8), True),
    0x31: ((0, 1), (0, 5), True),
    0x32: ((0, 3), (0, 1), False),
    0x33: ((0, 1), (0, 3), False),
    0x34: ((0, 7), (0, 10), False),
    0x35: ((0, 2), (0, 7), False),
    0x36: ((0, 5), (0, 2), False),
    0x37: ((0, 1), (0, 2), False),
    0x38: ((0, 19), (0, 13), True),
    0x39: ((0, 11), (0, 13), True),
    0x3A: ((0, 3), (0, 1), True),
    0x3B: ((0, 1), (0, 2), True),
}


def d29_arm_12(mem, slot, e, rec, w):
    d1, d2, s10 = w[2], w[3], w[4]
    if not in_win(d1, B12_O[0]) or not in_win(d2, B12_O[1]) or s10 <= S29_S40:
        return 0
    if in_win(d1, B12_I[0]) and in_win(d2, B12_I[1]):
        mem[slot + 0x58] = mem[rec + 0x1F]
        mem[slot + 0x59] = 0xFF
    if s10 > S29_S77 and cd00(mem, slot, rec, 0, e) != 0:
        return 1
    if d1 < 0:
        return 0
    return d29_12_go(mem, slot, e, rec, s10)


def d29_12_go(mem, slot, e, rec, s10):
    if s10 < S29_S60:
        if slot != e["base0"] and slot != e["base0"] + 0xE2:
            grant_clear(mem, slot, e)
            return 0
        mem[slot + 0x36] = 0
        mem[slot + 0x59] = 0x12
        put32(mem, slot, 0x40000)
        put32(mem, slot + 4, 0)
        prox = d29_prox(mem, slot, e, (0x20C, 0x264, 0x70))
        pk = 0x204 if prox != 0 else 0x20C
        put32(mem, slot + 0x0C, (pk << 16) & 0xFFFFFFFF)
        put32(mem, slot + 0x10, 0x2640000)
        d29_bab2(mem, slot, e)
        put32(mem, slot + 0x14, d29_ground(mem, e) & 0xFFFFFFFF)
        d29_tail(mem, slot, e, mem[rec + 0x1F])
    else:
        put32(mem, slot + 4, 0)
        put32(mem, slot, 0)
    return 0


def d29_arm_13(mem, slot, e, rec, w):
    d6, a0y, d1, d2 = w[0], w[1], w[2], w[3]
    if not in_win(d6, B13[0]) or not in_win(a0y, B13[1]):
        return 0
    gate = d2 != 0 or not in_win(d1, B13_D1)
    if gate and cd00(mem, slot, rec, 2, e) != 0:
        return 1
    if gate:
        return 0
    mem[slot + 0x59] = 0x12
    put32(mem, slot, 0)
    put32(mem, slot + 4, 0x40000)
    prox = d29_prox(mem, slot, e, (0x29C, 0x2E4, 0x70))
    pk = 0x2DC if prox != 0 else 0x2E4
    put32(mem, slot + 0x0C, 0x29C0000)
    put32(mem, slot + 0x10, (pk << 16) & 0xFFFFFFFF)
    d29_bab2(mem, slot, e)
    put32(mem, slot + 0x14, d29_ground(mem, e) & 0xFFFFFFFF)
    d29_tail(mem, slot, e, mem[rec + 0x1F])
    return 0


def d29_arm_15(mem, slot, e, rec, w):
    d6, a0y, s10 = w[0], w[1], w[4]
    if (
        in_win(d6, B15[0])
        and in_win(a0y, B15[1])
        and s10 < S29_S40
        and cd00(mem, slot, rec, 1, e) != 0
    ):
        return 1
    return 0


def d29_arm_16(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if in_win(d6, B16[0]) and in_win(a0y, B16[1]) and cd00(mem, slot, rec, 3, e) != 0:
        return 1
    return 0


def d29_arm_1a(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if not in_win(a0y, B1A_O[1]) or not in_win(d6, B1A_O[0]):
        return 0
    p1 = wrap(s32(mem, slot + 4))
    if in_win(a0y, B1A_I[0]) and p1 < 0 or in_win(a0y, B1A_I[1]) and p1 > 0:
        mem[e["f668"]] = 1
    mem[e["f666"]] = 1
    sfx(mem, e, 0x42)
    return 0


def d29_arm_1b(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if not in_win(d6, B1B_O[0]) or not in_win(a0y, B1B_O[1]):
        return 0
    p0 = wrap(s32(mem, slot))
    if in_win(d6, B1B_I[0]) and p0 < 0 or in_win(d6, B1B_I[1]) and p0 > 0:
        mem[e["f666"]] = 1
    mem[e["f668"]] = 1
    sfx(mem, e, 0x42)
    return 0


def d29_arm_1c(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if not in_win(d6, B1C_O[0]) or not in_win(a0y, B1C_O[1]):
        return 0
    p0 = wrap(s32(mem, slot))
    if in_win(d6, B1C_I[0]) and p0 < 0 or in_win(d6, B1C_I[1]) and p0 > 0:
        mem[e["f666"]] = 1
    mem[e["f668"]] = 1
    sfx(mem, e, 0x42)
    return 0


def d29_arm_1d(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if not in_win(d6, B1D_O[0]) or not in_win(a0y, B1D_O[1]):
        return 0
    p1 = wrap(s32(mem, slot + 4))
    if in_win(a0y, B1D_I[0]) and p1 < 0 or in_win(a0y, B1D_I[1]) and p1 > 0:
        mem[e["f668"]] = 1
    mem[e["f666"]] = 1
    sfx(mem, e, 0x42)
    return 0


def d29_arm_1e(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if not in_win(d6, B1E_O[0]) or not in_win(a0y, B1E_O[1]):
        return 0
    p0 = wrap(s32(mem, slot))
    if in_win(d6, B1E_I[0]) and p0 < 0 or in_win(d6, B1E_I[1]) and p0 > 0:
        mem[e["f666"]] = 1
    mem[e["f668"]] = 1
    sfx(mem, e, 0x42)
    return 0


def d29_arm_1f(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if not in_win(d6, B1F_O[0]) or not in_win(a0y, B1F_O[1]):
        return 0
    p1 = wrap(s32(mem, slot + 4))
    if in_win(a0y, B1F_I[0]) and p1 < 0 or in_win(a0y, B1F_I[1]) and p1 > 0:
        mem[e["f668"]] = 1
    mem[e["f666"]] = 1
    sfx(mem, e, 0x42)
    return 0


def d29_arm_20(mem, slot, e, rec, w):
    d1, d2, s10 = w[2], w[3], w[4]
    if not in_win(d1, B20_O[0]) or not in_win(d2, B20_O[1]) or s10 <= S29_S80:
        return 0
    if in_win(d1, B20_I[0]) and in_win(d2, B20_I[1]):
        mem[slot + 0x58] = mem[rec + 0x1F]
        mem[slot + 0x59] = 0xFF
    if s10 > S29_SAF and cd00(mem, slot, rec, 0, e) != 0:
        return 1
    if d1 < 0:
        return 0
    return d29_20_go(mem, slot, e, rec, s10)


def d29_20_go(mem, slot, e, rec, s10):
    if s10 < S29_SA0:
        mem[slot + 0x36] = 0
        mem[slot + 0x59] = 0x12
        put32(mem, slot, 0)
        put32(mem, slot + 4, 0xFFFC0000)
        prox = d29_prox(mem, slot, e, (0x26C, 0x254, 0x70))
        pk = 0x25C if prox != 0 else 0x254
        put32(mem, slot + 0x0C, 0x26C0000)
        put32(mem, slot + 0x10, (pk << 16) & 0xFFFFFFFF)
        d29_bab2(mem, slot, e)
        put32(mem, slot + 0x14, d29_ground(mem, e) & 0xFFFFFFFF)
        d29_tail(mem, slot, e, mem[rec + 0x1F])
    else:
        put32(mem, slot + 4, 0)
        put32(mem, slot, 0)
    return 0


def d29_arm_21(mem, slot, e, rec, w):
    d1, d2, s10 = w[2], w[3], w[4]
    if (
        in_win(d1, B21[0])
        and in_win(d2, B21[1])
        and s10 < S29_S60
        and cd00(mem, slot, rec, 4, e) != 0
    ):
        return 1
    return 0


def d29_arm_22(mem, slot, e, rec, w):
    d1, d2, s10 = w[2], w[3], w[4]
    if not in_win(d1, B22) or not in_win(d2, B22):
        return 0
    if s10 >= S29_S95:
        if s10 == S29_S74:
            put32(mem, slot + 0x14, (u32(mem, slot + 0x14) + 0x20000) & 0xFFFFFFFF)
        put32(mem, slot + 8, (u32(mem, slot + 8) + 0x9000) & 0xFFFFFFFF)
        put32(mem, slot + 4, 0)
        put32(mem, slot, 0)
        mem[slot + 0x36] = 2
        return 0
    mem[slot + 0x36] = 0
    mem[slot + 0x59] = 0x12
    put32(mem, slot, 0)
    put32(mem, slot + 4, 0xFFFC0000)
    st = u16(mem, e["randst"])
    st, d0 = randb(st, 2)
    put16(mem, e["randst"], st)
    rr = d0 & 0xFFFF
    if rr == 0:
        prox = d29_prox(mem, slot, e, (0x2AC, 0x2B0, 0x70))
        pk = 0x2DC if prox != 0 else 0x2AC
    else:
        prox = d29_prox(mem, slot, e, (0x2DC, 0x2B0, 0x70))
        pk = 0x2AC if prox != 0 else 0x2DC
    put32(mem, slot + 0x0C, (pk << 16) & 0xFFFFFFFF)
    put32(mem, slot + 0x10, 0x2B00000)
    d29_bab2(mem, slot, e)
    gnd = d29_ground(mem, e)
    put32(mem, slot + 0x14, gnd & 0xFFFFFFFF)
    put32(mem, e["g68C"], gnd & 0xFFFFFFFF)
    d29_tail(mem, slot, e, mem[rec + 0x1F])
    return 0


def d29_arm_23(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if (
        in_win(d6, B2324[0])
        and in_win(a0y, B2324[1])
        and cd00(mem, slot, rec, 5, e) != 0
    ):
        return 1
    return 0


def d29_arm_25(mem, slot, e, rec, w):
    d1, d2, s10 = w[2], w[3], w[4]
    if not in_win(d1, B25[0]) or not in_win(d2, B25[1]) or s10 >= S29_SE0:
        return 0
    mem[slot + 0x36] = 0
    sfx(mem, e, 0x46)
    mem[slot + 0x59] = 0x12
    put32(mem, slot, 0x40000)
    put32(mem, slot + 4, 0)
    st = u16(mem, e["randst"])
    st, d0 = randb(st, 2)
    put16(mem, e["randst"], st)
    rr = d0 & 0xFFFF
    if rr == 0:
        prox = d29_prox(mem, slot, e, (0xF0, 0x140, 0x70))
        pk = 0x100 if prox != 0 else 0x140
    else:
        prox = d29_prox(mem, slot, e, (0xF0, 0x100, 0x70))
        pk = 0x140 if prox != 0 else 0x100
    put32(mem, slot + 0x0C, 0xF00000)
    put32(mem, slot + 0x10, (pk << 16) & 0xFFFFFFFF)
    d29_bab2(mem, slot, e)
    put32(mem, slot + 0x14, d29_ground(mem, e) & 0xFFFFFFFF)
    d29_tail(mem, slot, e, mem[rec + 0x1F])
    return 0


def d29_arm_26(mem, slot, e, rec, w):
    d6, a0y = w[0], w[1]
    if (
        in_win(d6, B2627[0])
        and in_win(a0y, B2627[1])
        and cd00(mem, slot, rec, 6, e) != 0
    ):
        return 1
    return 0


def d29_inner(mem, slot, e, w, b):
    d6, a0y, s10, rc, r10, g68c = w[0], w[1], w[4], w[5], w[6], w[7]
    if not in_win(d6, b[0]) or not in_win(a0y, b[1]) or s10 >= S29_SC4:
        return 0
    l16 = wrap16(rc - s16(mem, e["g684"]))
    l18 = wrap16(r10 - s16(mem, e["g688"]))
    if out_win(l16, b[2]) or out_win(l18, b[3]) or S29_SC3 < g68c:
        mem[e["f666"]] = 1
        mem[e["f668"]] = 1
    else:
        d29_spawn4(mem, slot, e)
    return 0


def d29_tail(mem, slot, e, t):
    mem[slot + 0x58] = t
    mem[slot + 0x1A] = 3
    diesfx(mem, e)
    sfx(mem, e, 0x35)


D29_ARMS = {
    0x05: d29_arm_05,
    0x0A: d29_arm_0a,
    0x0B: d29_arm_0b,
    0x0C: d29_arm_0c,
    0x0D: d29_arm_0d,
    0x12: d29_arm_12,
    0x13: d29_arm_13,
    0x14: d29_arm_13,
    0x15: d29_arm_15,
    0x16: d29_arm_16,
    0x1A: d29_arm_1a,
    0x1B: d29_arm_1b,
    0x1C: d29_arm_1c,
    0x1D: d29_arm_1d,
    0x1E: d29_arm_1e,
    0x1F: d29_arm_1f,
    0x20: d29_arm_20,
    0x21: d29_arm_21,
    0x22: d29_arm_22,
    0x23: d29_arm_23,
    0x24: d29_arm_23,
    0x25: d29_arm_25,
    0x26: d29_arm_26,
    0x27: d29_arm_26,
}


def d29(mem, slot, e):
    r = e
    g690 = s16(mem, r["g690"])
    g692 = s16(mem, r["g692"])
    g694 = s16(mem, r["g694"])
    g696 = s16(mem, r["g696"])
    g698 = s16(mem, r["g698"])
    g68c = s16(mem, r["g68C"])
    saved = mem[slot + 0x58]
    mem[slot + 0x58] = 0
    for i in range(e["nrec"]):
        rec = e["rec"] + i * 0x56
        if mem[rec + 0x18] == 0:
            continue
        rc = s16(mem, rec + 0x0C)
        r10 = s16(mem, rec + 0x10)
        d6 = wrap16(rc - g690)
        a0y = wrap16(r10 - g692)
        d1 = wrap16((rc >> 3) - g696)
        d2 = wrap16((r10 >> 3) - g698)
        s10 = g694
        t = mem[rec + 0x1F]
        w = (
            d6,
            a0y,
            d1,
            d2,
            s10,
            rc,
            r10,
            g68c,
        )
        if D29_ARMS.get(t, d29_arm_none)(mem, slot, e, rec, w) != 0:
            return 1
        b = D29_MARKS.get(t)
        if b is not None:
            d29_mark(mem, slot, rec, w, b)
        if not d29_cont(mem[slot + 0x58]):
            break
    cur = mem[slot + 0x58]
    if d29_sndset(cur):
        if not d29_sndset(saved):
            sfx(mem, e, 0x43)
    elif d29_sndset(saved):
        sfx(mem, e, 0x44)
    if mem[e["f666"]] != 0:
        put32(mem, slot + 0x0C, u32(mem, e["g684"]))
        put32(mem, slot, (0 - u32(mem, slot)) & 0xFFFFFFFF)
    if mem[e["f668"]] != 0:
        put32(mem, slot + 0x10, u32(mem, e["g688"]))
        put32(mem, slot + 4, (0 - u32(mem, slot + 4)) & 0xFFFFFFFF)
    return 0


def grant_clear(mem, slot, e):
    mem[slot + 0x18] = 0
    unqueue(mem, e["qtab"], e["t1tab"], mem[slot + 0x19])
    grant(mem, e)


def show_d29(mem, slot, e, label):
    print(
        f"    /* {label}: +0={u32(mem, slot):08x} +4={u32(mem, slot + 4):08x} +8={u32(mem, slot + 8):08x} +C={u32(mem, slot + 0x0C):08x}"
        f" +10={u32(mem, slot + 0x10):08x} +14={u32(mem, slot + 0x14):08x} +18={mem[slot + 0x18]:02x} +1a={mem[slot + 0x1A]:02x}"
        f" +36={mem[slot + 0x36]:02x} +56={mem[slot + 0x56]:02x} +57={mem[slot + 0x57]:02x} +58={mem[slot + 0x58]:02x} +59={mem[slot + 0x59]:02x}"
        f" +5a={u32(mem, slot + 0x5A):08x} +60={mem[slot + 0x60]:02x} +1e={u32(mem, slot + 0x1E):08x} +d2={u16(mem, slot + 0xD2):04x}"
        f" latch={mem[e['latch']]:02x} */"
    )


def d29_base(mem, e):
    put32(mem, e["tabe"], TABY)
    mem[TABY] = 0xFF
    mem[SCRX] = 0x00
    mem[SCRX + 1] = 0xFF


def d29_poke_miss(mem, e, flag):
    put32(mem, e["c5et"] + (flag & 0xFF) * 4, TABM)
    put16(mem, TABM, 0x100)
    put16(mem, TABM + 2, 0x100)
    put16(mem, TABM + 4, 0x100)
    for o, v in (
        (6, 16),
        (7, 24),
        (8, 16),
        (9, 24),
        (0xA, 16),
        (0xB, 24),
        (0xC, 0),
        (0xD, 0),
        (0xE, 0),
    ):
        mem[TABM + o] = v
    put16(mem, TABM + 0x10, 0x900)
    put16(mem, TABM + 0x12, 0x100)
    put16(mem, TABM + 0x14, 0x100)
    for o, v in (
        (0x16, 16),
        (0x17, 24),
        (0x18, 16),
        (0x19, 24),
        (0x1A, 16),
        (0x1B, 24),
    ):
        mem[TABM + o] = v


def d0():
    # D0: cleared record is skipped, slot byte stays 0.
    print("    /* D0: 29cce skip */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d0 skip", "mem[SLOT + 0x58] == 0")


def d1():
    # D1: $10 mark with the $43 tail sound.
    print("    /* D1: 29cce 10 mark */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x10
    put16(mem, RCT + 0x0C, 8)
    put16(mem, RCT + 0x10, 8)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D1 slot")
    ck("d1 mark", "mem[SLOT + 0x58] == 0x10 && mem[SLOT + 0x59] == 0xFF")
    ck("d1 tail", "mem[LATCH] == 0x43")


def d2():
    # D2: $05 metric hit sets both flags and $42.
    print("    /* D2: 29cce 05 metric */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 5
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d2 flags", "mem[F666] == 1 && mem[F668] == 1")
    ck("d2 latch", "mem[LATCH] == 0x42")


def d3():
    # D3: $0A with +0x1A clear only publishes.
    print("    /* D3: 29cce 0A publish */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0A
    put32(mem, e["g684"], 0x11111111)
    put32(mem, e["g688"], 0x22222222)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck(
        "d3 pub",
        "get32(mem, SLOT + 0x0C) == 0x11111111u && get32(mem, SLOT + 0x10) == 0x22222222u",
    )


def d4():
    # D4: $0A full plant with the twin RNG draws.
    print("    /* D4: 29cce 0A plant */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0A
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x3E, 0x0E90)
    put32(mem, RCT + 0x46, 0x0E90)
    put32(mem, RCT + 0x0C, 0x00050000)
    put32(mem, RCT + 0x10, 0x00060000)
    put32(mem, SLOT + 0x14, 0x00900000)
    put32(mem, SLOT + 8, 0)
    put16(mem, e["cnt"], 1)
    put16(mem, e["randst"], 0x1234)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D4 slot")
    ck(
        "d4 pub",
        "get32(mem, SLOT + 0x0C) == 0x00050000u && get32(mem, SLOT + 0x10) == 0x00060000u",
    )
    ck(
        "d4 vel",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )
    ck(
        "d4 misc",
        "mem[SLOT + 0x36] == 2 && mem[SLOT + 0x1A] == 3 && mem[SLOT + 0x58] == 0x0A && mem[SLOT + 0x59] == 0x0F",
    )
    ck("d4 script", f"get32(mem, RCT + 0x36) == 0x{u32(mem, RCT + 0x36):04X}u")
    ck("d4 latch", "mem[LATCH] == 0x3B")


def d5():
    # D5: $0A level-2 id hit zeroes the velocities.
    print("    /* D5: 29cce 0A level */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0A
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x3E, 0x0E90)
    put32(mem, RCT + 0x46, 0x0E90)
    put16(mem, e["cnt396"], 2)
    put32(mem, e["eff6"] + 4, ENT2)
    mem[ENT2 + 0x18] = 1
    mem[ENT2 + 0x58] = 0x0A
    put32(mem, e["g684"], 0x11111111)
    put32(mem, e["g688"], 0x22222222)
    put32(mem, e["g68C"], 0x33333333)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 4, 6)
    put16(mem, e["randst"], 0x1234)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d5 vel", "get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0")
    ck(
        "d5 pub",
        "get32(mem, SLOT + 0x0C) == 0x11111111u && get32(mem, SLOT + 0x10) == 0x22222222u && get32(mem, SLOT + 0x14) == 0x33333333u",
    )
    ck("d5 rand", "get16(mem, RST) == 0x1234u")


def d6():
    # D6: $0B inner spawn-4 through the setup chain.
    print("    /* D6: 29cce 0B spawn */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0B
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x46, 0x22016)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D6 slot")
    ck(
        "d6 spawn",
        "mem[SLOT + 0x57] == 0x65 && mem[SLOT + 0x1A] == 4 && get16(mem, SLOT + 0xD2) == 1u",
    )
    ck("d6 latch", "mem[LATCH] == 0x3C")
    ck(
        "d6 setup",
        f"get32(mem, SLOT + 0x0C) == 0x{u32(mem, SLOT + 0x0C):08X}u && get32(mem, SLOT + 0x10) == 0x{u32(mem, SLOT + 0x10):08X}u && get32(mem, SLOT + 0x14) == 0 && mem[SLOT + 0x1B] == 0",
    )
    ck(
        "d6 vel",
        "get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0 && get32(mem, SLOT + 8) == 0",
    )
    ck("d6 scroll", f"get32(mem, SLOT + 0x1E) == 0x{u32(mem, SLOT + 0x1E):08X}u")


def d7():
    # D7: $0B steering fold into the velocities.
    print("    /* D7: 29cce 0B steer */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0B
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x46, 0x22016)
    put16(mem, RCT + 0x0C, 20)
    put16(mem, RCT + 0x10, 0xFFF4)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D7 slot")
    ck(
        "d7 steer",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0",
    )


def d8():
    # D8: $0B center plants mode 10 and the id byte.
    print("    /* D8: 29cce 0B center */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0B
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x46, 0x22016)
    put16(mem, RCT + 0x10, 0xFFF4)
    mem[RCT + 0x19] = 0x09
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck(
        "d8 center",
        "mem[SLOT + 0x1A] == 10 && mem[SLOT + 0x57] == 0x20 && mem[SLOT + 0x58] == 0x09",
    )


def d9():
    # D9: $0C negated projection with the script plant.
    print("    /* D9: 29cce 0C project */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0C
    mem[RCT + 0x1A] = 2
    put16(mem, RCT + 0x0C, 1)
    put16(mem, RCT + 0x10, 1)
    put32(mem, RCT + 0x3E, A5P)
    put32(mem, A5P, A1P)
    mem[A1P + 4] = 0
    mem[A1P + 5] = 0
    mem[A1P + 6] = 0xFD
    mem[A1P + 7] = 0xFD
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D9 slot")
    ck(
        "d9 proj",
        f"get32(mem, SLOT) == 0x{u32(mem, SLOT):08X}u && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )
    ck(
        "d9 plant",
        f"get32(mem, SLOT + 0x5A) == 0x{u32(mem, SLOT + 0x5A):04X}u && mem[SLOT + 0x57] == 0x3C && mem[SLOT + 0x56] == 0 && mem[SLOT + 0x1A] == 0x24",
    )
    ck(
        "d9 latch",
        "mem[LATCH] == 0x39 && mem[SLOT + 0x5F] == 0 && mem[SLOT + 0x60] == 2",
    )


def d10():
    # D10: $0D inner spawn-4 through the setup chain.
    print("    /* D10: 29cce 0D spawn */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0D
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x46, 0x220A6)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D10 slot")
    ck(
        "d10 spawn",
        "mem[SLOT + 0x57] == 0x65 && mem[SLOT + 0x1A] == 4 && get16(mem, SLOT + 0xD2) == 1u",
    )
    ck("d10 latch", "mem[LATCH] == 0x3C")


def d11():
    # D11: $0D steering fold into the velocities.
    print("    /* D11: 29cce 0D steer */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0D
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x46, 0x220A6)
    put16(mem, RCT + 0x0C, 0xFFF4)
    put16(mem, RCT + 0x10, 20)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D11 slot")
    ck(
        "d11 steer",
        f"get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0x{u32(mem, SLOT + 4):08X}u",
    )


def d12():
    # D12: $12 player arm with the proximity plant.
    print("    /* D12: 29cce 12 player */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x12
    put16(mem, e["g694"], 0x3F50)
    put16(mem, e["cnt"], 1)
    mem[e["disq"]] = 0
    got = d29(mem, BASE0, e)
    assert got == 0, got
    show_d29(mem, BASE0, e, "D12 slot")
    ck(
        "d12 pub",
        "get32(mem, BASE0 + 0x0C) == 0x20C0000u && get32(mem, BASE0 + 0x10) == 0x2640000u && get32(mem, BASE0 + 0x14) == 0",
    )
    ck("d12 vel", "get32(mem, BASE0) == 0x40000u && get32(mem, BASE0 + 4) == 0")
    ck(
        "d12 mode",
        "mem[BASE0 + 0x36] == 0 && mem[BASE0 + 0x59] == 0x12 && mem[BASE0 + 0x58] == 0x12 && mem[BASE0 + 0x1A] == 3",
    )
    ck("d12 latch", "mem[LATCH] == 0x35")


def d13():
    # D13: $12 stranger arm runs the killslot clear.
    print("    /* D13: 29cce 12 kill */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x12
    put16(mem, e["g694"], 0x3F50)
    mem[SLOT + 0x18] = 1
    mem[e["qtab"]] = 0xFF
    put16(mem, e["cnt396"], 0)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d13 clear", "mem[SLOT + 0x18] == 0")
    ck(
        "d13 tail",
        "mem[SLOT + 0x58] == 0x12 && mem[SLOT + 0x59] == 0xFF && mem[LATCH] == 0xFF",
    )


def d14():
    # D14: $13 proximity arm with a miss on the scan.
    print("    /* D14: 29cce 13 prox */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x13
    put16(mem, e["cnt"], 1)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D14 slot")
    ck(
        "d14 pub",
        "get32(mem, SLOT + 0x0C) == 0x29C0000u && get32(mem, SLOT + 0x10) == 0x2E40000u && get32(mem, SLOT + 0x14) == 0",
    )
    ck("d14 vel", "get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0x40000u")
    ck(
        "d14 mode",
        "mem[SLOT + 0x59] == 0x12 && mem[SLOT + 0x58] == 0x13 && mem[SLOT + 0x1A] == 3",
    )
    ck("d14 latch", "mem[LATCH] == 0x35")


def d15():
    # D15: $13 gate diverts to a missing $1CD00 box.
    print("    /* D15: 29cce 13 cd00 */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x13
    put16(mem, RCT + 0x10, 8)
    d29_poke_miss(mem, e, 2)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 4, 6)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck(
        "d15 pass",
        "get32(mem, SLOT) == 5u && get32(mem, SLOT + 4) == 6u && mem[SLOT + 0x58] == 0",
    )


def d16():
    # D16: $15 gate diverts to a missing $1CD00 box.
    print("    /* D16: 29cce 15 cd00 */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x15
    d29_poke_miss(mem, e, 1)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 4, 6)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck(
        "d16 pass",
        "get32(mem, SLOT) == 5u && get32(mem, SLOT + 4) == 6u && mem[SLOT + 0x58] == 0",
    )


def d17():
    # D17: $1A inner sound sets both flags.
    print("    /* D17: 29cce 1A sound */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x1A
    put16(mem, RCT + 0x0C, 0xFFFB)
    put16(mem, RCT + 0x10, 0xFFF9)
    put32(mem, SLOT + 4, 0xFFFFFFFF)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d17 flags", "mem[F666] == 1 && mem[F668] == 1")
    ck("d17 latch", "mem[LATCH] == 0x42")


def d18():
    # D18: $1B outer-only sound skips the x flag.
    print("    /* D18: 29cce 1B sound */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x1B
    put16(mem, RCT + 0x10, 0xFFFB)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d18 flags", "mem[F668] == 1 && mem[F666] == 0")
    ck("d18 latch", "mem[LATCH] == 0x42")


def d19():
    # D19: $20 zero-velocity arm with the mark bytes.
    print("    /* D19: 29cce 20 zero */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x20
    put16(mem, RCT + 0x0C, 8)
    put16(mem, RCT + 0x10, 8)
    put16(mem, e["g694"], 0x3FA0)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 4, 6)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d19 zero", "get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0")
    ck("d19 mark", "mem[SLOT + 0x58] == 0x20 && mem[SLOT + 0x59] == 0xFF")


def d20():
    # D20: $22 first arm bumps and zeroes.
    print("    /* D20: 29cce 22 bump */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x22
    put16(mem, RCT + 0x0C, 8)
    put16(mem, RCT + 0x10, 8)
    put16(mem, e["g694"], 0x3F95)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 4, 6)
    put32(mem, SLOT + 8, 0x1000)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d20 bump", "get32(mem, SLOT + 8) == 0xA000u")
    ck(
        "d20 zero",
        "get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0 && mem[SLOT + 0x36] == 2",
    )
    ck("d20 quiet", "mem[LATCH] == 0xFF")


def d21():
    # D21: $22 RNG arm with a miss on the scan.
    print("    /* D21: 29cce 22 rng */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x22
    put16(mem, RCT + 0x0C, 8)
    put16(mem, RCT + 0x10, 8)
    put16(mem, e["randst"], 0)
    put32(mem, e["g68C"], 0x00500000)
    put16(mem, e["cnt"], 1)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D21 slot")
    ck(
        "d21 pub",
        "get32(mem, SLOT + 0x0C) == 0x2AC0000u && get32(mem, SLOT + 0x10) == 0x2B00000u && get32(mem, SLOT + 0x14) == 0",
    )
    ck("d21 gnd", "get32(mem, G68C) == 0")
    ck(
        "d21 mode",
        "mem[SLOT + 0x36] == 0 && mem[SLOT + 0x59] == 0x12 && mem[SLOT + 0x58] == 0x22 && mem[SLOT + 0x1A] == 3",
    )
    ck("d21 latch", "mem[LATCH] == 0x36")


def d22():
    # D22: $2D mark with a matching height long.
    print("    /* D22: 29cce 2D mark */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x2D
    put16(mem, RCT + 0x0C, 8)
    put16(mem, RCT + 0x10, 8)
    put32(mem, RCT + 0x14, 0x5A5A5A5A)
    put32(mem, SLOT + 0x14, 0x5A5A5A5A)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d22 mark", "mem[SLOT + 0x58] == 0x2D && mem[SLOT + 0x59] == 0xFF")


def d23():
    # D23: the break exits to the $44 tail and fold.
    print("    /* D23: 29cce break */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    e["nrec"] = 2
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x0D
    mem[RCT + 0x1A] = 1
    put32(mem, RCT + 0x46, 0x220A6)
    put16(mem, RCT + 0x0C, 0xFFF4)
    put16(mem, RCT + 0x10, 5)
    mem[RCT + 0x19] = 0x07
    mem[RCT + 0x56 + 0x18] = 1
    mem[RCT + 0x56 + 0x1F] = 0x10
    put16(mem, RCT + 0x56 + 0x0C, 8)
    put16(mem, RCT + 0x56 + 0x10, 8)
    mem[SLOT + 0x58] = 0x10
    mem[e["f666"]] = 1
    put32(mem, e["g684"], 0x11111111)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 0x10, 0x22222222)
    put32(mem, SLOT + 4, 6)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D23 slot")
    ck(
        "d23 break",
        "mem[SLOT + 0x58] == 0x07 && mem[SLOT + 0x1A] == 10 && mem[SLOT + 0x57] == 0x20",
    )
    ck("d23 tail", "mem[LATCH] == 0x44")
    ck(
        "d23 fold",
        "get32(mem, SLOT + 0x0C) == 0x11111111u && get32(mem, SLOT) == 0xFFFFFFFBu",
    )
    ck(
        "d23 keep",
        "get32(mem, SLOT + 0x10) == 0x22222222u && get32(mem, SLOT + 4) == 6u",
    )


def d24():
    # D24: $25 RNG arm with a miss on the scan.
    print("    /* D24: 29cce 25 rng */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x25
    put16(mem, e["randst"], 0)
    put16(mem, e["cnt"], 1)
    mem[e["disq"]] = 0
    got = d29(mem, SLOT, e)
    assert got == 0, got
    show_d29(mem, SLOT, e, "D24 slot")
    ck(
        "d24 pub",
        "get32(mem, SLOT + 0x0C) == 0xF00000u && get32(mem, SLOT + 0x10) == 0x1400000u && get32(mem, SLOT + 0x14) == 0",
    )
    ck("d24 vel", "get32(mem, SLOT) == 0x40000u && get32(mem, SLOT + 4) == 0")
    ck(
        "d24 mode",
        "mem[SLOT + 0x36] == 0 && mem[SLOT + 0x59] == 0x12 && mem[SLOT + 0x58] == 0x25 && mem[SLOT + 0x1A] == 3",
    )
    ck("d24 latch", "mem[LATCH] == 0x35")


def d25():
    # D25: $21 gate diverts to a missing $1CD00 box.
    print("    /* D25: 29cce 21 cd00 */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x21
    put16(mem, RCT + 0x0C, 8)
    put16(mem, RCT + 0x10, 8)
    d29_poke_miss(mem, e, 4)
    put32(mem, SLOT, 5)
    put32(mem, SLOT + 4, 6)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck(
        "d25 pass",
        "get32(mem, SLOT) == 5u && get32(mem, SLOT + 4) == 6u && mem[SLOT + 0x58] == 0",
    )


def d26():
    # D26: $17 mark on an exact tile column.
    print("    /* D26: 29cce 17 mark */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x17
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d26 mark", "mem[SLOT + 0x58] == 0x17 && mem[SLOT + 0x59] == 0xFF")


def d27():
    # D27: $32 mark without a height check.
    print("    /* D27: 29cce 32 mark */")
    mem, e = d29_fresh()
    d29_base(mem, e)
    mem[RCT + 0x18] = 1
    mem[RCT + 0x1F] = 0x32
    put16(mem, RCT + 0x0C, 8)
    put16(mem, RCT + 0x10, 8)
    got = d29(mem, SLOT, e)
    assert got == 0, got
    ck("d27 mark", "mem[SLOT + 0x58] == 0x32 && mem[SLOT + 0x59] == 0xFF")


def v_d29():
    d0()
    d1()
    d2()
    d3()
    d4()
    d5()
    d6()
    d7()
    d8()
    d9()
    d10()
    d11()
    d12()
    d13()
    d14()
    d15()
    d16()
    d17()
    d18()
    d19()
    d20()
    d21()
    d22()
    d23()
    d24()
    d25()
    d26()
    d27()


if __name__ == "__main__":
    print("    /* generated by tests/models/t6g_model.py */")
    mem, e = fresh()
    v_copy(mem, e)
    v_abs()
    v_rand()
    v_near()
    v_bc88()
    v_cd00()
    v_d29()
    v_1881c()
    v_175c8()
    v_25e7c()
    v_25df6()
