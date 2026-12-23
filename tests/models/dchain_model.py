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

The $18FFA section needs the bounded RNG transcription,
which lives in rand_model.
"""

import rand_model as R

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
SIGN8 = 0x80  # byte reads at/above this are negative
S32_SIGN = 0x80000000  # long reads at/above this are negative
ED62_EMPTY = 0x1000  # height-table empty marker
GATE_ROW_MIN = 0x34  # sight gate needs this tile row or more
BOX_MIN_TILES = 4  # spawn box needs this height in tiles
KIND_REF = 2  # record-referenced sight walk
WIDE_CLASS = 2  # record class above this walks five rows
SEL_SECOND = 2  # second-sample height-table pair base
STD_ROWS = 3  # standard three-row walk
ROW_MAX = 0x24  # widest row window the walk scans


def u16(mem, a):
    return (mem[a] << 8) | mem[a + 1]


def s16(mem, a):
    v = u16(mem, a)
    return v - 0x10000 if v >= SIGN16 else v


def wrap16(v):
    v &= 0xFFFF
    return v - 0x10000 if v >= SIGN16 else v


def s8(v):
    return v - 0x100 if v >= SIGN8 else v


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


# Table ids shared with test_dchain.c for $150D0.
SEA2A = 0x0700
SEACA = 0x0620
SEAD2 = 0x0630
SEAF4 = 0x0670
SEABA = 0x0600
SEABF = 0x0608
SEAC4 = 0x0610
SROWS = 0x0800
SHED0A = 0x0200
SHEB3A = 0x0210
SHED36 = 0x0230
SHED62 = 0x0240
STILES = 0x0400
STERR = 0x0600
SCHAIN = 0x0300
SWBASE = 0x1000
SH417E = 0x0740
SH4182 = 0x0744
SH4176 = 0x0748
ST76E = 0x0760
SVAR = 0x08D6
SREC2 = 0x0940
SPC = 0x0A30


def be16(mem, a):
    return (mem[a] << 8) | mem[a + 1]


def be32(mem, a):
    return (mem[a] << 24) | (mem[a + 1] << 16) | (mem[a + 2] << 8) | mem[a + 3]


def sbase(mem, sums):
    mem[0x200 + 7] = 0x10
    mem[0x200 + 8] = 0x10
    mem[0x200 + 10] = 0x10
    put16(mem, 0x210 + 12, 0x20)
    put16(mem, 0x210 + 14, 0x30)
    mem[0x230 + 7] = 3
    mem[0x230 + 8] = 4
    mem[0x230 + 10] = 5
    put16(mem, 0x240 + 0x24, 0x50)
    put16(mem, 0x400 + 0x2CE, 0xF07F)
    put16(mem, 0x400 + 0x2C0, 0xF07F)
    put32(mem, 0x1000, 0x2C0)
    put32(mem, 0x1030, 0x12345678)
    put32(mem, 0x1040, 0xABCDEF01)
    put32(mem, 0x700, 0x800)
    put32(mem, 0x704, 0x800)
    put32(mem, 0x708, 0x800)
    put16(mem, 0x800, 1)
    put16(mem, 0x802, 0)
    put16(mem, 0x804, 0)
    put16(mem, 0x806, 3)
    put16(mem, 0x808, 0)
    put16(mem, 0x80A, 0x77)
    put16(mem, 0x80C, 0xFFFF)
    put16(mem, 0x810, 0)
    mem[0x600 + 2] = 0x15
    mem[0x600 + 3] = 0x15
    mem[0x600 + 4] = 0x15
    mem[0x620] = 1
    put32(mem, 0x904, 0xA00)
    put32(mem, 0x908, 0xA10)
    put32(mem, 0x90C, 0xA20)
    mem[0xA00] = 0x01
    mem[0xA10] = 0x01
    mem[0xA20] = 0x01
    put32(mem, 0x740, 0x760)
    put32(mem, 0x744, 0x760)
    mem[0x760] = 7
    put16(mem, 0x748, 0xF000)
    put16(mem, 0x74A, 0xF000)
    # The sight bound, now read from lvl + $18 rather than carried
    # as a field. "lvl" is 0 in this fixture, so it lands at $18 -
    # which is where the board's harvest accidentally read it.
    put16(mem, 0x18, 0x0040)
    sums[12] = 0x100
    sums[14] = 0x120


def senv(mem, sums):
    return {
        "mem": mem,
        "ea2a": SEA2A,
        "eaca": SEACA,
        "ead2": SEAD2,
        "eaf4": SEAF4,
        "eaba": SEABA,
        "eabf": SEABF,
        "eac4": SEAC4,
        "lvl": 0,
        "var45c": SVAR,
        "hed0a": SHED0A,
        "heb3a": SHEB3A,
        "hed36": SHED36,
        "hed62": SHED62,
        "tiles": STILES,
        "terrain": STERR,
        "chain": SCHAIN,
        "wbase": SWBASE,
        "sums": sums,
        "scroll": 0,
        "lvlscroll": 0,
        "opt394": 0,
        "s98a": 0,
        "h417e": SH417E,
        "h4182": SH4182,
        "h4176": SH4176,
        "g690": DISP + 0x10,
        "g692": DISP + 0x12,
        "h97e": H97E,
    }


def s16v(v):
    v &= 0xFFFF
    return v - 0x10000 if v >= SIGN16 else v


# Height lookup: sel picks the table pair (second-sample
# calls add SEL_SECOND), folding the old flag/parity pair
# which the body only ever used as a sum.
def sheight(mem, e, x, row, sel):
    # The bound is the word at lvl + $18, the record field $17806
    # compares against, not a table entry. Held separately it could
    # disagree with "lvl", and in every fixture it did.
    if s16v(x) >= s16(mem, e["lvl"] + 0x18):
        return 0
    s5 = (e["s98a"] + row) >> 1
    s3 = s5 + 2 + (0x16 if x & 1 else 0)
    b0 = mem[e["hed0a"] + s3]
    w1 = s16v(be16(mem, e["heb3a"] + (x & 0xFE)))
    addr = (e["wbase"] + b0 + w1) & 0xFFFFFFFF
    sh = mem[e["hed36"] + s3] & 0x3F
    v = be16(mem, e["tiles"] + ((be32(mem, addr) >> sh) & 0x7FE))
    while True:
        if v & 0xF000:
            break
        if (v & 0x0FFF) == 0:
            return 0
        if not (v & 0x0800):
            i = sel * 8
            b1 = mem[u32(mem, e["h417e"] + i) + v + e["terrain"]]
            b2 = mem[u32(mem, e["h4182"] + i) + v + e["terrain"]]
            b1 = max(b1, b2)
            if b1 == 0:
                return 0
            return wrap16(e["sums"][x] + b1 - 0x80)
        v = be16(mem, e["chain"] + (v & 0x7FE))
    if (be16(mem, e["h4176"] + sel * 2) & v & 0xF000) != 0:
        return wrap16(e["sums"][x] + (v & 0xFF7F) - 0x40)
    bs = s16v(be16(mem, e["hed62"] + ((v & 0xF80) >> 6)))
    if bs != ED62_EMPTY:
        return wrap16(e["sums"][x] + ((v & 0xFF7F) - 0x40) - bs)
    return 0


def semit(mem, cur, a, b, c):
    put16(mem, cur, a)
    put16(mem, cur + 2, b)
    put16(mem, cur + 4, c)
    return cur + 6


def spack(mem, slot, dst, e):
    gx = u16(mem, slot + 0x0C)
    gy = u16(mem, slot + 0x10)
    put16(mem, e["g690"], gx)
    put16(mem, e["g692"], gy)
    x = s16(mem, slot + 0x0C)
    y = s16(mem, slot + 0x10)
    hi = wrap16(y - x + 0x88)
    avg = (x + y) >> 1
    lo = wrap16(s16(mem, slot + 0x14) + s16(mem, e["h97e"]) + 0x54 - avg)
    put32(mem, dst, ((hi & 0xFFFF) << 16) | (lo & 0xFFFF))


def d150d(mem, slot, e):
    spack(mem, slot, slot + 0x28, e)
    return swalk(mem, slot, KIND_REF, None, e)


def d19e42(mem, slot, e):
    spack(mem, slot, slot + 0x20, e)
    cx = s8((s16(mem, slot + 0x0C) >> 3) & 0xFF)
    cy = s8((s16(mem, slot + 0x10) >> 3) & 0xFF)
    if cx in (0x39, 0x31, 0x29) and cy >= GATE_ROW_MIN:
        return swalk(mem, slot, 3, slot, e)
    for i in range(3):
        put16(mem, slot + 0x26 + i * 6, 0)
    return None


def spawn_noop(mem, slot, e):
    b = s8(mem[slot + 0x19])
    mem[e["scratch"]] = 0x0F
    mem[e["scratch"] + 1] = b & 0xFF
    r = u32(mem, (e["m16"] + (b & 0xFFFFFFFF) * 4) & 0xFFFFFFFF)
    if mem[r + 0x1A] == MODE_KILL:
        x = 0
        y = 0
        w = 0
        h = 0
    else:
        x = -4
        y = -4
        w = 8
        h = 8
    z = s16(mem, r + 0x14)
    put16(mem, e["scratch"] + 2, x & 0xFFFF)
    put16(mem, e["scratch"] + 4, y & 0xFFFF)
    put16(mem, e["scratch"] + 6, z & 0xFFFF)
    put16(mem, e["scratch"] + 8, (x + w) & 0xFFFF)
    put16(mem, e["scratch"] + 10, (y + h) & 0xFFFF)
    put16(mem, e["scratch"] + 12, z & 0xFFFF)


def d19a40_free(mem, e):
    for k in range(10):
        q = e["rec"] + k * 0x38
        if mem[q + 0x18] != 1:
            return q
    return None


def d19a40(mem, e):
    for pas in range(2):
        for pair in range(5):
            b0 = s8(mem[e["pairs"] + pair * 2])
            b1 = s8(mem[e["pairs"] + pair * 2 + 1])
            n = 0
            local = 0
            for k in range(10):
                q = e["rec"] + k * 0x38
                if mem[q + 0x18] == 1 and b0 == (s16(mem, q + 0x0C) >> 3):
                    n += 1
                    if n == 1:
                        local = k
            if n > pas:
                continue
            if n != 1:
                free = d19a40_free(mem, e)
                if free is None:
                    return
                slot = free
            else:
                btab = u32(mem, e["box"] + (local * 4 & 0xFFFFFFFF))
                if BOX_MIN_TILES > s16(mem, btab + 0x10) >> 3:
                    continue
                free = d19a40_free(mem, e)
                if free is None:
                    return
                slot = free
            mem[slot + 0x18] = 1
            mem[slot + 0x1A] = 1
            put32(mem, slot + 0x0C, ((b0 << 19) + 0x40000) & 0xFFFFFFFF)
            put32(mem, slot + 0x10, ((b1 << 19) + 0x40000) & 0xFFFFFFFF)
            put32(mem, slot + 0x14, 0x3FD80000)
            mem[slot + 0x24] = 0
            mem[slot + 0x1B] = 0
            mem[slot + 0x25] = 8
            put32(mem, slot + 0x1C, 0x224CA)
            put32(mem, slot + 0x04, 0xFFFC0000)
            d19e42(mem, slot, e)
            spawn_noop(mem, slot, e)
            if mem[e["dis"]] == 0:
                mem[e["latch"]] = u32(mem, e["snd"] + pair * 4) & 0xFF


def rand2(mem, e):
    st = u16(mem, e["randcell"])
    mask = 0xFFFF0000
    work = RAND_N
    while True:
        mixed = ((st & 0xFF) ^ ((st >> 8) & 0xFF)) & 0xFF
        if mixed == 0:
            mixed = RAND_SEED
        st = (((st << 1) & 0xFFFF) | ((mixed >> 6) & 1)) & 0xFFFF
        mask = ((mask << 1) | (mask >> 31)) & 0xFFFFFFFF
        shifted = work >> 1
        work = shifted
        if shifted == 0:
            break
    put16(mem, e["randcell"], st)
    result = (mask & 0xFFFF) & st
    while result >= RAND_N:
        result -= RAND_N
    return result


def rground0(mem, e):
    return 0


NEG1 = -1
NEG131072 = -0x20000
LINK_D6 = 0x224D6
LINK_E2 = 0x224E2
VEL_FC = 0xFFFC0000
VEL_FE = 0xFFFE0000
GATE_FLAG = 4
MODE_KILL = 2
RAND_N = 2
REARM_A = 4
REARM_B = 1
RAND_SEED = 0x40
LO_MASK = 7


def d19baa_reset(mem, e, r):
    q = e["rec"]
    found = True
    for _ in range(10):
        if (
            q != r
            and mem[q + 0x18] == 1
            and s16(mem, q + 0x0C) == s16(mem, r + 0x0C)
            and s16(mem, q + 0x10) < s16(mem, r + 0x10)
        ):
            found = False
            break
        q += 0x38
    put32(mem, r + 0x1C, LINK_D6)
    mem[r + 0x1A] = 0
    if mem[r + 0x1B] != 0:
        mem[r + 0x1B] = (mem[r + 0x1B] - 1) & 0xFF
    if mem[r + 0x1B] == 0:
        if s32(mem, r + 0x04) == NEG131072 and found:
            mem[r + 0x25] = 1
            put32(mem, r + 0x04, VEL_FC)
            mem[r + 0x1B] = (rand2(mem, e) + REARM_A) & 0xFF
        else:
            mem[r + 0x25] = 4
            put32(mem, r + 0x04, VEL_FE)
            mem[r + 0x1B] = (rand2(mem, e) + REARM_B) & 0xFF


def d19baa(mem, e):
    if u16(mem, e["lvl"]) != GATE_FLAG:
        return
    if mem[e["gate762"]] != 0 and (u32(mem, e["lo10"]) & LO_MASK) == 0:
        d19a40(mem, e)
    r = e["rec"]
    for _ in range(10):
        if mem[r + 0x18] != 0:
            mem[r + 0x24] = (mem[r + 0x24] + 1) & 0xFF
            if mem[r + 0x25] <= mem[r + 0x24]:
                mem[r + 0x24] = 0
                link = (u32(mem, r + 0x1C) + 4) & 0xFFFFFFFF
                put32(mem, r + 0x1C, link)
                if s32(mem, link) == NEG1 and mem[r + 0x1A] != MODE_KILL:
                    d19baa_reset(mem, e, r)
                elif s32(mem, link) == NEG1 and mem[r + 0x1A] == MODE_KILL:
                    mem[r + 0x18] = 0
            if mem[r + 0x1A] == 0:
                y = u32(mem, r + 0x10)
                put32(mem, r + 0x10, (u32(mem, r + 0x04) + y) & 0xFFFFFFFF)
                pubxy(mem, r, e)
                g = rground0(mem, e)
                if s32(mem, r + 0x14) < g:
                    put32(mem, r + 0x10, y & 0xFFFC0000)
                    put32(mem, r + 0x1C, LINK_E2)
                    mem[r + 0x24] = 0
                    mem[r + 0x25] = 1
                    mem[r + 0x1A] = 2
            d19e42(mem, r, e)
        r += 0x38


def swalk_zero(mem, slot, kind, rec):
    if kind == KIND_REF:
        cur = slot + 0x2C
        zeros = 5
    else:
        cur = rec + 0x26
        zeros = 3
    for _ in range(zeros):
        cur = semit(mem, cur, 0, 0, 0)
    return cur


def swalk_head(mem, slot, kind, rec, e):
    cur = swalk_zero(mem, slot, kind, rec)
    if kind == KIND_REF:
        ref = u32(mem, slot + 0x58)
        pc = u32(mem, ref)
        count = 3
        if mem[pc + 2] > WIDE_CLASS:
            count = 5
        s7base = wrap16(s8(mem[pc + 3]) << 3)
        s8v = wrap16(s16(mem, slot + 0x28) + s8(mem[pc]))
        local = wrap16(s16(mem, slot + 0x2A) + s8(mem[pc + 1]))
    else:
        count = 3
        s7base = 0x10
        s8v = wrap16(s16(mem, rec + 0x20) + 3)
        local = wrap16(s16(mem, rec + 0x22) - 8)
    sx = s32(mem, slot + 0x0C)
    sy = s32(mem, slot + 0x10)
    s7 = s16v(local) + s7base
    x19 = sx >> 19
    y19 = sy >> 19
    xysum = ((sx & 0xFFFFFFFF) + (sy & 0xFFFFFFFF)) & 0xFFFFFFFF
    xysum = xysum - 0x100000000 if xysum >= S32_SIGN else xysum
    u4 = wrap16(x19 + y19 - 0x15)
    u5 = wrap16((xysum >> 19) - 0x15)
    u13 = (s8v & 0xFFFF) >> 3
    if kind == KIND_REF:
        u13 = (u13 + (1 if count == STD_ROWS else 2)) & 0xFFFF
    if u4 == u5:
        rowtbl = e["eaba"]
        if ((u4 ^ u13) & 1) != 0:
            rowtbl = e["eabf"]
    else:
        rowtbl = e["eac4"]
    if count == STD_ROWS:
        rowtbl += 1
        u13 = (u13 - 1) & 0xFFFF
    else:
        u13 = (u13 - 2) & 0xFFFF
    if s16v(u13) < 0:
        count += s16v(u13)
        rowtbl += -s16v(u13)
        u13 = 0
    elif s16v(u13) + count > ROW_MAX:
        count = ROW_MAX - s16v(u13)
    return {
        "cur": cur,
        "count": count,
        "s7": s7,
        "rowtbl": rowtbl,
        "u13": u13,
        "r": s16v(u13),
        "localsv": s16v(local),
        "mrow": e["lvl"] + e["var45c"] + 0x2A + ((u13 << 2) & 0xFFFF),
        "u4": u4,
        "parity": 0,
        "slot": slot,
        "rec": rec,
    }


def swalk_bits(mem, e, w, l6, pb):
    u11 = mem[pb] & mem[e["eaca"] + (l6 & 7)]
    l6 = l6 & 0xFFF8
    if u11 == 0:
        pb3 = pb
        while True:
            pb += 1
            if mem[pb] != 0:
                break
        u11 = mem[pb]
        l6 = (l6 + (pb - pb3) * 8) & 0xFFFF
    u16v = 1
    while not (u16v & u11):
        l6 = (l6 + 1) & 0xFFFF
        u16v = (u16v << 1) & 0xFFFF
    w["parity"] = (l6 ^ (w["r"] & 0xFFFF)) & 1
    return l6


def swalk_step(mem, e, w):
    if s16v(w["u13"] + w["count"]) <= w["r"]:
        return True
    l6 = (w["u4"] + s8(mem[w["rowtbl"]])) & 0xFFFF
    w["mrow"] += 4
    if s16v(l6) < 0:
        l6 = 0
    pb = u32(mem, w["mrow"]) + (l6 >> 3)
    l6 = swalk_bits(mem, e, w, l6, pb)
    s19 = s16v(wrap16(l6 * 4 - e["scroll"]))
    h = s16v(wrap16(sheight(mem, e, l6, w["r"], w["parity"]) - s19))
    if w["s7"] + 0x10 < h:
        w["cur"] = semit(
            mem,
            w["cur"],
            0x6CE0,
            (w["r"] << 3) & 0xFFFF,
            (w["s7"] - 0x2F) & 0xFFFF,
        )
    elif w["localsv"] - 0x10 <= h:
        h2 = s16v(sheight(mem, e, (l6 + 1) & 0xFFFF, w["r"], SEL_SECOND + w["parity"]))
        i15 = h2 - (s19 + 4)
        if w["localsv"] < i15 or w["localsv"] < h:
            if w["s7"] <= i15 and w["s7"] <= h:
                w["cur"] = semit(
                    mem,
                    w["cur"],
                    0x6CE0,
                    (w["r"] << 3) & 0xFFFF,
                    (w["s7"] - 0x2F) & 0xFFFF,
                )
            else:
                le = h
                se = i15
                w["parity"] ^= 1
                if w["parity"] == 0:
                    le = i15
                    se = h
                if se < le:
                    d = (le - se) & 0xFFFF
                    w["cur"] = semit(
                        mem,
                        w["cur"],
                        (u16(mem, e["ead2"] + d * 2) + 0x8000) & 0xFFFF,
                        (w["r"] << 3) & 0xFFFF,
                        (se + u16(mem, e["eaf4"] + d * 2)) & 0xFFFF,
                    )
                else:
                    d = (se - le) & 0xFFFF
                    w["cur"] = semit(
                        mem,
                        w["cur"],
                        u16(mem, e["ead2"] + d * 2),
                        (w["r"] << 3) & 0xFFFF,
                        (se + u16(mem, e["eaf4"] + d * 2)) & 0xFFFF,
                    )
    w["r"] += 1
    w["rowtbl"] += 1
    return False


def swalk(mem, slot, kind, rec, e):
    w = swalk_head(mem, slot, kind, rec, e)
    while True:
        if swalk_step(mem, e, w):
            return w["parity"]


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
STATE_4 = 4  # ground-proximity full window state
STATE_1 = 1  # ground-proximity class-0C window state
STATE_2 = 2  # ground-proximity wide-class window state
CLS_C = 0x0C  # state-1 window class
CLS_HI = 8  # state-2 window class bound
PROX_SHIFT = 3  # proximity tile-halfwidth cutoff
SIGN32 = 0x80000000  # longs at/above this are negative
MODE_2 = 2  # request driver cursor-select mode
MODE_3 = 3  # request driver replant mode
MODE_4 = 4  # request driver cursor-plant mode
PEN_EMIT = 0x0D  # pen ids below this read the map
EMIT_DONE = 0x1E  # emitter count arming the flag
REQ_1 = 1  # request id planting without packing
REQ_2 = 2  # request id planting through the pack


# Fixture addresses shared with test_dchain.c for $13068.
C456 = 0x0E00
P44A = 0x0E04
C458 = 0x0E20
P44E = 0x0E24
C45A = 0x0E40
P452 = 0x0E44
F75E = 0x0E60
W45C = 0x0E62
DRAW_FRAME = 0x0E64
DRAW_REC = 0x0E68
PDISP = 0x0D00
SCRX = 0x0F00
CUR = 0x0F10
C46X = 0x0F20
C4AX = 0x0F30
EMAP = 0x0F40
ECOL = 0x0F50
EROW = 0x0F60
EW0 = 0x0F70
EW1 = 0x0F78
EW2 = 0x0F80
EW3A = 0x0F88
EW3B = 0x0F90
EW3C = 0x0F98
EWE = 0x0FA0
EW3E = 0x0FA8
EW3F = 0x0FB0
EBUF = 0x0FC0
S43 = 0x20C14  # $20C14 script/cursor plant
W211F2 = 0x211F2  # countdown flavor marker
W2121E = 0x2121E  # countdown wrap target
W211FE = 0x211FE  # countdown fallthrough target
W2126E = 0x2126E  # countdown wrap target
W212B2 = 0x212B2  # countdown wrap target
FL_REQ = 3  # flavor running the countdown trio
FL_EMIT = 6  # flavor running the pen emitter
FL_PACK = 0x19  # flavor running the $40045C fold


def s32(mem, a):
    v = u32(mem, a)
    return v - 0x100000000 if v >= SIGN32 else v


# $199D6: publish the record point words, then pack the
# scroll long. Transcribed from the disassembly: the
# high word is the word difference plus $88, the low
# word is the +$14 word plus h97e plus $54 minus the
# averaged point (ASR.L floor), and the sign-extended
# halves pack big-endian.
P0_WANT = 0x0188FEE4  # packed scroll, small positive point
P1_WANT = 0x00A0FF68  # packed scroll, negative point
P2_WANT = 0xF088F854  # packed scroll, wrapped low word


def pack199d6(mem, rec, e):
    gx = u16(mem, rec + 0x0C)
    gy = u16(mem, rec + 0x10)
    put16(mem, e["g690"], gx)
    put16(mem, e["g692"], gy)
    hi = (gy - gx + 0x88) & 0xFFFF
    half = (s16(mem, rec + 0x0C) + s16(mem, rec + 0x10)) >> 1
    lo = (s16(mem, rec + 0x14) + s16(mem, e["h97e"]) + 0x54 - half) & 0xFFFF
    put32(mem, rec + 0x20, (hi << 16) | lo)


# $132E0: request cursor leaf.
def cursor(mem, slot):
    cur = (u32(mem, slot + 0x3E) + 4) & 0xFFFFFFFF
    if mem[slot + 0x1E] != 0:
        cur = (cur + 4) & 0xFFFFFFFF
    put32(mem, slot + 0x3E, cur)
    hit = 0
    if s32(mem, cur) == -1:
        hit = 1
        if mem[slot + 0x1A] == MODE_2:
            put32(mem, slot + 0x3E, u32(mem, slot + 0x46))
        else:
            put32(mem, slot + 0x3E, u32(mem, slot + 0x4A))
        if u16(mem, slot + 0x1C) == 0:
            hit = 0
        else:
            put16(mem, slot + 0x1C, (u16(mem, slot + 0x1C) - 1) & 0xFFFF)
            if u16(mem, slot + 0x1C) != 0:
                hit = 0
    return hit


# $13334 publish request, fixture regime: request ids
# other than 1/2 skip the plants, flavors other than 6
# and 3 skip the emitter and the award push (both stay
# covered by the T1a suite), and the 6 arm with a
# negative row byte is a no-op.
def pubpack(mem, slot, e):
    dx = s16(mem, slot + 0x0C)
    dy = s16(mem, slot + 0x10)
    half = (dx + dy) >> 1
    hi = wrap16(dy - dx + 0x88)
    lo = wrap16(s16(mem, slot + 0x14) + s16(mem, e["h97e"]) + 0x54 - half)
    put32(mem, slot + 0x4E, ((hi & 0xFFFF) << 16) | (lo & 0xFFFF))


def pubreq(mem, slot, e):
    req = s8(mem[slot + 0x1E])
    if req in (REQ_1, REQ_2):
        if s32(mem, slot + 0x3E) == -1:
            return
        if req != REQ_2 or s8(mem[slot + 0x1A]) in (REQ_1, REQ_2):
            put32(mem, e["draw_frame"], u32(mem, slot + 0x3E))
            put32(mem, e["draw_rec"], slot)
            if req != REQ_2:
                return
    put16(mem, e["disp"] + 0x10, u16(mem, slot + 0x0C))
    put16(mem, e["disp"] + 0x12, u16(mem, slot + 0x10))
    pubpack(mem, slot, e)
    if s8(mem[slot + 0x1F]) == FL_EMIT:
        pen = s8(mem[slot + 0x25])
        if pen >= PEN_EMIT:
            pen -= 6
        _col = s8(mem[e["ecol"] + (((pen - 7) & 3) + 7) * 4])
        rowtab = e["erow"] + (pen >> 2)
        if s8(mem[rowtab]) >= 0:
            raise AssertionError("emit row leaves the no-op regime")
    if s8(mem[slot + 0x1F]) == FL_REQ:
        raise AssertionError("award arm leaves the fixture regime")
    put32(mem, slot + 0x42, u32(mem, slot + 0x3E))


# Script ops 1 and 3, the only ones the $13068 vectors
# run; both are contained to the slot and the scratch
# script.
OP_1 = 1  # script op planting mode 1
OP_3 = 3  # script op planting mode 0


def scriptop(mem, slot, op, pc):
    if op == OP_1:
        put16(mem, slot + 0x1C, u16(mem, pc + 2))
        put32(mem, slot + 0x36, pc + 4)
        mem[slot + 0x21] = mem[pc + 5]
        put32(mem, slot + 0x3E, u32(mem, slot + 0x4A))
        mem[slot + 0x20] = 0
        mem[slot + 0x1A] = 1
        put32(mem, slot + 0x36, pc + 6)
    elif op == OP_3:
        put16(mem, slot + 0x1C, u16(mem, pc + 2))
        put32(mem, slot + 0x36, pc + 4)
        mem[slot + 0x1A] = 0
    else:
        raise AssertionError("script op leaves the fixture regime")


def runscript(mem, slot):
    pc = u32(mem, slot + 0x36)
    op = s16(mem, pc)
    put32(mem, slot + 0x36, pc + 2)
    scriptop(mem, slot, op, pc)


def countcell(mem, cnt, ptr, cfg):
    rearm, wrap, pick = cfg
    mem[cnt] = (mem[cnt] - 1) & 0xFF
    if mem[cnt] != 0:
        return
    mem[cnt] = rearm
    put32(mem, ptr, (u32(mem, ptr) + 4) & 0xFFFFFFFF)
    p = u32(mem, ptr)
    if s32(mem, p) != -1:
        return
    if pick and s32(mem, p - 4) == W211F2:
        put32(mem, ptr, W2121E)
        mem[cnt] = 0x11
        return
    put32(mem, ptr, wrap)
    if pick:
        mem[cnt] = 0x20


def denv():
    return {
        "c456": C456,
        "p44a": P44A,
        "c458": C458,
        "p44e": P44E,
        "c45a": C45A,
        "p452": P452,
        "f75e": F75E,
        "w45c": W45C,
        "disp": PDISP,
        "h97e": H97E,
        "draw_frame": DRAW_FRAME,
        "draw_rec": DRAW_REC,
        "ecol": ECOL,
        "erow": EROW,
    }


def dcase0(mem, slot, e):
    if u16(mem, slot + 0x1C) != 0:
        put16(mem, slot + 0x1C, (u16(mem, slot + 0x1C) - 1) & 0xFFFF)
        if u16(mem, slot + 0x1C) == 0 and mem[slot + 0x18] == 1:
            runscript(mem, slot)
    return 1


def dcase1(mem, slot, e):
    if mem[slot + 0x21] != 0:
        mem[slot + 0x20] = (mem[slot + 0x20] + 1) & 0xFF
    if mem[slot + 0x21] != mem[slot + 0x20]:
        return 1
    mem[slot + 0x20] = 0
    put32(mem, slot + 0x0C, (u32(mem, slot + 0x0C) + u32(mem, slot)) & 0xFFFFFFFF)
    put32(mem, slot + 0x10, (u32(mem, slot + 0x10) + u32(mem, slot + 4)) & 0xFFFFFFFF)
    pubreq(mem, slot, e)
    if cursor(mem, slot) != 0:
        runscript(mem, slot)
    return 0


def dcase2(mem, slot, e):
    if mem[slot + 0x23] != 0:
        mem[slot + 0x22] = (mem[slot + 0x22] + 1) & 0xFF
    if mem[slot + 0x23] != mem[slot + 0x22]:
        return 1
    mem[slot + 0x22] = 0
    if mem[slot + 0x1F] == FL_EMIT:
        mem[slot + 0x25] = (mem[slot + 0x25] + 1) & 0xFF
        if mem[slot + 0x25] == EMIT_DONE:
            mem[e["f75e"]] = 1
    if mem[slot + 0x1F] == FL_PACK:
        d = (u32(mem, slot + 0x3E) - u32(mem, slot + 0x46)) & 0xFFFFFFFF
        w = (d >> 3) & 0xFFFF
        w = ((w - 0x10000 if w >= SIGN16 else w) * 0x90) & 0xFFFF
        put16(mem, e["w45c"], w)
    pubreq(mem, slot, e)
    if cursor(mem, slot) != 0:
        runscript(mem, slot)
    return 0


def driver(mem, slot, e):
    if mem[slot + 0x18] == 0:
        return
    entry = s8(mem[slot + 0x1A])
    tail = 0
    if mem[slot + 0x1F] == FL_REQ:
        countcell(mem, e["c456"], e["p44a"], (2, W211FE, True))
        countcell(mem, e["c458"], e["p44e"], (3, W2126E, False))
        countcell(mem, e["c45a"], e["p452"], (3, W212B2, False))
    while True:
        mode = s8(mem[slot + 0x1A])
        if mode == 0:
            tail |= dcase0(mem, slot, e)
        elif mode == 1:
            tail |= dcase1(mem, slot, e)
        elif mode == MODE_2:
            tail |= dcase2(mem, slot, e)
        elif mode == MODE_3:
            put32(mem, slot + 0x36, u32(mem, slot + 0x3A))
            put32(mem, slot + 0x4A, S43)
            put32(mem, slot + 0x46, S43)
            put32(mem, slot + 0x3E, S43)
            runscript(mem, slot)
        elif mode == MODE_4:
            put32(mem, slot + 0x3E, S43)
            tail = 1
        if entry == s8(mem[slot + 0x1A]):
            break
        if s8(mem[slot + 0x1A]) != 1 or mem[slot + 0x21] != 0:
            break
        entry = s8(mem[slot + 0x1A])
    if mem[slot + 0x1E] == 1:
        return
    if tail != 0:
        pubreq(mem, slot, e)


def dslot(mem, mode, req, flavor):
    mem[SLOT + 0x18] = 1
    mem[SLOT + 0x1A] = mode
    mem[SLOT + 0x1E] = req
    mem[SLOT + 0x1F] = flavor


# E1: plain advance, no -1.
m = fresh()
put32(m, CUR, 5)
put32(m, SLOT + 0x3E, CUR)
m[SLOT + 0x1E] = 0
print("E1", cursor(m, SLOT), c32(u32(m, SLOT + 0x3E)))

# E2: -1 with a nonzero count that stays nonzero.
m = fresh()
put32(m, CUR, 0x11)
put32(m, CUR + 4, 0xFFFFFFFF)
put32(m, SLOT + 0x3E, CUR)
put32(m, C4AX, 0x77)
put32(m, SLOT + 0x4A, C4AX)
m[SLOT + 0x1A] = 1
put16(m, SLOT + 0x1C, 2)
print("E2", cursor(m, SLOT), c32(u32(m, SLOT + 0x3E)), c16(u16(m, SLOT + 0x1C)))

# E3: -1 with mode 2 reload and count to zero.
m = fresh()
put32(m, CUR, 0x12)
put32(m, CUR + 4, 0xFFFFFFFF)
put32(m, SLOT + 0x3E, CUR)
put32(m, C46X, 0x78)
put32(m, SLOT + 0x46, C46X)
m[SLOT + 0x1A] = 2
put16(m, SLOT + 0x1C, 1)
print("E3", cursor(m, SLOT), c32(u32(m, SLOT + 0x3E)), c16(u16(m, SLOT + 0x1C)))

# E4: -1 with mode 1 reload and count to zero.
m = fresh()
put32(m, CUR, 0x13)
put32(m, CUR + 4, 0xFFFFFFFF)
put32(m, SLOT + 0x3E, CUR)
put32(m, C4AX, 0x79)
put32(m, SLOT + 0x4A, C4AX)
m[SLOT + 0x1A] = 1
put16(m, SLOT + 0x1C, 1)
print("E4", cursor(m, SLOT), c32(u32(m, SLOT + 0x3E)), c16(u16(m, SLOT + 0x1C)))

# E5: flag word doubles the advance.
m = fresh()
put32(m, CUR, 7)
put32(m, CUR + 4, 8)
put32(m, SLOT + 0x3E, CUR)
m[SLOT + 0x1E] = 1
print("E5", cursor(m, SLOT), c32(u32(m, SLOT + 0x3E)))


def dbase(mem):
    put32(mem, DRAW_FRAME, 0)
    put32(mem, DRAW_REC, 0)
    mem[F75E] = 0
    put16(mem, W45C, 0)
    put16(mem, H97E, 0x40)


# R1: req 1 plants and returns before the pack.
m = fresh()
dbase(m)
dslot(m, 1, 1, 0)
put32(m, SLOT, 1)
put32(m, SLOT + 4, 2)
put32(m, SLOT + 0x0C, 10)
put32(m, SLOT + 0x10, 20)
m[SLOT + 0x21] = 5
put32(m, CUR, 0x77)
put32(m, SLOT + 0x3E, CUR)
put32(m, SLOT + 0x4E, 0xA5A5A5A5)
put32(m, SLOT + 0x42, 0x5A5A5A5A)
m[SLOT + 0x20] = 4
driver(m, SLOT, denv())
print(
    "R1",
    c32(u32(m, DRAW_FRAME)),
    c32(u32(m, DRAW_REC)),
    c32(u32(m, SLOT + 0x0C)),
    c32(u32(m, SLOT + 0x4E)),
    c32(u32(m, SLOT + 0x42)),
    c32(u32(m, SLOT + 0x3E)),
)

# R2: req 2 with mode 2 falls through to the pack.
m = fresh()
dbase(m)
dslot(m, 2, 2, 0)
m[SLOT + 0x23] = 1
m[SLOT + 0x22] = 0
put32(m, CUR, 3)
put32(m, SLOT + 0x3E, CUR)
driver(m, SLOT, denv())
print(
    "R2",
    c32(u32(m, DRAW_FRAME)),
    c32(u32(m, SLOT + 0x4E)),
    c32(u32(m, SLOT + 0x42)),
    c32(u32(m, SLOT + 0x3E)),
)

# R3: cursor hit runs the op-3 script.
m = fresh()
dbase(m)
dslot(m, 1, 0, FL_PACK)
m[SLOT + 0x21] = 7
m[SLOT + 0x20] = 6
put32(m, CUR, 0x11111111)
put32(m, CUR + 4, 0xFFFFFFFF)
put32(m, SLOT + 0x3E, CUR)
put32(m, C4AX, 0x22222222)
put32(m, SLOT + 0x4A, C4AX)
put16(m, SLOT + 0x1C, 1)
put16(m, SCRX, 3)
put16(m, SCRX + 2, 7)
put32(m, SLOT + 0x36, SCRX)
driver(m, SLOT, denv())
print(
    "R3",
    c32(u32(m, SLOT + 0x3E)),
    c16(u16(m, SLOT + 0x1C)),
    c8(m[SLOT + 0x1A]),
    c32(u32(m, SLOT + 0x36)),
    c32(u32(m, SLOT + 0x4E)),
)

# R4: countdown trio plus case 3 with an op-3 script.
m = fresh()
dbase(m)
dslot(m, 3, 0, FL_REQ)
m[C456] = 1
put32(m, C4AX, W211F2)
put32(m, C4AX + 4, 0xFFFFFFFF)
put32(m, P44A, C4AX)
m[C458] = 1
put32(m, 0x0E30, 7)
put32(m, 0x0E34, 0xFFFFFFFF)
put32(m, P44E, 0x0E30)
m[C45A] = 1
put32(m, 0x0E50, 9)
put32(m, 0x0E54, 0xFFFFFFFF)
put32(m, P452, 0x0E50)
put16(m, SCRX, 3)
put16(m, SCRX + 2, 9)
put32(m, SLOT + 0x3A, SCRX)
driver(m, SLOT, denv())
print(
    "R4",
    c8(m[C456]),
    c32(u32(m, P44A)),
    c8(m[C458]),
    c32(u32(m, P44E)),
    c8(m[C45A]),
    c32(u32(m, P452)),
    c8(m[SLOT + 0x1A]),
    c16(u16(m, SLOT + 0x1C)),
    c32(u32(m, SLOT + 0x36)),
)

# R5: case-2 $40045C fold.
m = fresh()
dbase(m)
dslot(m, 2, 0, FL_PACK)
m[SLOT + 0x23] = 1
m[SLOT + 0x22] = 0
put32(m, 0x0F10, 0x100)
put32(m, 0x0F20, 0xE8)
put32(m, SLOT + 0x3E, 0x0F10)
put32(m, SLOT + 0x46, 0x0F20)
driver(m, SLOT, denv())
print("R5", c16(u16(m, W45C)), c32(u32(m, SLOT + 0x42)), c32(u32(m, SLOT + 0x3E)))

# R6: case-2 flag plant with a no-op emitter row.
m = fresh()
dbase(m)
dslot(m, 2, 0, FL_EMIT)
m[SLOT + 0x23] = 1
m[SLOT + 0x22] = 0
m[SLOT + 0x25] = 0x1D
m[EROW + 6] = 0xFF
put32(m, CUR, 5)
put32(m, SLOT + 0x3E, CUR)
driver(m, SLOT, denv())
print(
    "R6",
    c8(m[SLOT + 0x25]),
    c8(m[F75E]),
    c32(u32(m, EBUF)),
    c32(u32(m, EBUF + 4)),
    c32(u32(m, EBUF + 8)),
)

# R7: case 4 with the tail request.
m = fresh()
dbase(m)
dslot(m, 4, 0, FL_PACK)
put16(m, SLOT + 0x0C, 0x30)
put16(m, SLOT + 0x10, 0x40)
put16(m, SLOT + 0x14, 0x50)
driver(m, SLOT, denv())
print(
    "R7", c32(u32(m, SLOT + 0x3E)), c32(u32(m, SLOT + 0x42)), c32(u32(m, SLOT + 0x4E))
)

# R8: mode-0 script plants mode 1 for the re-loop.
m = fresh()
dbase(m)
dslot(m, 0, 0, FL_PACK)
put16(m, SLOT + 0x1C, 1)
put16(m, SCRX, 1)
put16(m, SCRX + 2, 0)
put32(m, SLOT + 0x36, SCRX)
put32(m, C4AX, 5)
put32(m, SLOT + 0x4A, C4AX)
driver(m, SLOT, denv())
print(
    "R8",
    c8(m[SLOT + 0x1A]),
    c32(u32(m, SLOT + 0x3E)),
    c32(u32(m, SLOT + 0x42)),
    c32(u32(m, SLOT + 0x36)),
    c8(m[SLOT + 0x20]),
    c16(u16(m, SLOT + 0x1C)),
    c8(m[SLOT + 0x21]),
)

# R10: cleared record returns untouched.
m = fresh()
dbase(m)
dslot(m, 1, 0, 0)
m[SLOT + 0x18] = 0
put32(m, SLOT + 0x20, 0x12345678)
driver(m, SLOT, denv())
print("R10", c32(u32(m, SLOT + 0x20)), c8(m[SLOT + 0x1A]))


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


def eenv():
    mem = bytearray(0x2000)
    sums = [0] * 128
    sbase(mem, sums)
    e = senv(mem, sums)
    e["pairs"] = 0x0D00
    e["box"] = 0x0D20
    e["snd"] = 0x0D40
    e["rec"] = 0x0E00
    e["dis"] = 0x0E80
    e["latch"] = 0x0E82
    e["scratch"] = 0x0E90
    e["m16"] = 0x0EA0
    e["q"] = 0x0EC0
    e["qend"] = 0x0EC0
    e["lvl"] = 0x0F00
    e["gate762"] = 0x0F02
    e["lo10"] = 0x0F04
    e["randcell"] = 0x0F08
    e["g69e"] = 0x0F10
    e["g6a0"] = 0x0F12
    e["g696"] = 0x0F14
    e["g698"] = 0x0F16
    e["g6a2"] = 0x0F18
    return mem, sums, e


def ebase(mem, sums, e):
    put16(mem, H97E, 0x40)
    mem[SREC2] = 0xAA
    put32(mem, SREC2, SPC)
    mem[SPC] = 0
    mem[SPC + 1] = 0
    mem[SPC + 2] = 0
    mem[SPC + 3] = 0


# P1: kind-2 count-3 walk over the mirrored tables.
mem, sums, e = eenv()
ebase(mem, sums, e)
put32(mem, SLOT + 0x0C, 0x00800000)
put32(mem, SLOT + 0x10, 0x00800000)
put32(mem, SLOT + 0x14, 0x00400000)
put32(mem, SLOT + 0x58, SREC2)
d150d(mem, SLOT, e)
print(
    "P1",
    c16(u16(mem, SLOT + 0x4A)),
    c16(u16(mem, SLOT + 0x4C)),
    c16(u16(mem, SLOT + 0x4E)),
    c16(u16(mem, SLOT + 0x50)),
    c16(u16(mem, SLOT + 0x52)),
    c16(u16(mem, SLOT + 0x54)),
    c16(u16(mem, SLOT + 0x56)),
    c16(u16(mem, SLOT + 0x58)),
    c16(u16(mem, SLOT + 0x5A)),
)

# P2: kind-2 count-5 walk.
mem, sums, e = eenv()
ebase(mem, sums, e)
mem[SPC + 2] = 3
put32(mem, SLOT + 0x0C, 0x00800000)
put32(mem, SLOT + 0x10, 0x00800000)
put32(mem, SLOT + 0x14, 0x00400000)
put32(mem, SLOT + 0x58, SREC2)
d150d(mem, SLOT, e)
print(
    "P2",
    c16(u16(mem, SLOT + 0x62)),
    c16(u16(mem, SLOT + 0x64)),
    c16(u16(mem, SLOT + 0x66)),
)

# P4: kind-2 local pin with a high class byte.
mem, sums, e = eenv()
ebase(mem, sums, e)
mem[SPC + 1] = 0x90
put32(mem, SLOT + 0x0C, 0x00800000)
put32(mem, SLOT + 0x10, 0x00800000)
put32(mem, SLOT + 0x14, 0x00400000)
put32(mem, SLOT + 0x58, SREC2)
d150d(mem, SLOT, e)
print(
    "P4",
    c16(u16(mem, SLOT + 0x4A)),
    c16(u16(mem, SLOT + 0x4C)),
    c16(u16(mem, SLOT + 0x4E)),
)

# Q1: class gate fails, triplets zeroed.
mem, sums, e = eenv()
ebase(mem, sums, e)
put32(mem, SLOT + 0x0C, 0x00800000)
put32(mem, SLOT + 0x10, 0x00800000)
put32(mem, SLOT + 0x14, 0x00400000)
put16(mem, SLOT + 0x26, 0xBEEF)
put16(mem, SLOT + 0x28, 0xBEEF)
put16(mem, SLOT + 0x2A, 0xBEEF)
put16(mem, SLOT + 0x2C, 0xBEEF)
put16(mem, SLOT + 0x32, 0xBEEF)
d19e42(mem, SLOT, e)
print(
    "Q1",
    c32(u32(mem, SLOT + 0x20)),
    c16(u16(mem, SLOT + 0x26)),
    c16(u16(mem, SLOT + 0x28)),
    c16(u16(mem, SLOT + 0x2A)),
    c16(u16(mem, SLOT + 0x2C)),
    c16(u16(mem, SLOT + 0x32)),
)

# Q2: class gate passes, kind-3 walk.
mem, sums, e = eenv()
ebase(mem, sums, e)
put16(mem, H97E, 0x100)
put32(mem, SLOT + 0x0C, 0x01C80000)
put32(mem, SLOT + 0x10, 0x01A00000)
put32(mem, SLOT + 0x14, 0x00500000)
d19e42(mem, SLOT, e)
print(
    "Q2",
    c16(u16(mem, SLOT + 0x38)),
    c16(u16(mem, SLOT + 0x3A)),
    c16(u16(mem, SLOT + 0x3C)),
    c16(u16(mem, SLOT + 0x3E)),
    c16(u16(mem, SLOT + 0x40)),
    c16(u16(mem, SLOT + 0x42)),
    c16(u16(mem, SLOT + 0x44)),
    c16(u16(mem, SLOT + 0x46)),
    c16(u16(mem, SLOT + 0x48)),
)

# S1: one plant, spawn shut, sound shut.
mem, sums, e = eenv()
ebase(mem, sums, e)
for k in range(10):
    if k == 0:
        mem[e["rec"] + k * 0x38 + 0x18] = 0
    else:
        mem[e["rec"] + k * 0x38 + 0x18] = 1
        put32(mem, e["rec"] + k * 0x38 + 0x0C, 0x00080000)
for k in range(10):
    mem[e["pairs"] + k] = 0
put32(mem, e["box"], 0x0D60)
put16(mem, 0x0D60 + 0x10, 0xFFFF)
for k in range(20):
    mem[e["snd"] + k] = 0
mem[e["dis"]] = 1
mem[e["latch"]] = 0
d19a40(mem, e)
slot = e["rec"]
print(
    "S1",
    c8(mem[slot + 0x18]),
    c8(mem[slot + 0x1A]),
    c32(u32(mem, slot + 0x0C)),
    c32(u32(mem, slot + 0x10)),
    c32(u32(mem, slot + 0x14)),
    c32(u32(mem, slot + 0x1C)),
    c32(u32(mem, slot + 0x04)),
    c32(u32(mem, slot + 0x20)),
    c16(u16(mem, slot + 0x26)),
    c8(mem[e["latch"]]),
    c8(mem[e["rec"] + 0x38 + 0x18]),
)

# F1: countdown tick only, gate shut, mode held.
mem, sums, e = eenv()
ebase(mem, sums, e)
put16(mem, e["lvl"], 4)
mem[e["gate762"]] = 0
put32(mem, e["lo10"], 0)
r = e["rec"]
mem[r + 0x18] = 1
mem[r + 0x1A] = 1
mem[r + 0x24] = 0
mem[r + 0x25] = 5
put32(mem, r + 0x0C, 0x00800000)
put32(mem, r + 0x10, 0x00800000)
put32(mem, r + 0x14, 0x00400000)
d19baa(mem, e)
print(
    "F1",
    c8(mem[r + 0x18]),
    c8(mem[r + 0x24]),
    c8(mem[r + 0x1A]),
    c32(u32(mem, r + 0x20)),
    c16(u16(mem, r + 0x26)),
)

# F2: reset past -1 with re-arm, sight on the plant.
mem, sums, e = eenv()
ebase(mem, sums, e)
put16(mem, e["lvl"], 4)
mem[e["gate762"]] = 0
put32(mem, e["lo10"], 0)
put16(mem, e["randcell"], 0)
r = e["rec"]
mem[r + 0x18] = 1
mem[r + 0x1A] = 1
mem[r + 0x1B] = 2
mem[r + 0x24] = 0
mem[r + 0x25] = 1
put32(mem, r + 0x1C, 0x0D70)
put32(mem, 0x0D70, 0x11223344)
put32(mem, 0x0D74, 0xFFFFFFFF)
put32(mem, r + 0x04, 0)
put32(mem, r + 0x0C, 0x00800000)
put32(mem, r + 0x10, 0x00800000)
put32(mem, r + 0x14, 0x7FFFFFFF)
d19baa(mem, e)
print(
    "F2",
    c8(mem[r + 0x18]),
    c8(mem[r + 0x24]),
    c8(mem[r + 0x1A]),
    c8(mem[r + 0x1B]),
    c8(mem[r + 0x25]),
    c32(u32(mem, r + 0x04)),
    c32(u32(mem, r + 0x1C)),
    c32(u32(mem, r + 0x20)),
)


def packenv():
    return {"g690": G690, "g692": G692, "h97e": H97E}


# P0: small positive point packs through.
m = fresh()
put16(m, SLOT + 0x0C, 0x0100)
put16(m, SLOT + 0x10, 0x0200)
put16(m, SLOT + 0x14, 0x0010)
put16(m, H97E, 0x0000)
pack199d6(m, SLOT, packenv())
assert u32(m, SLOT + 0x20) == P0_WANT
print("P0", c32(u32(m, SLOT + 0x20)), c16(u16(m, G690)), c16(u16(m, G692)))

# P1: negative point exercises the sign extension.
m = fresh()
put16(m, SLOT + 0x0C, 0xFFF0)
put16(m, SLOT + 0x10, 0x0008)
put16(m, SLOT + 0x14, 0xFF00)
put16(m, H97E, 0x0010)
pack199d6(m, SLOT, packenv())
assert u32(m, SLOT + 0x20) == P1_WANT
print("P1", c32(u32(m, SLOT + 0x20)), c16(u16(m, G690)), c16(u16(m, G692)))

# P2: large point wraps the low word.
m = fresh()
put16(m, SLOT + 0x0C, 0x1000)
put16(m, SLOT + 0x10, 0x0000)
put16(m, SLOT + 0x14, 0x0000)
put16(m, H97E, 0x0000)
pack199d6(m, SLOT, packenv())
assert u32(m, SLOT + 0x20) == P2_WANT
print("P2", c32(u32(m, SLOT + 0x20)), c16(u16(m, G690)), c16(u16(m, G692)))


# $18FFA level-4 record seeder. The grid and step words
# below are live reads off marblemadness: the $24496
# collision grid and the $244B6/$244D6 step tables. The
# host test stages the same words at the fixture cells;
# the differential uses the live tables. No stubs: every
# helper below mirrors one ROM routine ($193D8, $19460,
# $19976, $19692, $1960E, $1953E, $194BA, $1B12A type
# 7/8/9 arm, $1A80A, $18E6C, $18FFA).
GRID18 = (
    0xFFFF,
    0xC739,
    0xC399,
    0xC389,
    0xC08F,
    0xC00F,
    0xC70F,
    0xC301,
    0xC171,
    0xC031,
    0xC7F1,
    0xC3F1,
    0xC011,
    0xC001,
    0xFFFF,
    0xFFFF,
)
T118 = (
    0x0400,
    0x03B3,
    0x02CD,
    0x0188,
    0x0000,
    0xFE78,
    0xFD33,
    0xFC4D,
    0xFC00,
    0xFC4D,
    0xFD33,
    0xFE78,
    0x0000,
    0x0188,
    0x02CD,
    0x03B3,
)
T218 = (
    0x0000,
    0x0188,
    0x02CD,
    0x03B3,
    0x0400,
    0x03B3,
    0x02CD,
    0x0188,
    0x0000,
    0xFE78,
    0xFD33,
    0xFC4D,
    0xFC00,
    0xFC4D,
    0xFD33,
    0xFE78,
)

NREC18 = 0x1200  # nine stride-0x28 records
NSTR18 = 0x28
NT018 = 0x1370  # 16 grid words
NT118 = 0x1390  # 16 step words
NT218 = 0x13B0  # 16 step words
NRAND18 = 0x13D0  # RNG state word
NSCR18 = 0x13D2  # spawn scratch box, 14 bytes
NM1418 = 0x13E0  # hitbox m14 table, 9 longs
NHREC18 = 0x1408  # hitbox record
NBP18 = 0x1428  # hitbox base pointer bytes
NQ18 = 0x1430  # spawn queue, -1 filled
NQEND18 = 0x1440
NBTAB18 = 0x1448  # queue index table, 9 longs
NBOX18 = 0x1470  # one giant box every scan overlaps
NSPAWN18 = 0x1480  # spawn slots
NSEND18 = 0x1500
NEAR18 = 12  # overlap window, both axes
GRID_MAX18 = 0x0F  # grid is 16 by 16
SUB7 = 7  # narrow-turn subtype
SUB8 = 8  # quadrant-ladder subtype
SUB9 = 9  # stop-rolling subtype
FACESTOP = 0x10  # facing index meaning stopped
TRIES18 = 12  # placement search budget
KINDS18 = (SUB7, SUB7, SUB7, SUB8, SUB8, SUB8, SUB9, SUB9, SUB9)
ANIM7 = 0x00021F72
ANIM8 = (0x00021A32, 0x000219EA, 0x0002194E, 0x0002197A, 0x000219B2)
ANIM9 = (0x00021EB6, 0x00021DC6, 0x00021F06, 0x00021D4E, 0x00021E3E)


def near18ffa(mem, tab, skip, x, y):
    """Run $193D8 over the nine seed records."""
    for k in range(9):
        s = tab + k * NSTR18
        if s == skip or mem[s + 0x18] == 0 or mem[s + 0x1A] == MODE_KILL:
            continue
        if (
            abs(s16(mem, s + 0x0C) - x) < NEAR18
            and abs(s16(mem, s + 0x10) - y) < NEAR18
        ):
            return 1
    return 0


def bitmap18ffa(mem, t0, x, y):
    """Run $19460 against the staged grid copy."""
    bx = (((x >> 3) & 0xFF) + 0xA7) & 0xFF
    by = (((y >> 3) & 0xFF) - 0x5A) & 0xFF
    sbx = s8(bx)
    sby = s8(by)
    if sbx < 0 or sbx > GRID_MAX18 or sby < 0 or sby > GRID_MAX18:
        return 1
    if ((1 << sbx) & u16(mem, t0 + sby * 2)) == 0:
        return 0
    return 1


def collide18ffa(mem, e, r):
    """Run $1937C on record r."""
    x = s16(mem, r + 0x0C)
    y = s16(mem, r + 0x10)
    if near18ffa(mem, e["rec"], r, x, y) != 0:
        return 1
    return bitmap18ffa(mem, e["t0"], x, y)


def stepvel18ffa(mem, slot, e):
    """Run $19976 with the staged step tables."""
    idx = s8(mem[slot + 0x26])
    i2 = s16(mem, e["t1"] + idx * 2) * 0x100
    i1 = s16(mem, e["t2"] + idx * 2) * 0x100
    put32(mem, slot + 0x0C, (u32(mem, slot + 0x0C) + i2) & 0xFFFFFFFF)
    put32(mem, slot + 0x10, (u32(mem, slot + 0x10) + i1) & 0xFFFFFFFF)
    if s8(mem[slot + 0x25]) == SUB7:
        i2 >>= 2
        i1 >>= 2
    put32(mem, slot, i2 & 0xFFFFFFFF)
    put32(mem, slot + 4, i1 & 0xFFFFFFFF)


def retry18ffa(mem, slot, e):
    """Run $19692."""
    u1 = u32(mem, slot + 0x0C)
    u2 = u32(mem, slot + 0x10)
    if mem[slot + 0x26] == FACESTOP:
        return
    c = 1 if mem[slot + 0x25] == SUB7 else 4
    stepvel18ffa(mem, slot, e)
    if collide18ffa(mem, e, slot) == 0:
        put32(mem, slot + 0x0C, u1)
        put32(mem, slot + 0x10, u2)
        return
    b = 0
    while True:
        if mem[slot + 0x25] == SUB7 or (b & 3) == 0:
            put32(mem, slot + 0x0C, u1)
            put32(mem, slot + 0x10, u2)
            mem[slot + 0x26] = (c + mem[slot + 0x26]) & 0x0F
            stepvel18ffa(mem, slot, e)
            if collide18ffa(mem, e, slot) == 0:
                break
        b += 1
        if b == TRIES18:
            mem[slot + 0x26] = FACESTOP
            put32(mem, slot + 4, 0)
            put32(mem, slot, 0)
            break
    put32(mem, slot + 0x0C, u1)
    put32(mem, slot + 0x10, u2)


def jitter18ffa(mem, slot, e):
    """Run $1960E. Only mode 0 reaches here from $18FFA.
    Subtype 7 draws rand(5) alone and jumps straight to
    the retry search; other subtypes add the rand(4)
    stop roll (bra 0x19682 in the ROM skips it)."""
    assert s8(mem[slot + 0x1A]) == 0
    st = u16(mem, e["rand"])
    if mem[slot + 0x25] == SUB7:
        r, st = R.rand13a98(st, 5)
        mem[slot + 0x26] = (mem[slot + 0x26] + r - 2) & 0x0F
    else:
        if u32(mem, slot) == 0:
            r, st = R.rand13a98(st, 2)
            mem[slot + 0x26] = (r << 3) & 0xFF
        else:
            r, st = R.rand13a98(st, 2)
            mem[slot + 0x26] = (r * 8 + 4) & 0xFF
        r, st = R.rand13a98(st, 4)
        if r == 0 and mem[slot + 0x25] == SUB9:
            mem[slot + 0x26] = FACESTOP
            put32(mem, slot + 4, 0)
            put32(mem, slot, 0)
    put16(mem, e["rand"], st)
    retry18ffa(mem, slot, e)


def seqpick8(mem, slot, s1, s2):
    """Run the $1953E subtype-8 arm."""
    if s2 < 1:
        if s2 < 0:
            put32(mem, slot + 0x1C, ANIM8[0])
        elif s1 < 1:
            put32(mem, slot + 0x1C, ANIM8[1] if s1 < 0 else ANIM8[2])
        else:
            put32(mem, slot + 0x1C, ANIM8[3])
    else:
        put32(mem, slot + 0x1C, ANIM8[4])


def seqpick9(mem, slot, s1, s2):
    """Run the $1953E subtype-9 arm."""
    if s2 < 1:
        if s2 < 0:
            put32(mem, slot + 0x1C, ANIM9[0])
        elif s1 < 1:
            put32(mem, slot + 0x1C, ANIM9[1] if s1 < 0 else ANIM9[2])
        else:
            put32(mem, slot + 0x1C, ANIM9[3])
    else:
        put32(mem, slot + 0x1C, ANIM9[4])


def seqpick18ffa(mem, slot):
    """Run $1953E."""
    s1 = s16(mem, slot)
    s2 = s16(mem, slot + 4)
    c = s8(mem[slot + 0x25])
    if c < SUB7:
        return
    if c < SUB8:
        put32(mem, slot + 0x1C, ANIM7)
    elif c == SUB8:
        seqpick8(mem, slot, s1, s2)
    elif c == SUB9:
        seqpick9(mem, slot, s1, s2)


def facing18ffa(mem, slot, e):
    """Run $194BA. $18FFA always plants mode 0."""
    mode = s8(mem[slot + 0x1A])
    if mode < 0:
        return
    assert mode == 0
    jitter18ffa(mem, slot, e)
    seqpick18ffa(mem, slot)


def spawnbox18ffa(mem, e, a, b):
    """$1B12A type-7/8/9 arm for the $18E6C box."""
    box = e["scratch"]
    mem[box] = a & 0xFF
    mem[box + 1] = b & 0xFF
    r = u32(mem, e["m14"] + b * 4)
    bp = u32(mem, u32(mem, r + 0x1C))
    w = s8(mem[bp + 6])
    h = s8(mem[bp + 7])
    if mem[r + 0x1A] == MODE_KILL:
        z = -8
        d = 0
    else:
        z = 0
        d = 6
    x = s8(mem[bp + 4]) + s16(mem, r + 0x0C)
    y = s8(mem[bp + 5]) + s16(mem, r + 0x10)
    z = z + s16(mem, r + 0x14)
    put16(mem, box + 2, x & 0xFFFF)
    put16(mem, box + 4, y & 0xFFFF)
    put16(mem, box + 6, z & 0xFFFF)
    put16(mem, box + 8, (x + w) & 0xFFFF)
    put16(mem, box + 10, (y + h) & 0xFFFF)
    put16(mem, box + 12, (z + d) & 0xFFFF)


def boxover18ffa(mem, a, b):
    """Run $1A80A."""
    x1 = s16(mem, a)
    y1 = s16(mem, a + 2)
    z1 = s16(mem, a + 4)
    xw1 = s16(mem, a + 6)
    yh1 = s16(mem, a + 8)
    zd1 = s16(mem, a + 10)
    x2 = s16(mem, b)
    y2 = s16(mem, b + 2)
    z2 = s16(mem, b + 4)
    xw2 = s16(mem, b + 6)
    yh2 = s16(mem, b + 8)
    zd2 = s16(mem, b + 10)
    if x2 + y2 + z2 < xw1 + yh1 + zd1:
        if x1 + y1 + z1 < xw2 + yh2 + zd2:
            if y2 < yh1:
                if y1 < yh2:
                    if x2 < xw1:
                        if x1 < xw2:
                            return 1 if z2 < zd1 else 0
                        return 1
                    return 0
                return 1
            return 0
        return 1
    return 0


def spawn18ffa(mem, e, a, b):
    """Run $18E6C."""
    spawnbox18ffa(mem, e, a, b)
    q = e["q"]
    while (
        q < e["qend"]
        and s8(mem[q]) != -1
        and boxover18ffa(mem, u32(mem, e["btab"] + s8(mem[q]) * 4), e["scratch"] + 2)
        == 0
    ):
        q += 1
    if q >= e["qend"]:
        return
    s = e["spawn"]
    n = 0
    while s < e["send"] and mem[s] != 0:
        s += 0x0E
        n += 1
    if s >= e["send"]:
        return
    mem[s] = a & 0xFF
    mem[s + 1] = b & 0xFF
    if s8(mem[q]) != -1:
        p = q
        while p < e["qend"] and s8(mem[p]) != -1:
            p += 1
        p -= 1
        while True:
            if p < e["qend"] - 1:
                mem[p + 1] = mem[p]
            if p == q:
                break
            p -= 1
    mem[q] = n & 0xFF


def seed18ffa(mem, e):
    """Run $18FFA. Returns the retry count past the first
    try, so the vectors can prove the search arm ran."""
    for k in range(9):
        if mem[e["rec"] + k * NSTR18 + 0x18] == 1:
            return -1
    retries = 0
    for k in range(9):
        r = e["rec"] + k * NSTR18
        mem[r + 0x25] = KINDS18[k]
        mem[r + 0x18] = 1
        mem[r + 0x1A] = 0
        st = u16(mem, e["rand"])
        while True:
            rx, st = R.rand13a98(st, 0x20)
            rx = (rx * 4 + 0x2CA) & 0xFFFF
            ry, st = R.rand13a98(st, 0x20)
            ry = (ry * 4 + 0x2D2) & 0xFFFF
            put32(mem, r + 0x0C, (rx << 16) & 0xFFFFFFFF)
            put32(mem, r + 0x10, (ry << 16) & 0xFFFFFFFF)
            if collide18ffa(mem, e, r) == 0:
                break
            retries += 1
        put16(mem, e["rand"], st)
        put32(mem, r + 0x14, 0x3F6E0000)
        put32(mem, r + 0x08, 0)
        put32(mem, r + 0x04, 0)
        put32(mem, r, 0)
        mem[r + 0x1B] = 0
        facing18ffa(mem, r, e)
        pack199d6(mem, r, e)
        spawn18ffa(mem, e, s8(mem[r + 0x25]), s8(mem[r + 0x19]))
    return retries


def env18ffa():
    mem = fresh()
    for k, w in enumerate(GRID18):
        put16(mem, NT018 + k * 2, w)
    for k, w in enumerate(T118):
        put16(mem, NT118 + k * 2, w)
    for k, w in enumerate(T218):
        put16(mem, NT218 + k * 2, w)
    for k in range(9):
        put32(mem, NM1418 + k * 4, NHREC18)
    put16(mem, NHREC18 + 0x0C, 0x0010)
    put16(mem, NHREC18 + 0x10, 0x0020)
    put16(mem, NHREC18 + 0x14, 0x0030)
    put32(mem, NHREC18 + 0x1C, NBP18)
    mem[NBP18 + 4] = 2
    mem[NBP18 + 5] = 3
    mem[NBP18 + 6] = 4
    mem[NBP18 + 7] = 5
    for k in range(9):
        put32(mem, NBTAB18 + k * 4, NBOX18)
    put16(mem, NBOX18, 0xFC18)
    put16(mem, NBOX18 + 2, 0xFC18)
    put16(mem, NBOX18 + 4, 0xFC18)
    put16(mem, NBOX18 + 6, 0x03E8)
    put16(mem, NBOX18 + 8, 0x03E8)
    put16(mem, NBOX18 + 10, 0x03E8)
    for k in range(0x10):
        mem[NQ18 + k] = 0xFF
    put16(mem, H97E, 0x0040)
    e = {
        "rec": NREC18,
        "rand": NRAND18,
        "t0": NT018,
        "t1": NT118,
        "t2": NT218,
        "g690": G690,
        "g692": G692,
        "h97e": H97E,
        "scratch": NSCR18,
        "m14": NM1418,
        "q": NQ18,
        "qend": NQEND18,
        "btab": NBTAB18,
        "spawn": NSPAWN18,
        "send": NSEND18,
    }
    return mem, e


def base18ffa(mem, e, seed, ident):
    for k in range(9):
        r = e["rec"] + k * NSTR18
        mem[r + 0x19] = ident & 0xFF
    put16(mem, e["rand"], seed)


# W0: a live record returns before any write or RNG step.
mem, e = env18ffa()
base18ffa(mem, e, 0x1234, 0)
mem[NREC18 + 2 * NSTR18 + 0x18] = 1
mem[NREC18 + 2 * NSTR18 + 0x25] = 0x99
put32(mem, NREC18 + 0x0C, 0x00BC0000)
s0 = u16(mem, e["rand"])
k0 = mem[NREC18 + 2 * NSTR18 + 0x25]
p0 = u32(mem, NREC18 + 0x0C)
assert seed18ffa(mem, e) == -1
assert u16(mem, e["rand"]) == s0
assert mem[NREC18 + 2 * NSTR18 + 0x25] == k0
assert u32(mem, NREC18 + 0x0C) == p0
print("W0 early out keeps the seed and the records")

# W1: the full seed from 0x1234 with id 7.
mem, e = env18ffa()
base18ffa(mem, e, 0x1234, 7)
retries = seed18ffa(mem, e)
print("W1 retries", retries, "rand", c16(u16(mem, e["rand"])))
for k in range(9):
    r = NREC18 + k * NSTR18
    print(
        "W1",
        k,
        c16(u16(mem, r + 0x0C)),
        c16(u16(mem, r + 0x10)),
        c8(mem[r + 0x25]),
        c8(mem[r + 0x26]),
        c32(u32(mem, r)),
        c32(u32(mem, r + 4)),
        c32(u32(mem, r + 0x14)),
        c32(u32(mem, r + 0x1C)),
        c32(u32(mem, r + 0x20)),
        c8(mem[NSPAWN18 + k * 0x0E]),
        c8(mem[NSPAWN18 + k * 0x0E + 1]),
    )
print("W1 queue", c8(mem[NQ18]), c8(mem[NQ18 + 1]))
print("W1 shared", c16(u16(mem, G690)), c16(u16(mem, G692)))
