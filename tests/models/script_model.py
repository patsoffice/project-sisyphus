#!/usr/bin/env python3
"""Cross-model for T1b: the $12896 slot script
interpreter (opcodes $00-$12) plus the $13966 requester.

Written from the Ghidra disassembly and live Phosphor reads,
not from the C port: a second transcription by the same author
that catches slips, not shared misreadings. Big-endian 68000
semantics throughout:
script words are signed-extended, byte operands are the LOW
byte of the fetched word, and the script pointer advances
past every fetched word.

Usage: python3 script_model.py  (prints vectors as C checks)
"""

import os

# ROM blob for the R4 vector, resolved against the checkout
# with the same MARBLE_ROM override the Makefile honors.
REPO_ROOT = os.path.normpath(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
)
ROM_PATH = os.environ.get(
    "MARBLE_ROM", os.path.join(REPO_ROOT, "atari-assets", "marble_program.bin")
)


def u8(mem, a):
    return mem[a]


def s8(mem, a):
    v = mem[a]
    return v - 256 if v >= S8_SIGN else v


def u16(mem, a):
    return (mem[a] << 8) | mem[a + 1]


def s16(mem, a):
    v = u16(mem, a)
    return v - 65536 if v >= S16_SIGN else v


def u32(mem, a):
    return (mem[a] << 24) | (mem[a + 1] << 16) | (mem[a + 2] << 8) | mem[a + 3]


def s32(mem, a):
    v = u32(mem, a)
    return v - 4294967296 if v >= S32_SIGN else v


def put8(mem, a, v):
    mem[a] = v & 0xFF


def put16(mem, a, v):
    mem[a] = (v >> 8) & 0xFF
    mem[a + 1] = v & 0xFF


def put32(mem, a, v):
    v &= 0xFFFFFFFF
    mem[a] = (v >> 24) & 0xFF
    mem[a + 1] = (v >> 16) & 0xFF
    mem[a + 2] = (v >> 8) & 0xFF
    mem[a + 3] = v & 0xFF


class Callee:
    """Faithful small versions of the T1a callees, per their
    verified behavior, plus a sound log."""

    def __init__(self, t):
        self.t = t
        self.sounds = []

    def sound(self, mem, sid):
        if mem[self.t["dis"]] != 0:
            return 0
        mem[self.t["latch"]] = sid & 0xFF
        self.sounds.append(sid & 0xFF)
        return 1

    def recctl(self, mem, rec, sub, ptr):
        t = self.t
        if sub < 0:
            return
        if sub == 0:
            put32(mem, rec + 0x3A, ptr)
            mem[rec + 0x1A] = 3
            mem[rec + 0x18] = 1
        elif sub == 1:
            if u32(mem, t["req"]) == rec:
                put32(mem, t["req"] + 4, 0)
                put32(mem, t["req"], 0)
            mem[rec + 0x18] = 0
            mem[rec + 0x1A] = 0
            if s8(mem, rec + 0x1F) == FLAVOR_6:
                mem[t["cnt"]] = (mem[t["cnt"]] - 1) & 0xFF
            if s8(mem, rec + 0x1E) != 1:
                self.unqueue(
                    mem, t["q"], t["t1"], s8(mem, rec + 0x1F), s8(mem, rec + 0x19)
                )

    def unqueue(self, mem, q, t1, bank, iden):
        e = q
        while True:
            qb = s8(mem, e)
            if qb == -1 or e >= q + 0x1F:
                return 0
            entry = u32(mem, t1 + qb * 4)
            if bank == s8(mem, entry) and iden == s8(mem, entry + 1):
                break
            e += 1
        mem[entry] = 0
        p3 = e
        while True:
            p1 = p3
            p3 = p1 + 1
            if s8(mem, p3) == -1:
                break
            if not (p3 < q + 0x1F):
                break
        p2 = e
        while p2 < p1:
            mem[p2] = mem[p2 + 1]
            p2 += 1
        mem[p2] = 0xFF
        return 1

    def pubreq(self, mem, slot):
        t = self.t
        disp = t["disp"]
        req = s8(mem, slot + 0x1E)
        if req in (REQ_1, REQ_2):
            if s32(mem, slot + 0x3E) == -1:
                return
            if req != REQ_2 or s8(mem, slot + 0x1A) in (2, 1):
                put32(mem, t["draw_frame"], u32(mem, slot + 0x3E))
                put32(mem, t["draw_rec"], slot)
                if req != REQ_2:
                    return
        put16(mem, disp + 0x10, u16(mem, slot + 0x0C))
        put16(mem, disp + 0x12, u16(mem, slot + 0x10))
        dx = s16(mem, disp + 0x10)
        dy = s16(mem, disp + 0x12)
        half = (dx + dy) >> 1 if (dx + dy) >= 0 else -((-dx - dy) >> 1)
        hi = (dy - dx + 0x88) & 0xFFFF
        lo = (s16(mem, slot + 0x14) + s16(mem, t["h97e"]) + 0x54 - half) & 0xFFFF
        put32(mem, slot + 0x4E, (hi << 16) | lo)
        put32(mem, slot + 0x42, u32(mem, slot + 0x3E))

    def hitbox(self, mem, rec):
        t = self.t
        typ = s8(mem, rec + 0x1B)
        base = {
            6: t["m6"],
            8: t["m8"],
            10: t["m10"],
            12: t["m12"],
            14: t["m14"],
            16: t["m16"],
            18: t["m18"],
        }.get(typ)
        if base is None:
            return
        cell = u32(mem, base + 0)
        box = u32(mem, cell)
        for i in range(6):
            put16(mem, rec + i * 2, u16(mem, box + i * 2))

    def boxover(self, mem, a, b):
        ax = s16(mem, a)
        ay = s16(mem, a + 2)
        az = s16(mem, a + 4)
        bx = s16(mem, b)
        by = s16(mem, b + 2)
        bz = s16(mem, b + 4)
        overlap = abs(ax - bx) < OVERLAP_D and abs(ay - by) < OVERLAP_D
        return 1 if (overlap and az >= bz - 2) else 0

    def spawnrec(self, mem, a, b):
        t = self.t
        box = t["scratch"]
        mem[box] = a & 0xFF
        mem[box + 1] = b & 0xFF
        self.hitbox(mem, box)
        q = t["q"]
        while (
            q < t["qend"]
            and s8(mem, q) != -1
            and self.boxover(mem, u32(mem, t["btab"] + s8(mem, q) * 4), box + 2) == 0
        ):
            q += 1
        if q >= t["qend"]:
            return
        s = t["spawn"]
        n = 0
        while s < t["send"] and mem[s] != 0:
            s += 0x0E
            n += 1
        if s >= t["send"]:
            return
        mem[s] = a & 0xFF
        mem[s + 1] = b & 0xFF
        if s8(mem, q) != -1:
            p = q
            while p < t["qend"] and s8(mem, p) != -1:
                p += 1
            p -= 1
            while True:
                if p < t["qend"] - 1:
                    mem[p + 1] = mem[p]
                if p == q:
                    break
                p -= 1
        mem[q] = n & 0xFF


def fetch_word(mem, slot):
    pc = u32(mem, slot + 0x36)
    w = s16(mem, pc)
    put32(mem, slot + 0x36, pc + 2)
    return w, pc


def fetch_low(mem, slot):
    pc = u32(mem, slot + 0x36)
    v = mem[pc + 1]
    put32(mem, slot + 0x36, pc + 2)
    return v


def op00(mem, slot, t, cal):
    """Run the $12896 op0 record plant."""
    a, _ = fetch_word(mem, slot)
    put32(mem, slot + 0x0C, (a << 0x13) & 0xFFFFFFFF)
    b, _ = fetch_word(mem, slot)
    put32(mem, slot + 0x10, (b << 0x13) & 0xFFFFFFFF)
    c, _ = fetch_word(mem, slot)
    put32(mem, slot + 0x14, (c << 0x10) & 0xFFFFFFFF)
    mem[slot + 0x1E] = fetch_low(mem, slot)
    mem[slot + 0x1F] = fetch_low(mem, slot)
    put32(mem, slot + 0x42, t["rom0"])
    if s8(mem, slot + 0x1E) == REQ_1:
        put16(mem, slot + 0x26, u16(mem, u32(mem, slot + 0x36)))
        put32(mem, slot + 0x36, u32(mem, slot + 0x36) + 2)
        put16(mem, slot + 0x28, u16(mem, u32(mem, slot + 0x36)))
        put32(mem, slot + 0x36, u32(mem, slot + 0x36) + 2)
        v = u32(mem, u32(mem, slot + 0x36))
        put32(mem, slot + 0x46, v)
        put32(mem, slot + 0x36, u32(mem, slot + 0x36) + 4)
        put32(mem, slot + 0x3E, u32(mem, slot + 0x46))
        cal.pubreq(mem, slot)
    else:
        put32(mem, slot + 0x3E, t["rom0"])
        cal.spawnrec(mem, s8(mem, slot + 0x1F), s8(mem, slot + 0x19))
        if s8(mem, slot + 0x1F) == FLAVOR_6:
            put16(mem, slot + 0x52, 0)
            put16(mem, slot + 0x54, 0x500)
            mem[t["clr"]] = 0
            mem[t["cnt75c"]] = (mem[t["cnt75c"]] + 1) & 0xFF
            mem[slot + 0x25] = 0
    if s8(mem, slot + 0x1F) == FLAVOR_3:
        put32(mem, slot + 0x4E, 0xFFFFFE00)
        put32(mem, t["w44a"], 0x211FE)
        mem[t["w456"]] = 2
        put32(mem, t["w44e"], 0x2126E)
        mem[t["w458"]] = 3
        put32(mem, t["w452"], 0x212B2)
        mem[t["w45a"]] = 3
    return True


def op01(mem, slot, t, cal):
    """Run the $12896 op1 stop with timer."""
    a, _ = fetch_word(mem, slot)
    put16(mem, slot + 0x1C, a & 0xFFFF)
    mem[slot + 0x21] = fetch_low(mem, slot)
    put32(mem, slot + 0x3E, u32(mem, slot + 0x4A))
    mem[slot + 0x20] = 0
    mem[slot + 0x1A] = 1


def op02(mem, slot, t, cal):
    """Run the $12896 op2 stop with sound."""
    if s8(mem, slot + 0x1F) == FLAVOR_A:
        cal.sound(mem, 0x60)
    a, _ = fetch_word(mem, slot)
    put16(mem, slot + 0x1C, a & 0xFFFF)
    mem[slot + 0x23] = fetch_low(mem, slot)
    put32(mem, slot + 0x3E, u32(mem, slot + 0x46))
    mem[slot + 0x22] = 0
    mem[slot + 0x1A] = 2


def op03(mem, slot, t, cal):
    """Run the $12896 op3 plain stop."""
    a, _ = fetch_word(mem, slot)
    put16(mem, slot + 0x1C, a & 0xFFFF)
    mem[slot + 0x1A] = 0


def op04(mem, slot, t, cal):
    """Run the $12896 op4 loop head."""
    mem[slot + 0x24] = fetch_low(mem, slot)
    put32(mem, slot + 0x2A, u32(mem, slot + 0x36))
    return True


def op05(mem, slot, t, cal):
    """Run the $12896 op5 loop tail."""
    c = mem[slot + 0x24]
    if c == 0:
        put32(mem, slot + 0x36, u32(mem, slot + 0x2A))
    else:
        c = (c - 1) & 0xFF
        mem[slot + 0x24] = c
        if c != 0:
            put32(mem, slot + 0x36, u32(mem, slot + 0x2A))
    return True


def op06(mem, slot, t, cal):
    """Run the $12896 op6 inner loop head."""
    mem[slot + 0x25] = fetch_low(mem, slot)
    put32(mem, slot + 0x2E, u32(mem, slot + 0x36))
    return True


def op07(mem, slot, t, cal):
    """Run the $12896 op7 inner loop tail."""
    c = mem[slot + 0x25]
    if c == 0:
        put32(mem, slot + 0x36, u32(mem, slot + 0x2E))
    else:
        c = (c - 1) & 0xFF
        mem[slot + 0x25] = c
        if c != 0:
            put32(mem, slot + 0x36, u32(mem, slot + 0x2E))
    return True


def op08(mem, slot, t, cal):
    """Run the $12896 op8 proximity jump."""
    found = False
    w2, _ = fetch_word(mem, slot)
    if w2 == 0:
        n = u16(mem, t["nslots"])
        for i in range(n):
            r = t["base"] + i * 0xE2
            if mem[r + 0x18] != 1:
                continue
            dx = ((s32(mem, r + 0x0C) - s32(mem, slot + 0x0C)) >> 19) & 0xFFFF
            dx = dx - 65536 if dx >= S16_SIGN else dx
            dy = ((s32(mem, r + 0x10) - s32(mem, slot + 0x10)) >> 19) & 0xFFFF
            dy = dy - 65536 if dy >= S16_SIGN else dy
            if 0 <= dx < WIN_D and 0 <= dy < WIN_D:
                found = True
                cal.sound(mem, 0x31)
    if found:
        put32(mem, slot + 0x36, u32(mem, u32(mem, slot + 0x36)))
    else:
        put32(mem, slot + 0x36, u32(mem, slot + 0x36) + 2)
    return True


def op09(mem, slot, t, cal):
    """Run the $12896 op9 indirect jump."""
    put32(mem, slot + 0x36, u32(mem, u32(mem, slot + 0x36)))
    return True


def op0a(mem, slot, t, cal):
    """Run the $12896 opA bookmark call."""
    old = u32(mem, slot + 0x36)
    put32(mem, slot + 0x36, u32(mem, old))
    put32(mem, slot + 0x32, (old + 4) & 0xFFFFFFFF)
    return True


def op0b(mem, slot, t, cal):
    """Run the $12896 opB bookmark return."""
    put32(mem, slot + 0x36, u32(mem, slot + 0x32))
    return True


def op0c(mem, slot, t, cal):
    """Run the $12896 opC pointer plant."""
    v = u32(mem, u32(mem, slot + 0x36))
    put32(mem, slot + 0x46, v)
    put32(mem, slot + 0x3E, v)
    put32(mem, slot + 0x36, u32(mem, slot + 0x36) + 4)
    return True


def op0d(mem, slot, t, cal):
    """Run the $12896 opD second pointer plant."""
    v = u32(mem, u32(mem, slot + 0x36))
    put32(mem, slot + 0x4A, v)
    put32(mem, slot + 0x3E, v)
    put32(mem, slot + 0x36, u32(mem, slot + 0x36) + 4)
    return True


def op0e(mem, slot, t, cal):
    """Run the $12896 opE velocity plant."""
    a, _ = fetch_word(mem, slot)
    put32(mem, slot + 0x00, (a << 8) & 0xFFFFFFFF)
    b, _ = fetch_word(mem, slot)
    put32(mem, slot + 0x04, (b << 8) & 0xFFFFFFFF)
    return True


def op0f(mem, slot, t, cal):
    """Run the $12896 opF record release."""
    cal.recctl(mem, slot, 1, 0)


def op10(mem, slot, t, cal):
    """Run the $12896 op10 velocity add."""
    put32(
        mem,
        slot + 0x0C,
        (u32(mem, slot + 0x00) + u32(mem, slot + 0x0C)) & 0xFFFFFFFF,
    )
    put32(
        mem,
        slot + 0x10,
        (u32(mem, slot + 0x01 * 4) + u32(mem, slot + 0x10)) & 0xFFFFFFFF,
    )
    return True


def op11(mem, slot, t, cal):
    """Run the $12896 op11 bookmark and class."""
    put32(mem, slot + 0x32, (u32(mem, slot + 0x36) - 2) & 0xFFFFFFFF)
    mem[slot + 0x1A] = 4
    mem[slot + 0x1B] = fetch_low(mem, slot)


def op12(mem, slot, t, cal):
    """Run the $12896 op12 class match jump."""
    found = True
    n = u16(mem, t["nslots"])
    for i in range(n):
        r = t["base"] + i * 0xE2
        if mem[r + 0x18] != 1:
            continue
        me = mem[slot + 0x1B]
        o = mem[r + 0x1B]
        if o == me or (o == ((me + 1) & 0xFF) and o >= CLS_MIN):
            found = False
    if found:
        put32(mem, slot + 0x36, u32(mem, u32(mem, slot + 0x36)))
        cls = mem[slot + 0x1B]
        sid = u32(mem, t["stab"] + (cls - CLS_MIN) * 4)
        cal.sound(mem, sid)
    else:
        put32(mem, slot + 0x36, u32(mem, slot + 0x36) + 4)
    return True


_OP_HANDLERS = {
    0x00: op00,
    0x01: op01,
    0x02: op02,
    0x03: op03,
    0x04: op04,
    0x05: op05,
    0x06: op06,
    0x07: op07,
    0x08: op08,
    0x09: op09,
    0x0A: op0a,
    0x0B: op0b,
    0x0C: op0c,
    0x0D: op0d,
    0x0E: op0e,
    0x0F: op0f,
    0x10: op10,
    0x11: op11,
    0x12: op12,
}


def interp(mem, slot, t, cal):
    """Run $12896. Returns (stops, sounds)."""
    while True:
        w, _ = fetch_word(mem, slot)
        op = w
        if 0 <= op <= OP_LAST and _OP_HANDLERS[op](mem, slot, t, cal):
            continue
        return op


def requester(mem, slot, t, cal):
    """Run $13966. spawn3 is a no-op unless level 3."""
    if u16(mem, t["state"]) == STATE_INTRO:
        if mem[slot + 0x1B] == CLASS_5 and not (mem[t["flags"]] & 1):
            cal.sound(mem, 0x15)
            mem[t["flags"]] |= 1
        elif mem[slot + 0x1B] == CLASS_6 and not (mem[t["flags"]] & 2):
            cal.sound(mem, 0x16)
            mem[t["flags"]] |= 2
    if u16(mem, t["state"]) == STATE_PLAY:
        if mem[slot + 0x1B] == CLASS_14 and not (mem[t["flags"]] & 1):
            cal.sound(mem, 0x0F)
            mem[t["flags"]] |= 1
        elif mem[slot + 0x1B] in (7, 6) and not (mem[t["flags"]] & 2):
            cal.sound(mem, 0x12)
            mem[t["flags"]] |= 2
            put16(mem, t["timer"], 0x3C)
        if mem[t["lvl"]] == LVL_3:
            raise AssertionError("level-3 spawn3 not modeled")
        for i in range(25):
            r = t["rec"] + i * 0x56
            if (
                mem[r + 0x18] == 1
                and mem[r + 0x1A] == MODE_BOOKMARK
                and mem[r + 0x1B] == mem[slot + 0x1B]
            ):
                if mem[r + 0x1F] == FLAVOR_B:
                    put32(mem, r + 0x36, t["scr0b"])
                if mem[r + 0x1F] == FLAVOR_D:
                    put32(mem, r + 0x36, t["scr0d"])
                cls = mem[r + 0x1B]
                cal.sound(mem, u32(mem, t["rstab"] + (cls - CLS_MIN) * 4))
                interp(mem, r, t, cal)


SLOT = 0x100
SCRIPT = 0x400
BASE = 0x800
NSLOTS = 0x60
DIS = 0x70
LATCH = 0x71
CNT75C = 0x72
CLR75E = 0x73
DISP = 0x200
W44A = 0x280
W456 = 0x284
W44E = 0x288
W458 = 0x28C
W452 = 0x290
W45A = 0x294
ROM0 = 0x600
DRAW_FRAME = 0x640
DRAW_REC = 0x644
H97E = 0x648
STAB = 0x680
SCRATCH = 0x700
Q = 0x780
QEND = 0x790
SPAWN = 0x7A0
SEND = 0x7C0
BTAB = 0x7E0
RECQ = 0x900
RECT1 = 0x940
RECCNT = 0x980
RECU = 0x990
RSTATE = 0xA00
RFLAGS = 0xA02
RTIMER = 0xA04
RLVL = 0xA06
RREC = 0xB00
RSTAB = 0xE00
RSCR = 0xE80

# Sign thresholds for the s8/s16/s32 helpers.
S8_SIGN = 0x80
S16_SIGN = 0x8000
S32_SIGN = 0x80000000

# Highest opcode the $12896 interpreter dispatches.
OP_LAST = 0x12

# Record flavor byte at slot +0x1F honored across $12896/$13966.
FLAVOR_3 = 3
FLAVOR_6 = 6
FLAVOR_A = 0x0A
FLAVOR_B = 0x0B
FLAVOR_D = 0x0D

# Record class byte at slot +0x1B matched by the $13966 requester.
CLASS_5 = 5
CLASS_6 = 6
CLASS_14 = 0x14

# $13966 requester states and its level gate.
STATE_INTRO = 4
STATE_PLAY = 3
LVL_3 = 3

# Bookmark mode at slot +0x1A the requester scan requires.
MODE_BOOKMARK = 4

# Request kinds at slot +0x1E honored by the $12896 publisher.
REQ_1 = 1
REQ_2 = 2

# Hit window half-extent the $12896 op8 proximity arm requires.
WIN_D = 3

# Lowest class the $12896 op12 arm answers.
CLS_MIN = 0x1E

# Half-extent of the overlap test in the spawn box search.
OVERLAP_D = 8


def base_tables():
    t = {
        "rom0": ROM0,
        "dis": DIS,
        "latch": LATCH,
        "cnt75c": CNT75C,
        "clr": CLR75E,
        "disp": DISP,
        "base": BASE,
        "nslots": NSLOTS,
        "stab": STAB,
        "w44a": W44A,
        "w456": W456,
        "w44e": W44E,
        "w458": W458,
        "w452": W452,
        "w45a": W45A,
        "draw_frame": DRAW_FRAME,
        "draw_rec": DRAW_REC,
        "h97e": H97E,
        "req": RECQ,
        "cnt": RECCNT,
        "q": RECQ,
        "t1": RECT1,
        "scratch": SCRATCH,
        "qend": QEND,
        "spawn": SPAWN,
        "send": SEND,
        "btab": BTAB,
        "rstab": RSTAB,
        "m6": 0,
        "m8": 0,
        "m10": 0,
        "m12": 0,
        "m14": 0,
        "m16": 0,
        "m18": 0,
        "state": RSTATE,
        "flags": RFLAGS,
        "timer": RTIMER,
        "lvl": RLVL,
        "rec": RREC,
        "scr0b": 0x1D766,
        "scr0d": 0x1D7AC,
    }
    return t


def fresh():
    mem = bytearray(0x20000)
    t = base_tables()
    put16(mem, NSLOTS, 1)
    put16(mem, H97E, 0x40)
    mem[Q] = 0xFF
    mem[SPAWN] = 0
    return mem, t


def wscript(mem, addr, words):
    for i, w in enumerate(words):
        put16(mem, addr + i * 2, w & 0xFFFF)


def ck(label, cond_expected):
    print(f'    check(({cond_expected}), "{label}");')


def hx(v, w=8):
    return f"0x{v & ((1 << (w * 4)) - 1):0{w}X}u"


def w_v0():
    # V0: opcode 0 flavor 1 then 3(stop)
    mem, t = fresh()
    cal = Callee(t)
    put32(mem, SLOT + 0x46, 0x00001234)
    put32(mem, SLOT + 0x4A, 0x00005678)
    wscript(
        mem,
        SCRIPT,
        [0x00, 2, 4, 8, 0x0001, 0x0005, 0x1111, 0x2222, 0x0000, 0x1234, 0x03, 0xBE00],
    )
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V0: op0 flavor1 + op3, model stop={op} */")
    ck("v0 stop3", "op == 3")
    ck("v0 x", f"get32(mem, SLOT + 0x0C) == {hx(2 << 19)}")
    ck("v0 y", f"get32(mem, SLOT + 0x10) == {hx(4 << 19)}")
    ck("v0 z", f"get32(mem, SLOT + 0x14) == {hx(8 << 16)}")
    ck("v0 e", "mem[SLOT + 0x1E] == 1")
    ck("v0 f", "mem[SLOT + 0x1F] == 5")
    ck("v0 rom", f"get32(mem, SLOT + 0x42) == {hx(ROM0)}")
    ck("v0 a26", "get16(mem, SLOT + 0x26) == 0x1111u")
    ck("v0 a28", "get16(mem, SLOT + 0x28) == 0x2222u")
    ck("v0 t46", "get32(mem, SLOT + 0x46) == 0x00001234u")
    ck("v0 t3e", "get32(mem, SLOT + 0x3E) == 0x00001234u")
    ck("v0 drawframe", "get32(mem, DRAW_FRAME) == 0x00001234u")
    ck("v0 drawrec", f"get32(mem, DRAW_REC) == {hx(SLOT)}")
    ck("v0 s1c", "get16(mem, SLOT + 0x1C) == 0xBE00u")
    ck("v0 mode", "mem[SLOT + 0x1A] == 0")
    print('    check(nsound == 0, "v0 quiet");')
    assert cal.sounds == []


def w_v1():
    # V1: opcode 0 other flavor 5 then 3
    mem, t = fresh()
    cal = Callee(t)
    mem[SLOT + 0x19] = 7
    wscript(mem, SCRIPT, [0x00, 1, 1, 1, 0x0002, 0x0005, 0x03, 0xBE01])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V1: op0 flavor5 + op3, model stop={op} */")
    ck("v1 stop3", "op == 3")
    ck("v1 t3e", f"get32(mem, SLOT + 0x3E) == {hx(ROM0)}")
    ck("v1 spawn0", "mem[SPAWN] == 5")
    ck("v1 spawn1", "mem[SPAWN + 1] == 7")
    ck("v1 q0", "mem[Q] == 0")
    ck("v1 box0", "mem[SCRATCH] == 5")
    ck("v1 box1", "mem[SCRATCH + 1] == 7")

    # V1b: opcode 0 flavor 6 extras
    mem, t = fresh()
    cal = Callee(t)
    mem[CNT75C] = 0x41
    mem[CLR75E] = 0xFF
    wscript(mem, SCRIPT, [0x00, 0, 0, 0, 0x0002, 0x0006, 0x03, 0xBE02])
    put32(mem, SLOT + 0x36, SCRIPT)
    interp(mem, SLOT, t, cal)
    print("    /* V1b: op0 flavor6 extras */")
    ck("v1b p52", "get16(mem, SLOT + 0x52) == 0")
    ck("v1b p54", "get16(mem, SLOT + 0x54) == 0x0500u")
    ck("v1b clr", "mem[CLR75E] == 0")
    ck("v1b cnt", "mem[CNT75C] == 0x42")
    ck("v1b c25", "mem[SLOT + 0x25] == 0")

    # V1c: opcode 0 flavor 3 extras
    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x00, 0, 0, 0, 0x0002, 0x0003, 0x03, 0xBE03])
    put32(mem, SLOT + 0x36, SCRIPT)
    interp(mem, SLOT, t, cal)
    print("    /* V1c: op0 flavor3 extras */")
    ck("v1c p4e", "get32(mem, SLOT + 0x4E) == 0xFFFFFE00u")
    ck("v1c w44a", "get32(mem, W44A) == 0x000211FEu")
    ck("v1c w456", "mem[W456] == 2")
    ck("v1c w44e", "get32(mem, W44E) == 0x0002126Eu")
    ck("v1c w458", "mem[W458] == 3")
    ck("v1c w452", "get32(mem, W452) == 0x000212B2u")
    ck("v1c w45a", "mem[W45A] == 3")


def w_v2():
    # V2: op1 / op2 / op3 stops
    mem, t = fresh()
    cal = Callee(t)
    put32(mem, SLOT + 0x4A, 0x0000ABCD)
    wscript(mem, SCRIPT, [0x01, 0x1234, 0x0056])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V2: op1, model stop={op} */")
    ck("v2 op", "op == 1")
    ck("v2 1c", "get16(mem, SLOT + 0x1C) == 0x1234u")
    ck("v2 21", "mem[SLOT + 0x21] == 0x56")
    ck("v2 3e", "get32(mem, SLOT + 0x3E) == 0x0000ABCDu")
    ck("v2 20", "mem[SLOT + 0x20] == 0")
    ck("v2 1a", "mem[SLOT + 0x1A] == 1")

    mem, t = fresh()
    cal = Callee(t)
    mem[SLOT + 0x1F] = 0x0A
    put32(mem, SLOT + 0x46, 0x0000DCBA)
    wscript(mem, SCRIPT, [0x02, 0x2345, 0x0067])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V2b: op2 flavorA, model stop={op} sounds={cal.sounds} */")
    ck("v2b op", "op == 2")
    ck("v2b sfx", "nsound == 1 && sounds[0] == 0x60")
    ck("v2b 1c", "get16(mem, SLOT + 0x1C) == 0x2345u")
    ck("v2b 23", "mem[SLOT + 0x23] == 0x67")
    ck("v2b 3e", "get32(mem, SLOT + 0x3E) == 0x0000DCBAu")
    ck("v2b 1a", "mem[SLOT + 0x1A] == 2")


def w_v3():
    # V3: op4/op5 loop x2 then op3
    mem, t = fresh()
    cal = Callee(t)
    body = SCRIPT + 4
    wscript(mem, SCRIPT, [0x04, 0x0002, 0x0E, 0x0010, 0x0020, 0x05, 0x03, 0xBE04])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V3: op4/5 loop, model stop={op} */")
    ck("v3 op", "op == 3")
    ck("v3 cnt", "mem[SLOT + 0x24] == 0")
    ck("v3 tgt", f"get32(mem, SLOT + 0x2A) == {hx(body)}")
    ck("v3 v0", "get32(mem, SLOT + 0x00) == 0x00001000u")
    ck("v3 v4", "get32(mem, SLOT + 0x04) == 0x00002000u")

    # V3b: op5 with zero counter jumps at once
    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x05])
    put32(mem, SLOT + 0x24, 0)
    put32(mem, SLOT + 0x2A, SCRIPT + 2)
    put32(mem, SLOT + 0x36, SCRIPT)
    wscript(mem, SCRIPT + 2, [0x03, 0xBE05])
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V3b: op5 zero, model stop={op} */")
    ck("v3b op", "op == 3")
    ck("v3b 1c", "get16(mem, SLOT + 0x1C) == 0xBE05u")


def w_v4():
    # V4: op6/op7 loop
    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x06, 0x0002, 0x0E, 0x0030, 0x0040, 0x07, 0x03, 0xBE06])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V4: op6/7 loop, model stop={op} */")
    ck("v4 op", "op == 3")
    ck("v4 c25", "mem[SLOT + 0x25] == 0")


def w_v5():
    # V5: op9 / opA / opB
    mem, t = fresh()
    cal = Callee(t)
    tgt = SCRIPT + 12
    wscript(mem, SCRIPT, [0x09, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x03, 0xBE07])
    put32(mem, SCRIPT + 2, tgt)
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V5: op9 jump, model stop={op} */")
    ck("v5 op", "op == 3")
    ck("v5 1c", "get16(mem, SLOT + 0x1C) == 0xBE07u")

    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x0A, 0x0000, 0x0000, 0x03, 0xBE08])
    put32(mem, SCRIPT + 2, SCRIPT + 6)
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V5b: opA, model stop={op} */")
    ck("v5b op", "op == 3")
    ck("v5b s32", f"get32(mem, SLOT + 0x32) == {hx(SCRIPT + 6)}")
    ck("v5b 1c", "get16(mem, SLOT + 0x1C) == 0xBE08u")

    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x0B])
    put32(mem, SLOT + 0x32, SCRIPT + 2)
    wscript(mem, SCRIPT + 2, [0x03, 0xBE09])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V5c: opB resume, model stop={op} */")
    ck("v5c op", "op == 3")
    ck("v5c 1c", "get16(mem, SLOT + 0x1C) == 0xBE09u")


def w_v6():
    # V6: opC / opD / opE
    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x0C, 0x1111, 0x2222, 0x0D, 0x3333, 0x4444, 0x03, 0xBE0A])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V6: opC+D, model stop={op} */")
    ck("v6 46", "get32(mem, SLOT + 0x46) == 0x11112222u")
    ck("v6 4a", "get32(mem, SLOT + 0x4A) == 0x33334444u")
    ck("v6 3e", "get32(mem, SLOT + 0x3E) == 0x33334444u")

    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x0E, 0x0012, 0xFF34, 0x03, 0xBE0B])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V6b: opE, model stop={op} */")
    ck("v6b v0", "get32(mem, SLOT + 0x00) == 0x00001200u")
    ck("v6b v4", "get32(mem, SLOT + 0x04) == 0xFFFF3400u")


def w_v7():
    # V7: opF recctl sub1
    mem, t = fresh()
    cal = Callee(t)
    mem[SLOT + 0x18] = 1
    mem[SLOT + 0x1A] = 4
    mem[SLOT + 0x1E] = 2
    mem[SLOT + 0x1F] = 5
    mem[SLOT + 0x19] = 9
    put32(mem, RECQ, SLOT)
    mem[RECCNT] = 3
    mem[RECU] = 0xFF
    t["q"] = RECU
    put32(mem, RECT1, 0xFFFFFFFF)
    put32(mem, RECT1 + 4, 0xFFFFFFFF)
    wscript(mem, SCRIPT, [0x0F])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V7: opF, model stop={op} */")
    ck("v7 op", "op == 15")
    ck("v7 18", "mem[SLOT + 0x18] == 0")
    ck("v7 1a", "mem[SLOT + 0x1A] == 0")
    ck("v7 reqz", "get32(mem, RECQ) == 0 && get32(mem, RECQ + 4) == 0")


def w_v8():
    # V8: op10 add velocities
    mem, t = fresh()
    cal = Callee(t)
    put32(mem, SLOT + 0x00, 0x00010000)
    put32(mem, SLOT + 0x04, 0x00020000)
    put32(mem, SLOT + 0x0C, 0x00100000)
    put32(mem, SLOT + 0x10, 0x00200000)
    wscript(mem, SCRIPT, [0x10, 0x03, 0xBE0C])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V8: op10, model stop={op} */")
    ck("v8 x", "get32(mem, SLOT + 0x0C) == 0x00110000u")
    ck("v8 y", "get32(mem, SLOT + 0x10) == 0x00220000u")

    # V9: op11 bookmark + class
    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x11, 0x002E, 0x03, 0xBE0D])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V9: op11, model stop={op} */")
    ck("v9 op", "op == 17")
    ck("v9 s32", f"get32(mem, SLOT + 0x32) == {hx(SCRIPT)}")
    ck("v9 mode", "mem[SLOT + 0x1A] == 4")
    ck("v9 cls", "mem[SLOT + 0x1B] == 0x2E")


def w_v10():
    # V10: op8 near miss then stop; op8 hit jumps
    mem, t = fresh()
    cal = Callee(t)
    put16(mem, NSLOTS, 2)
    put32(mem, SLOT + 0x0C, 0x00100000)
    put32(mem, SLOT + 0x10, 0x00200000)
    put32(mem, BASE + 0x0C, 0x00100000)
    put32(mem, BASE + 0x10, 0x00200000)
    mem[BASE + 0x18] = 1
    put32(mem, BASE + 0xE2 + 0x0C, 0x00900000)
    put32(mem, BASE + 0xE2 + 0x10, 0x00900000)
    mem[BASE + 0xE2 + 0x18] = 1
    wscript(mem, SCRIPT, [0x08, 0x0000, 0x0000, 0x0000, 0x03, 0xBE0E])
    put32(mem, SCRIPT + 4, SCRIPT + 8)
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V10: op8 hit, model stop={op} sounds={cal.sounds} */")
    ck("v10 op", "op == 3")
    ck("v10 sfx", "nsound == 1 && sounds[0] == 0x31")

    mem, t = fresh()
    cal = Callee(t)
    put16(mem, NSLOTS, 1)
    put32(mem, SLOT + 0x0C, 0x00100000)
    put32(mem, SLOT + 0x10, 0x00200000)
    put32(mem, BASE + 0x0C, 0x00900000)
    put32(mem, BASE + 0x10, 0x00900000)
    mem[BASE + 0x18] = 1
    wscript(mem, SCRIPT, [0x08, 0x0000, 0x0000, 0x03, 0xBE0F])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V10b: op8 miss, model stop={op} */")
    ck("v10b op", "op == 3")
    ck("v10b 1c", "get16(mem, SLOT + 0x1C) == 0xBE0Fu")
    print('    check(nsound == 0, "v10b quiet");')
    assert cal.sounds == []

    # V10c: op8 nonzero skips a word
    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x08, 0x0007, 0x0000, 0x03, 0xBE10])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V10c: op8 w!=0, model stop={op} */")
    ck("v10c op", "op == 3")
    ck("v10c 1c", "get16(mem, SLOT + 0x1C) == 0xBE10u")


def w_v11():
    # V11: op12 pass and fail
    mem, t = fresh()
    cal = Callee(t)
    mem[SLOT + 0x1B] = 0x20
    mem[SLOT + 0x18] = 1
    put16(mem, NSLOTS, 1)
    mem[BASE + 0x18] = 1
    mem[BASE + 0x1B] = 0x10
    put32(mem, STAB + (0x20 - 0x1E) * 4, 0x0000004D)
    wscript(mem, SCRIPT, [0x12, 0x0000, 0x0000, 0x03, 0xBE11])
    put32(mem, SCRIPT + 2, SCRIPT + 6)
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V11: op12 pass, model stop={op} sounds={cal.sounds} */")
    ck("v11 op", "op == 3")
    ck("v11 sfx", "nsound == 1 && sounds[0] == 0x4D")

    mem, t = fresh()
    cal = Callee(t)
    mem[SLOT + 0x1B] = 0x20
    put16(mem, NSLOTS, 1)
    mem[BASE + 0x18] = 1
    mem[BASE + 0x1B] = 0x20
    put32(mem, STAB + (0x20 - 0x1E) * 4, 0x0000004D)
    wscript(mem, SCRIPT, [0x12, 0x0000, 0x0000, 0x03, 0xBE12])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V11b: op12 blocked, model stop={op} */")
    ck("v11b op", "op == 3")
    ck("v11b 1c", "get16(mem, SLOT + 0x1C) == 0xBE12u")
    print('    check(nsound == 0, "v11b quiet");')
    assert cal.sounds == []


def w_v12():
    # V12: unknown opcode exits
    mem, t = fresh()
    cal = Callee(t)
    wscript(mem, SCRIPT, [0x0013])
    put32(mem, SLOT + 0x36, SCRIPT)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* V12: unknown, model stop={op} */")
    ck("v12 op", "op == 19")


def run_vectors():
    w_v0()
    w_v1()
    w_v2()
    w_v3()
    w_v4()
    w_v5()
    w_v6()
    w_v7()
    w_v8()
    w_v10()
    w_v11()
    w_v12()


def wr_r0():
    # R0: state 4, class 5 fires 0x15 once
    mem, t = fresh()
    cal = Callee(t)
    put16(mem, RSTATE, 4)
    mem[RFLAGS] = 0
    mem[SLOT + 0x1B] = 5
    put16(mem, RLVL, 0)
    requester(mem, SLOT, t, cal)
    print("    /* R0: state4 class5 */")
    ck("r0 sfx", "nsound == 1 && sounds[0] == 0x15")
    ck("r0 flag", "mem[RFLAGS] == 1")
    requester(mem, SLOT, t, cal)
    print('    check(nsound == 1, "r0 once");')


def wr_r1():
    # R1: state 3 class 7 fires 0x12 + timer, runs one record
    mem, t = fresh()
    cal = Callee(t)
    put16(mem, RSTATE, 3)
    mem[RFLAGS] = 0
    mem[SLOT + 0x1B] = 7
    put16(mem, RLVL, 0)
    put16(mem, RTIMER, 0)
    r0 = RREC + 3 * 0x56
    mem[r0 + 0x18] = 1
    mem[r0 + 0x1A] = 4
    mem[r0 + 0x1B] = 7
    mem[r0 + 0x1F] = 0x0B
    put32(mem, RSTAB + (7 - 0x1E) * 4, 0x0000004A)
    for i in range(25):
        if RREC + i * 0x56 != r0:
            mem[RREC + i * 0x56 + 0x18] = 0
    wscript(mem, 0x1D766, [0x03, 0xBE13])
    put32(mem, r0 + 0x36, 0x1D766)
    requester(mem, SLOT, t, cal)
    print(f"    /* R1: state3 class7 + 1 record, sounds={cal.sounds} */")
    ck("r1 sfx0", "nsound == 2 && sounds[0] == 0x12")
    ck("r1 sfx1", "sounds[1] == 0x4A")
    ck("r1 flag", "mem[RFLAGS] == 2")
    ck("r1 timer", "get16(mem, RTIMER) == 0x003Cu")
    ck("r1 recend", "get32(mem, RREC + 3 * 0x56 + 0x36) == 0x0001D76Au")
    ck("r1 rec1c", "get16(mem, RREC + 3 * 0x56 + 0x1C) == 0xBE13u")
    ck("r1 recmode", "mem[RREC + 3 * 0x56 + 0x1A] == 0")


def wr_r2():
    # R2: state 3 class 0x14 fires 0x0F
    mem, t = fresh()
    cal = Callee(t)
    put16(mem, RSTATE, 3)
    mem[SLOT + 0x1B] = 0x14
    put16(mem, RLVL, 0)
    for i in range(25):
        mem[RREC + i * 0x56 + 0x18] = 0
    requester(mem, SLOT, t, cal)
    print(f"    /* R2: state3 class14, sounds={cal.sounds} */")
    ck("r2 sfx", "nsound == 1 && sounds[0] == 0x0F")
    ck("r2 flag", "mem[RFLAGS] == 1")


def wr_r3():
    # R3: wrong state does nothing
    mem, t = fresh()
    cal = Callee(t)
    put16(mem, RSTATE, 2)
    mem[SLOT + 0x1B] = 5
    put16(mem, RLVL, 0)
    requester(mem, SLOT, t, cal)
    print("    /* R3: state2 idle */")
    print('    check(nsound == 0, "r3 quiet");')
    assert cal.sounds == []
    ck("r3 flag", "mem[RFLAGS] == 0")


def wr_r4():
    # R4: real ROM script 1D766 head
    with open(ROM_PATH, "rb") as rom_file:
        rom = rom_file.read()
    mem, t = fresh()
    cal = Callee(t)
    off = 0x1D766
    for i in range(16):
        mem[RSCR + i] = rom[off + i]
    put32(mem, SLOT + 0x46, 0x00007777)
    put32(mem, SLOT + 0x4A, 0x00008888)
    put32(mem, SLOT + 0x36, RSCR)
    op = interp(mem, SLOT, t, cal)
    print(f"    /* R4: real 1D766 head, model stop={op} */")
    ck("r4 op", "op == 2")
    ck("r4 t46", "get32(mem, SLOT + 0x46) == 0x00021FC2u")
    ck("r4 t3e", "get32(mem, SLOT + 0x3E) == 0x00021FC2u")
    ck("r4 s1c", "get16(mem, SLOT + 0x1C) == 0x0001u")
    ck("r4 mode", "mem[SLOT + 0x1A] == 2")


def run_requester_vectors():
    wr_r0()
    wr_r1()
    wr_r2()
    wr_r3()
    wr_r4()


if __name__ == "__main__":
    print("    /* generated by tests/models/script_model.py */")
    run_vectors()
    run_requester_vectors()
