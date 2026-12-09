#!/usr/bin/env python3
"""Cross-model for dchain: the display-builder chain behind $1BAB2.

Covers $1BB08 (X/Y publish plus $1BB50 quantize, no Z, no
rebuild) and $1BBAA (slot-loop guard leaf). Written from the
Ghidra disassembly plus live Phosphor reads of the ROM
tables: a second transcription by the same author that
catches slips, not shared misreadings.

Table bytes below are live reads off marblemadness,
cross-checked against atari-assets/marble_program.bin:

  $24A9A: FF (state-0 list empty)
  $24A9C: 09 0A FF (state-1 list)
  $24AA0: 06 07 08 FF (state-2 list)
  $24AA4: 07 08 0A FF (state-3 list)
  $24AA8: 14 FF (state-4 list)
  $24AAA: 08 09 FF (state-5 list)
  $24A94 thresholds: 00 C8 AF 96 7D 64
  $13176 jump words: 002E 0060 00AE 000A 0052

Usage: python3 dchain_model.py  (prints vectors as C checks)
"""

MEMSZ = 0x2000

SLOT = 0x0100
G690 = 0x0200
G692 = 0x0202
G696 = 0x0206
G698 = 0x0208
G69E = 0x020E
G6A0 = 0x0210
G6A2 = 0x0212
THRESH = 0x0300
CLASSES = 0x0310
LIST = 0x0320
LIST2 = 0x0330
SBASE = 0x0400
STATE = 0x0500
FLAG = 0x0502
COUNT = 0x0504
CMP = 0x0506

STRIDE = 0xE2  # player slot stride
SIGN16 = 0x8000  # word reads at/above this are negative
OFF_1B = 0x1B  # slot class byte
OFF_6A = 0x6A  # slot guard word
OFF_CB = 0xCB  # planted mark byte
NONE_B = 0xFF  # ROM -1 list terminator
WIN_LO = 2  # guard word clears this signed bound
WIN_HI = 7  # guard word sits under this signed bound


def u16(mem, a):
    return (mem[a] << 8) | mem[a + 1]


def s16(mem, a):
    v = u16(mem, a)
    return v - 0x10000 if v >= SIGN16 else v


def put16(mem, a, v):
    mem[a] = (v >> 8) & 0xFF
    mem[a + 1] = v & 0xFF


def put32(mem, a, v):
    mem[a] = (v >> 24) & 0xFF
    mem[a + 1] = (v >> 16) & 0xFF
    mem[a + 2] = (v >> 8) & 0xFF
    mem[a + 3] = v & 0xFF


def u32(mem, a):
    return (mem[a] << 24) | (mem[a + 1] << 16) | (mem[a + 2] << 8) | mem[a + 3]


# $1BB08: copy slot +0x0C/+0x10 into the shared words, then
# quantize exactly like $1BB50 (fx/fy low 3 bits, tile
# indices shifted right 3, slope when fx <= fy).
def pubxy(mem, slot, e):
    x = s16(mem, slot + 0x0C)
    y = s16(mem, slot + 0x10)
    put16(mem, e["g690"], x & 0xFFFF)
    put16(mem, e["g692"], y & 0xFFFF)
    fx = x & 7
    fy = y & 7
    put16(mem, e["g69e"], fx)
    put16(mem, e["g6a0"], fy)
    put16(mem, e["g696"], (x >> 3) & 0xFFFF)
    put16(mem, e["g698"], (y >> 3) & 0xFFFF)
    put16(mem, e["g6a2"], 1 if fx <= fy else 0)


# $1BBAA: slot-loop guard. All compares follow the
# disassembly: the threshold gate is unsigned, the +0x6A
# window is a signed 2 < w < 7, the class scan runs to the
# -1 terminator, and both slot loops are trip counts over
# the count word (counts past a byte wrap hang the ROM, so
# the port iterates the count and terminates instead).
def guard(mem, t):
    state = s16(mem, t["state"])
    if mem[t["flag"]] == 0:
        return
    if mem[t["thresh"] + (state & 0xFFFF)] <= mem[t["cmp"]]:
        return
    head = u32(mem, t["classes"] + (state * 4 & 0xFFFF))
    if mem[head] == NONE_B:
        return
    n = s16(mem, t["count"])
    n = n if n > 0 else 0
    fired = False
    for i in range(n):
        s = t["base"] + i * STRIDE
        if mem[s + 0x18] != 1 or mem[s + 0x1A] != 0:
            continue
        if not WIN_LO < s16(mem, s + OFF_6A) < WIN_HI:
            continue
        q = head
        while mem[q] != NONE_B:
            if mem[q] == mem[s + OFF_1B]:
                fired = True
                break
            q += 1
    if not fired:
        return
    mem[t["flag"]] = 0
    for i in range(n):
        s = t["base"] + i * STRIDE
        if mem[s + 0x18] == 1:
            mem[s + OFF_CB] = 1


def fresh():
    return bytearray(MEMSZ)


def env():
    return {
        "g690": G690,
        "g692": G692,
        "g696": G696,
        "g698": G698,
        "g69e": G69E,
        "g6a0": G6A0,
        "g6a2": G6A2,
    }


def tab():
    return {
        "state": STATE,
        "flag": FLAG,
        "thresh": THRESH,
        "classes": CLASSES,
        "count": COUNT,
        "cmp": CMP,
        "base": SBASE,
    }


def poke_slots(mem, recs):
    for i, rec in enumerate(recs):
        s = SBASE + i * STRIDE
        mem[s + 0x18] = rec[0]
        mem[s + 0x1A] = rec[1]
        mem[s + OFF_1B] = rec[2]
        put16(mem, s + OFF_6A, rec[3])


def c8(v):
    return f"0x{v & 0xFF:02X}"


def c16(v):
    return f"0x{v & 0xFFFF:04X}"


def c32(v):
    return f"0x{v & 0xFFFFFFFF:08X}"


# Fixture addresses shared with test_dchain.c for $17934.
EFF6 = 0x0900
REC = 0x0920
REC2 = 0x0940
D62 = 0x0960
D92 = 0x0970
LST = 0x0980
LO = 0x09A0
HI = 0x09A2
E1A = 0x09B0
ENT = 0x0A00
DISP = 0x07F0
G462 = 0x0820
G466 = 0x0824
G472 = 0x0828
H97E = 0x082A
STW = 0x082C
G6A4 = 0x082E
G6A6 = 0x0830
PIB = 0x0838
PI = 0x0840
OUT = 0x0860
STP0 = 0x0888
STP1 = 0x08A0
NSLOTS = 0x08B8
BASE0 = 0x0C00
R2B = 0x0C40
R3B = 0x0C80
IDX = 0x08C0
C36 = 0x08C2
C38 = 0x08C6
C42 = 0x08CA
C2C = 0x08CE
OFF_19 = 0x19
OFF_20 = 0x20
SMAX_OFF = 0x18
R_LOW = 8  # anchor low window edge
R_HIGH = 0xE8  # anchor high window edge
PROX_R = 0x180  # $17CB8 radius argument
SIGN8 = 0x80  # byte reads at/above this are negative
STATE_4 = 4  # ground-proximity full window state
STATE_1 = 1  # ground-proximity class-0C window state
STATE_2 = 2  # ground-proximity wide-class window state
CLS_C = 0x0C  # state-1 window class
CLS_HI = 8  # state-2 window class bound
PROX_SHIFT = 3  # proximity tile-halfwidth cutoff


def wrap16(v):
    v &= 0xFFFF
    return v - 0x10000 if v >= SIGN16 else v


def qsplit(mem, dx, gx, gy):
    put16(mem, dx + 0x10, gx)
    put16(mem, dx + 0x12, gy)
    x = s16(mem, dx + 0x10)
    y = s16(mem, dx + 0x12)
    put16(mem, dx + 0x1E, x & 7)
    put16(mem, dx + 0x20, y & 7)
    put16(mem, dx + 0x16, (x >> 3) & 0xFFFF)
    put16(mem, dx + 0x18, (y >> 3) & 0xFFFF)
    put16(mem, dx + 0x22, 1 if (x & 7) <= (y & 7) else 0)


def prox_hit(mem, q, x, y, r):
    d6 = s16(mem, q + 0x0C) - x
    up = -d6 if d6 < 0 else d6
    if up >> PROX_SHIFT > PROX_SHIFT:
        return False
    d7 = s16(mem, q + 0x10) - y
    up = -d7 if d7 < 0 else d7
    if up >> PROX_SHIFT > PROX_SHIFT:
        return False
    d6 = -d6 if d6 < 0 else d6
    d7 = -d7 if d7 < 0 else d7
    lo = d6 * 16
    hi = d7 * 16
    m = hi + 3 * (lo >> 3) if lo > hi else lo + 3 * (hi >> 3)
    return (r & 0xFFFFFFFF) > m


def prox(mem, slot, pt, e):
    x, y, r = pt
    n = u16(mem, e["nslots"])
    for i in range(n):
        q = e["base0"] + i * STRIDE
        if q == slot or mem[q + 0x18] == 0:
            continue
        if prox_hit(mem, q, x, y, r):
            put32(mem, e["idx"], i)
            return 1
    for i in range(2):
        q = e["r2b"] + i * 0x7C
        if mem[q + 0x18] == 0:
            continue
        if prox_hit(mem, q, x, y, r):
            put32(mem, e["idx"], i)
            return 2
    for i in range(4):
        q = e["r3b"] + i * 0x60
        if mem[q + 0x18] == 0:
            continue
        if prox_hit(mem, q, x, y, r):
            put32(mem, e["idx"], i)
            return 4
    return 0


def ground(mem, e):
    c38 = u16(mem, e["c38"])
    c42 = u16(mem, e["c42"])
    c36 = u16(mem, e["c36"])
    c2c = u16(mem, e["c2c"])
    if s16(mem, e["g6a2"]) == 0:
        g4 = wrap16(s16(mem, c38) - s16(mem, c42))
        g6 = wrap16(s16(mem, c36) - s16(mem, c38))
    else:
        g4 = wrap16(s16(mem, c36) - s16(mem, c2c))
        g6 = wrap16(s16(mem, c2c) - s16(mem, c42))
    put16(mem, e["g6a4"], g4)
    put16(mem, e["g6a6"], g6)
    fx = s16(mem, e["fx"])
    fy = s16(mem, e["fy"])
    c13 = s16(mem, c42) << 16
    return ((g4 * fx + g6 * fy) * 0x2000 + c13) & 0xFFFFFFFF


def s_fold(mem, gx, gy, e):
    g = ground(mem, e)
    ghi = wrap16(g >> 16)
    avg = wrap16((gx + gy) >> 1)
    s = wrap16(ghi + s16(mem, e["h97e"]))
    s = wrap16(s + 0x54)
    return wrap16(s - avg)


def publish_pair(mem, e, b0, b1):
    gx = (mem[b0] * 8 + 4) & 0xFFFF
    gy = (mem[b1] * 8 + 4) & 0xFFFF
    put16(mem, e["g690"], gx)
    put16(mem, e["g692"], gy)
    qsplit(mem, e["disp"], gx, gy)
    return gx, gy


# $17934: publish-ground-proximity worker. The model runs
# the real quantize, the extent fold over the fixture
# (zero) cells, and the proximity scan over the fixture
# (empty) tables; the walker zero-fill and the prox miss
# are properties of those fixtures, already proven by the
# respawn suite, so this model pins the record select,
# the clamp, the state windows, the list scans, and the
# plant/fallback decisions.
def s8(v):
    return v - 0x100 if v >= SIGN8 else v


def gwindows(upper, state, cls, hi, lo):
    upper = hi if upper > hi else upper
    upper = lo if upper < lo else upper
    if state == STATE_4:
        return wrap16(upper + 0x20), wrap16(upper - 0x40)
    lower = wrap16(upper - 0x20)
    if state == STATE_1 and cls in (CLS_C, -1):
        return wrap16(upper + 0xA0), lower
    if state == STATE_2 and (cls > CLS_HI or cls == -1):
        return wrap16(upper + 0xA0), lower
    return wrap16(upper + 0x40), lower


def gentry(mem, slot, e, a3):
    gx, gy = publish_pair(mem, e, a3, a3 + 1)
    return gx, gy, s_fold(mem, gx, gy, e)


def gplant(mem, e, a3, gx, gy):
    put32(mem, e["g462"], gx)
    put32(mem, e["g466"], gy)
    mem[e["g472"]] = mem[a3 + 2]


def gloop1(mem, slot, e, a3, cw):
    rcls, upper, lower = cw
    while mem[a3] != NONE_B:
        if mem[a3 + 2] == rcls:
            gx, gy, s = gentry(mem, slot, e, a3)
            pt = (gx, gy, PROX_R)
            if prox(mem, slot, pt, e) == 0 and s < upper and lower < s:
                gplant(mem, e, a3, gx, gy)
                upper = s
        a3 += 4
    return upper


def gloop2(mem, slot, e, a3, st):
    upper, lower, head = st
    la = 0
    l10 = 0
    cl = 0
    while mem[a3] != NONE_B:
        hit = False
        q = head
        while mem[q] != NONE_B:
            if mem[a3 + 2] == mem[q]:
                hit = True
                break
            q += 1
        gx, gy, s = gentry(mem, slot, e, a3)
        if la == 0 and s < R_HIGH and R_LOW < s:
            la = gx
            l10 = gy
            cl = mem[a3 + 2]
        pt = (gx, gy, PROX_R)
        if prox(mem, slot, pt, e) == 0 and s < upper and lower < s and hit:
            gplant(mem, e, a3, gx, gy)
            upper = s
        a3 += 4
    if u32(mem, e["g462"]) == 0:
        put32(mem, e["g462"], la)
        put32(mem, e["g466"], l10)
        mem[e["g472"]] = cl
    return upper


def gprox(mem, slot, e):
    idx = 1 - s8(mem[slot + OFF_19])
    rec = u32(mem, e["eff6"] + (idx * 4 & 0xFFFFFFFF))
    state = s16(mem, e["state"])
    cls = s8(mem[rec + OFF_1B])
    upper = wrap16(s16(mem, rec + OFF_20))
    hi = s16(mem, e["hi"])
    lo = s16(mem, e["lo"])
    upper, lower = gwindows(upper, state, cls, hi, lo)
    lp = e["d92"] if mem[slot + OFF_19] != 0 else e["d62"]
    head = u32(mem, lp + (state * 4 & 0xFFFF))
    found = False
    q = head
    while mem[q] != NONE_B:
        if mem[q] == mem[rec + OFF_1B]:
            found = True
            break
        q += 1
    put32(mem, e["g462"], 0)
    put32(mem, e["g466"], 0)
    mem[e["g472"]] = NONE_B
    if found:
        a3 = u32(mem, e["e1a"] + (state * 4 & 0xFFFF))
        cw = (mem[rec + OFF_1B], upper, lower)
        upper = gloop1(mem, slot, e, a3, cw)
    if mem[e["g472"]] == NONE_B:
        a3 = u32(mem, e["e1a"] + (state * 4 & 0xFFFF))
        gloop2(mem, slot, e, a3, (upper, lower, head))


def genv():
    return {
        "g462": G462,
        "g466": G466,
        "g472": G472,
        "g690": DISP + 0x10,
        "g692": DISP + 0x12,
        "disp": DISP,
        "h97e": H97E,
        "state": STW,
        "nslots": NSLOTS,
        "base0": BASE0,
        "r2b": R2B,
        "r3b": R3B,
        "idx": IDX,
        "c36": C36,
        "c38": C38,
        "c42": C42,
        "c2c": C2C,
        "g6a2": DISP + 0x22,
        "g6a4": G6A4,
        "g6a6": G6A6,
        "fx": DISP + 0x1E,
        "fy": DISP + 0x20,
        "eff6": EFF6,
        "d62": D62,
        "d92": D92,
        "lo": LO,
        "hi": HI,
        "e1a": E1A,
    }


def gbase(mem):
    put16(mem, LO, 0x48)
    put16(mem, HI, 0xA8)
    put16(mem, H97E, 0x80)
    put16(mem, STW, 4)
    put32(mem, EFF6, REC2)
    put32(mem, EFF6 + 4, REC)
    put32(mem, PIB, PI)
    put16(mem, PI + SMAX_OFF, 0)
    put32(mem, NSLOTS, 0)
    put32(mem, C36, OUT)
    put32(mem, C38, OUT)
    put32(mem, C42, OUT)
    put32(mem, C2C, OUT)


def gslot(mem, sid):
    mem[SLOT + OFF_19] = sid


def grec(mem, cls, w):
    mem[REC + OFF_1B] = cls
    put16(mem, REC + OFF_20, w)
    mem[REC2 + OFF_1B] = 0x0C
    put16(mem, REC2 + OFF_20, w)


def glist(mem, base, off, bs):
    put32(mem, base + off, LST)
    for i, b in enumerate(bs):
        mem[LST + i] = b
    mem[LST + len(bs)] = NONE_B


def gent(mem, base, off, es):
    put32(mem, base + off, ENT)
    for i, ex in enumerate(es):
        for j, b in enumerate(ex):
            mem[ENT + i * 4 + j] = b
    mem[ENT + len(es) * 4] = NONE_B


# C1: state-4 loop-1 double plant, strict shrink.
m = fresh()
gbase(m)
gslot(m, 0)
grec(m, 0x06, 0x60)
glist(m, D62, 16, [0x06])
gent(m, E1A, 16, [(0x16, 0x0A, 0x06, 0x00), (0x16, 0x0F, 0x06, 0x00)])
gprox(m, SLOT, genv())
print("C1", c32(u32(m, G462)), c32(u32(m, G466)), c8(m[G472]))

# C2: loop-2 anchor plus fallback fill.
m = fresh()
gbase(m)
gslot(m, 0)
grec(m, 0x00, 0x60)
glist(m, D62, 16, [0x06])
gent(m, E1A, 16, [(0x10, 0x10, 0x09, 0x00)])
gprox(m, SLOT, genv())
print("C2", c32(u32(m, G462)), c32(u32(m, G466)), c8(m[G472]))

# C3: loop-2 table plant through the list hit.
m = fresh()
gbase(m)
gslot(m, 0)
grec(m, 0x00, 0x60)
glist(m, D62, 16, [0x06])
gent(m, E1A, 16, [(0x10, 0x10, 0x06, 0x00)])
gprox(m, SLOT, genv())
print("C3", c32(u32(m, G462)), c32(u32(m, G466)), c8(m[G472]))

# C4: state-1 class arm with the $24292 select.
m = fresh()
gbase(m)
put16(m, STW, 1)
gslot(m, 1)
grec(m, 0x00, 0x60)
glist(m, D92, 4, [0x0C])
gent(m, E1A, 4, [(0x16, 0x0A, 0x0C, 0x00)])
gprox(m, SLOT, genv())
print("C4", c32(u32(m, G462)), c32(u32(m, G466)), c8(m[G472]))

# C5: state-0 else arm with the $24262 select.
m = fresh()
gbase(m)
put16(m, STW, 0)
gslot(m, 0)
grec(m, 0x05, 0x60)
glist(m, D62, 0, [0x05])
gent(m, E1A, 0, [(0x16, 0x0A, 0x05, 0x00)])
gprox(m, SLOT, genv())
print("C5", c32(u32(m, G462)), c32(u32(m, G466)), c8(m[G472]))

# C6: state-2 class arm.
m = fresh()
gbase(m)
put16(m, STW, 2)
gslot(m, 0)
grec(m, 0x09, 0x60)
glist(m, D62, 8, [0x09])
gent(m, E1A, 8, [(0x16, 0x0A, 0x09, 0x00)])
gprox(m, SLOT, genv())
print("C6", c32(u32(m, G462)), c32(u32(m, G466)), c8(m[G472]))


# B1: mixed signs, slope set.
m = fresh()
put16(m, SLOT + 0x0C, 0x1234)
put16(m, SLOT + 0x10, 0xFFEC)
pubxy(m, SLOT, env())
print(
    "B1",
    c16(u16(m, G690)),
    c16(u16(m, G692)),
    c16(u16(m, G69E)),
    c16(u16(m, G6A0)),
    c16(u16(m, G696)),
    c16(u16(m, G698)),
    c16(u16(m, G6A2)),
)

# B2: negative x, slope clear.
m = fresh()
put16(m, SLOT + 0x0C, 0xFFF7)
put16(m, SLOT + 0x10, 0x0008)
pubxy(m, SLOT, env())
print(
    "B2",
    c16(u16(m, G690)),
    c16(u16(m, G692)),
    c16(u16(m, G69E)),
    c16(u16(m, G6A0)),
    c16(u16(m, G696)),
    c16(u16(m, G698)),
    c16(u16(m, G6A2)),
)

# B3: small values, slope set on the tie.
m = fresh()
put16(m, SLOT + 0x0C, 0x0007)
put16(m, SLOT + 0x10, 0x0007)
pubxy(m, SLOT, env())
print(
    "B3",
    c16(u16(m, G690)),
    c16(u16(m, G692)),
    c16(u16(m, G69E)),
    c16(u16(m, G6A0)),
    c16(u16(m, G696)),
    c16(u16(m, G698)),
    c16(u16(m, G6A2)),
)


def base_fixture(mem):
    put16(mem, STATE, 1)
    mem[FLAG] = 1
    mem[THRESH + 1] = 0xC8
    mem[CMP] = 0
    put32(mem, CLASSES + 4, LIST)
    mem[LIST] = 0x09
    mem[LIST + 1] = 0x0A
    mem[LIST + 2] = 0xFF
    mem[LIST2] = 0xFF
    put16(mem, COUNT, 2)


# A1: fire with the sweep planting both live slots.
m = fresh()
base_fixture(m)
poke_slots(m, [(1, 0, 0x09, 5), (1, 0, 0x0B, 3)])
guard(m, tab())
print("A1", c8(m[FLAG]), c8(m[SBASE + OFF_CB]), c8(m[SBASE + STRIDE + OFF_CB]))

# A2: flag already clear, no touch.
m = fresh()
base_fixture(m)
m[FLAG] = 0
poke_slots(m, [(1, 0, 0x09, 5), (1, 0, 0x0A, 3)])
guard(m, tab())
print("A2", c8(m[FLAG]), c8(m[SBASE + OFF_CB]), c8(m[SBASE + STRIDE + OFF_CB]))

# A3: threshold gate fails unsigned (0x00 <= 0x00).
m = fresh()
base_fixture(m)
mem_thr = m
mem_thr[THRESH + 1] = 0x00
poke_slots(m, [(1, 0, 0x09, 5)])
guard(m, tab())
print("A3", c8(m[FLAG]), c8(m[SBASE + OFF_CB]))

# A4: empty class list.
m = fresh()
base_fixture(m)
put32(m, CLASSES + 4, LIST2)
poke_slots(m, [(1, 0, 0x09, 5)])
guard(m, tab())
print("A4", c8(m[FLAG]), c8(m[SBASE + OFF_CB]))

# A5: both bound edges miss (7 and 2).
m = fresh()
base_fixture(m)
poke_slots(m, [(1, 0, 0x09, 7), (1, 0, 0x0A, 2)])
guard(m, tab())
print("A5", c8(m[FLAG]), c8(m[SBASE + OFF_CB]), c8(m[SBASE + STRIDE + OFF_CB]))

# A6: dead slot and wrong mode never fire.
m = fresh()
base_fixture(m)
poke_slots(m, [(0, 0, 0x09, 5), (1, 3, 0x0A, 5)])
guard(m, tab())
print("A6", c8(m[FLAG]), c8(m[SBASE + OFF_CB]), c8(m[SBASE + STRIDE + OFF_CB]))

# A7: count 1 scans only the first slot.
m = fresh()
base_fixture(m)
put16(m, COUNT, 1)
poke_slots(m, [(1, 0, 0x0B, 5), (1, 0, 0x09, 5)])
guard(m, tab())
print("A7", c8(m[FLAG]), c8(m[SBASE + OFF_CB]), c8(m[SBASE + STRIDE + OFF_CB]))
