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
        raise AssertionError("spawn-4 needs rsetup")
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


if __name__ == "__main__":
    print("    /* generated by tests/models/t6g_model.py */")
    mem, e = fresh()
    v_copy(mem, e)
    v_abs()
    v_rand()
    v_near()
    v_bc88()
    v_cd00()
