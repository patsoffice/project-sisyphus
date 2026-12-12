#!/usr/bin/env python3
"""Cross-model for atl: the $158CC walker plus the $18CD2 scatter.

Covers $158CC (2-entry marble table walk), $158F6 (status
dispatch: skip, countdown arms, status-2 stepper path,
trio of $253BC/$182BA/$121B8), $18CD2 (PRNG scatter into
$400A9C), $26CFA (palette rebuild on flavor -1), and
$18E6C (spawn-record insert), plus the unmodeled mover
cluster ($182BA steering with $15DB6 match, $15E24
chase, $26196 dampen, $261BC rescale, $1605C modeset,
$15C46 waypoint pick, $160AE record advance, $15FE6
pair compare) and the small $253BC/$15D10/$160D4
leaves. Written from the Ghidra disassembly; the
$158F6 scroll flag arrives as whatever the caller left
on the stack, so the model takes it as an explicit
input (live the marble path leaves it nonzero: the
byte is the pushed slot low byte). A second
transcription by the same author that catches slips, not
shared misreadings.

Usage: python3 atl_model.py  (prints vectors as C checks)
"""

import script_model as S
import respawn_model as R
import shell121b8_model as H

MEMSZ = 0x4000

# Atl scratch: everything above the composed R/H fixture
# maps so staged bytes never collide. Marble slots stay
# off both player bases (non-primary on every path).
MARB0 = 0x2000
MARB1 = 0x207C
AREC = 0x2100
PAL = 0x2200
PTAB = 0x2300
RANDST = 0x2400
QTAB = 0x2420
BTAB = 0x2440
SPAWN = 0x2480
SCR = 0x2600
WBASE = 0x2700
MEFF6 = 0x2B00
MEEF8 = 0x2B20
ACCFLAG = 0x2B42
COUNT = 0x2B43
NSLOTS = 2
CSLOTS = 2

SIGN16 = 0x8000  # word reads at/above this are negative
SIGN32 = 0x80000000  # long reads at/above this are negative
NONE_B = 0xFF  # ROM -1 marker for table/record bytes
PAL_A = 0xAFFF  # palette record head word 0
PAL_B = 0xCFC0  # palette record head word 1
MODE_DOLLAR = 0x24  # '$' slot mode with the +0x56 countdown
MODE_BANG = 0x21  # '!' slot mode with the +0x6C countdown
MODE_QUOTE = 0x22  # '"' slot mode with the +0x6C countdown
MODE_HASH = 0x23  # '#' slot mode taking the nearest search
MODE_SPACE = 0x20  # ' ' cleared slot mode
GLYPH_MIN = 0x20  # mode bytes below this skip the dispatch
STATUS_DEAD = 2  # slot status taking the stepper path
CHASE_NEAR = 0x280  # weighted gap under this in a live slot sets 0x21
PAIR_SLOTS = 2  # two-entry table takes the pair-compare path
RESCALE_CAP = 0xA0  # rescale +0xC4 past this sheds 0xA0 with accum
GATE_LO = -0x10  # visibility gate low edge
GATE_HI = 0x100  # visibility gate high edge
VEL_FLOOR = -0x50000  # mover velocity floor after the 0x6000 pull
PUSH_MIN = 0x40  # weighted gap below this plants the 0x10000 push
MARBLE_SUB = 0x2C  # $18E6C spawn flavor for scattered marbles
MODE_DEAD = 2  # status-2 slot mode taking the stepper path
SPD_MARK = 0x70000  # $160D4 retarget travel long
REC_END = 0x38E  # spawn-record table end, exclusive
Q_END = 0x3DB  # spawn queue end, exclusive
QTOP = 0x3BC  # spawn queue base
PAL_BASE = 0xB00202  # palette block rebuilt by $26CFA
PAL_N = 8  # palette records rebuilt per call
PAL_STRIDE = 0x20  # palette record stride in bytes
SCAT_N = 0x60  # scatter rand bound for the nudge pair
SCAT_XY = 0x100  # scatter rand bound for the x word
SCAT_Y = 0x80  # scatter rand bound for the y word
SCAT_DIR = 8  # scatter rand bound for the -1 flavor direction
SCAT_DIR2 = 2  # scatter rand bound for the negative flavor direction
DIR_SHIFT = 11  # scatter direction word shift
X_OFF = 0x24  # scatter x base offset
X_SCALE = 0x10  # scatter x scale
Y_OFF = 0x30  # scatter y base offset
Y_SCALE = 0x10  # scatter y scale
N_OFF = 0x30  # scatter nudge base offset
N_SIDE = 0x10  # scatter nudge side step


def s16v(v):
    v &= 0xFFFF
    return v - 65536 if v >= SIGN16 else v


def wrap16(v):
    return v & 0xFFFF


def wrap32(v):
    return ((v + SIGN32) & 0xFFFFFFFF) - SIGN32


def absdiff(a, b):
    d = s16v(a - b)
    return -d if d < 0 else d


# $13A98: bounded RNG over the state word. The reduction
# uses a signed compare, matching the disassembly; the
# mask keeps results identical to an unsigned mod on
# every bound the game uses.
def randb(state, bound):
    mask = 0xFFFF0000
    work = bound & 0xFFFF
    while True:
        lo = state & 0xFF
        hi = (state >> 8) & 0xFF
        mixed = (lo ^ hi) & 0xFF
        if mixed == 0:
            mixed = 0x40
        state = ((state << 1) & 0xFFFF) | ((mixed >> 6) & 1)
        mask = ((mask << 1) | (mask >> 31)) & 0xFFFFFFFF
        work = (work >> 1) & 0xFFFF
        if work == 0:
            break
    if bound == 0:
        return state, 0
    r = (mask & 0xFFFF) & state
    n = bound & 0xFFFF
    while True:
        rs = r - 0x10000 if r >= SIGN16 else r
        ns = n - 0x10000 if n >= SIGN16 else n
        if ns > rs:
            break
        r = (r - n) & 0xFFFF
    return state, r


# $1A80A box overlap over two 6-word boxes at a and b.
# Mirrors the C port's alternating early-out chain
# exactly (including its one-sided z gate).
def boxover(mem, a, b):
    x1 = s16v(S.u16(mem, a))
    y1 = s16v(S.u16(mem, a + 2))
    z1 = s16v(S.u16(mem, a + 4))
    xw1 = s16v(S.u16(mem, a + 6))
    yh1 = s16v(S.u16(mem, a + 8))
    zd1 = s16v(S.u16(mem, a + 10))
    x2 = s16v(S.u16(mem, b))
    y2 = s16v(S.u16(mem, b + 2))
    z2 = s16v(S.u16(mem, b + 4))
    xw2 = s16v(S.u16(mem, b + 6))
    yh2 = s16v(S.u16(mem, b + 8))
    zd2 = s16v(S.u16(mem, b + 10))
    if x2 + y2 + z2 < xw1 + yh1 + zd1:
        if x1 + y1 + z1 < xw2 + yh2 + zd2:
            if y2 < yh1:
                if y1 < yh2:
                    if x2 < xw1:
                        if x1 < xw2:
                            if z2 < zd1:
                                return 1
                            return 0
                        return 1
                    return 0
                return 1
            return 0
        return 1
    return 0


# $15FE6: slot-pair compare for target selection.
def paircmp(mem, a, b):
    if S.s8(mem, a + 0x18) != 1 or S.s8(mem, b + 0x18) != 1:
        return 0
    if mem[b + 0x1B] == mem[a + 0x1B]:
        ta = s16v((S.s32(mem, b + 0x0C) >> 19) & 0xFFFF)
        tb = s16v((S.s32(mem, b + 0x10) >> 19) & 0xFFFF)
        sa = s16v((S.s32(mem, a + 0x0C) >> 19) & 0xFFFF)
        sb = s16v((S.s32(mem, a + 0x10) >> 19) & 0xFFFF)
        if s16v(ta + tb) < s16v(sa + sb):
            return 1
        return 0
    if S.s8(mem, b + 0x1B) < S.s8(mem, a + 0x1B):
        return 1
    return 0


# $253BC: snapshot position-derived work fields when
# +0x36 is clear.
def syncpos(mem, slot):
    if mem[slot + 0x36] != 0:
        return
    tx = (S.s32(mem, slot + 0x0C) >> 19) & 0xFFFF
    ty = (S.s32(mem, slot + 0x10) >> 19) & 0xFFFF
    S.put16(mem, slot + 0x32, tx)
    S.put16(mem, slot + 0x34, ty)
    S.put32(mem, slot + 0x2A, S.u32(mem, slot + 0x14))
    mem[slot + 0x1D] = mem[slot + 0x1B]


# $15D10: nearest-record search over the 6-byte table at
# slot+0x72. Plants the best record address at +0x6E.
def nearest(mem, slot, d6in=0):
    d5 = s16v((S.s32(mem, slot + 0x0C) >> 19) & 0xFFFF)
    d4 = s16v((S.s32(mem, slot + 0x10) >> 19) & 0xFFFF)
    best = 0x400
    at = d6in
    a1 = S.u32(mem, slot + 0x72)
    while True:
        if S.s8(mem, a1) == -1 or S.s8(mem, a1 + 1) == -1:
            break
        dx = s16v(d5 - S.s8(mem, a1))
        dy = s16v(d4 - S.s8(mem, a1 + 1))
        m = metric(abs(dx) & 0xFFFF, abs(dy) & 0xFFFF)
        if m < best:
            best = m
            at = a1
        a1 += 6
    S.put32(mem, slot + 0x6E, at)
    return at


def metric(ax, ay):
    dx = (ax * 16) & 0xFFFF
    dy = (ay * 16) & 0xFFFF
    if dx <= dy:
        return (dy + 3 * (dx >> 3)) & 0xFFFF
    return (dx + 3 * (dy >> 3)) & 0xFFFF


# $160D4: re-target a slot: mode 0x23, nearest-record
# refresh, and the +0x68 long set to 0x70000.
def retarget(mem, slot):
    mem[slot + 0x1A] = 0x23
    nearest(mem, slot)
    S.put32(mem, slot + 0x68, 0x70000)


# $1281C: visibility gate. Clears +0x1C, sets it when
# the slot y at +0x20 falls in [-0x10, 0x100).
def gate(mem, slot):
    mem[slot + 0x1C] = 0
    y = s16v(S.u16(mem, slot + 0x20))
    if GATE_LO < y < GATE_HI:
        mem[slot + 0x1C] = 1
        return 1
    return 0


# $158F6: slot dispatcher. Skips status-0 slots, counts
# down type '!'/'"' slots at +0x6C and type '$' slots at
# +0x56 into retargets, runs status-2 slots through the
# stepper, scroll, and gate and returns, and sends every
# other live slot through syncpos, mover, and the 121B8
# shell. The scroll flag arrives as the caller's leftover
# stack word; the live marble path leaves it nonzero.
def disp158f6(mem, slot, ctx, flag):
    e, st, cal = ctx
    if mem[slot + 0x18] == 0:
        return "skip"
    if S.s16(mem, slot + 0x6C) > 0:
        S.put16(mem, slot + 0x6C, (S.s16(mem, slot + 0x6C) - 1) & 0xFFFF)
        if S.s16(mem, slot + 0x6C) == 0 and mem[slot + 0x1A] in (MODE_BANG, MODE_QUOTE):
            retarget(mem, slot)
    if mem[slot + 0x1A] == MODE_DOLLAR:
        if mem[slot + 0x56] != 0:
            mem[slot + 0x56] = (mem[slot + 0x56] - 1) & 0xFF
        if mem[slot + 0x56] == 0:
            retarget(mem, slot)
    elif S.s8(mem, slot + 0x18) == STATUS_DEAD:
        R.step(mem, slot, e, st, cal)
        R.scroll(mem, slot, flag, e)
        gate(mem, slot)
        return "step"
    syncpos(mem, slot)
    mover(mem, slot, e)
    H.shell(mem, slot, e, st, cal)
    return "trio"


# $158CC: walk the 2-entry marble table at MARB0 stride
# 0x7C through the dispatcher.
def walk158cc(mem, ctx, flag):
    status = []
    slot = MARB0
    for _ in range(2):
        status.append(disp158f6(mem, slot, ctx, flag))
        slot += 0x7C
    return status


# $160AE: advance the +0x6E record pointer by the indexed
# byte times six.
def recadv(mem, slot, idx):
    rec = S.u32(mem, slot + 0x6E)
    nxt = S.u32(mem, slot + 0x72) + S.s8(mem, rec + 2 + idx) * 6
    S.put32(mem, slot + 0x6E, nxt & 0xFFFFFFFF)


# $15C46: waypoint pick. Best of four byte-indexed
# records against the 1EFF6 pointer-table position.
def waypick(mem, slot, e):
    best = 0x800
    at = 0
    tab = S.u32(mem, slot + 0x72)
    base = S.u32(mem, e["meff6"] + S.s16(mem, slot + 0x7A) * 4)
    for i in range(4):
        rec = tab + S.s8(mem, S.u32(mem, slot + 0x6E) + 2 + i) * 6
        dx = (S.s32(mem, base + 0x0C) >> 19) - S.s8(mem, rec)
        dy = (S.s32(mem, base + 0x10) >> 19) - S.s8(mem, rec + 1)
        u2 = absdiff(dx, 0)
        u3 = absdiff(dy, 0)
        if (u3 * 0x10) & 0xFFFF < (u2 * 0x10) & 0xFFFF:
            u = (u2 * 0x10 + (u3 & 0xFFF) * 6) & 0xFFFF
        else:
            u = (u3 * 0x10 + (u2 & 0xFFF) * 6) & 0xFFFF
        if u < best:
            best = u
            at = i
    return at


# $1605C: mode dispatcher. Space steps the record once,
# quote picks the best waypoint first.
def modeset(mem, slot, e):
    c = mem[slot + 0x1A]
    if c < GLYPH_MIN:
        return
    if c < MODE_BANG:
        recadv(mem, slot, 0)
    elif c != MODE_BANG and c == MODE_QUOTE:
        recadv(mem, slot, waypick(mem, slot, e))


# C-style truncating division, matching the 68010 DIVS.
def cdiv(x, y):
    q = abs(x) // abs(y)
    return -q if (x < 0) != (y < 0) else q


# $261BC: velocity rescale. Weighted speed through the
# 1EEF8 two-word window onto +0xC4 (primary slots only,
# minus 0xA0 past it with an accum(10)), then clamp
# toward thresh.
def rescale(mem, slot, e, thresh):
    u2 = S.u32(mem, slot)
    if u2 & SIGN32:
        u2 = (0 - u2) & 0xFFFFFFFF
    u3 = S.u32(mem, slot + 4)
    if u3 & SIGN32:
        u3 = (0 - u3) & 0xFFFFFFFF
    if u3 < u2:
        u2 = (u2 + ((u3 >> 3) & 0xFFFF) * 3) & 0xFFFFFFFF
    else:
        u2 = (u3 + ((u2 >> 3) & 0xFFFF) * 3) & 0xFFFFFFFF
    if e["primary"]:
        u1 = (u2 >> 15) & 0xF
        e0 = s16v(S.u16(mem, e["meef8"] + u1 * 2))
        e1 = s16v(S.u16(mem, e["meef8"] + (u1 + 1) * 2))
        step = s16v((e0 + (e1 - e0) * ((u2 >> 12) & 7)) >> 3)
        v = s16v(S.s16(mem, slot + 0xC4) + (step >> 9))
        S.put16(mem, slot + 0xC4, v & 0xFFFF)
        if v > RESCALE_CAP:
            S.put16(mem, slot + 0xC4, (v - RESCALE_CAP) & 0xFFFF)
            accum(mem, slot, e["accflag"], 10)
    if thresh < u2:
        s4 = s16v((thresh << 6) // ((u2 >> 8) & 0xFFFF))
        v0 = s16v(S.s32(mem, slot) >> 8)
        v1 = s16v(S.s32(mem, slot + 4) >> 8)
        S.put32(mem, slot, ((v0 * s4) >> 6) & 0xFFFFFFFF)
        S.put32(mem, slot + 4, ((v1 * s4) >> 6) & 0xFFFFFFFF)


# $28608: accumulate into the +0xBC long and set the
# flag byte bit selected by slot+0x19.
def accum(mem, slot, accflag, delta):
    S.put32(mem, slot + 0xBC, (S.u32(mem, slot + 0xBC) + delta) & 0xFFFFFFFF)
    mem[accflag] = mem[accflag] | (1 << (mem[slot + 0x19] & 0x3F)) & 0xFF


# $26196: threshold damp. 0x40000 in mode 0, 0x50000
# otherwise, then rescale.
def dampen(mem, slot, e):
    thresh = 0x40000 if mem[slot + 0x1A] == 0 else 0x50000
    rescale(mem, slot, e, thresh)


# $15DB6: match dispatcher. On a position match clear a
# 0x23 mode to 0x20, then run the nearest search or the
# chase.
def match(mem, slot, e):
    rec = S.u32(mem, slot + 0x6E)
    if s16v(S.s8(mem, rec)) == (S.s32(mem, slot + 0x0C) >> 19) and s16v(
        S.s8(mem, rec + 1)
    ) == (S.s32(mem, slot + 0x10) >> 19):
        if mem[slot + 0x1A] == MODE_HASH:
            mem[slot + 0x1A] = MODE_SPACE
        u = 1
    else:
        u = 0
    if mem[slot + 0x1A] == MODE_HASH:
        nearest(mem, slot)
    else:
        chase(mem, slot, u, e)


# $182BA: velocity mover. Match, fall clamp or
# record/offset steering, then dampen. The +0x24 mode
# branch is unreachable through match and stays for
# fidelity.
def fallclamp(mem, slot):
    # $182BA fall clamp: pull +0x08 down 0x6000, floor at
    # -0x50000. The ROM re-tests +0x36 here; the port
    # keeps the dead check for fidelity.
    if mem[slot + 0x36] != 0:
        v = wrap32(S.s32(mem, slot + 0x08) - 0x6000)
        S.put32(mem, slot + 0x08, v & 0xFFFFFFFF)
        if v < VEL_FLOOR:
            S.put32(mem, slot + 0x08, VEL_FLOOR & 0xFFFFFFFF)


def steer(mem, slot, e):
    rs = S.u32(mem, e["meff6"] + S.s16(mem, slot + 0x7A) * 4)
    cz = S.s8(mem, rs + 0x1A)
    if (
        mem[slot + 0x1A] == MODE_BANG
        and mem[rs + 0x18] == 1
        and mem[slot + 0x1B] == mem[rs + 0x1B]
        and cz in (0, 1, 5)
    ):
        i6 = S.s32(mem, rs + 0x0C) - S.s32(mem, slot + 0x0C)
        i8 = S.s32(mem, rs + 0x10) - S.s32(mem, slot + 0x10)
    else:
        rp = S.u32(mem, slot + 0x6E)
        i6 = S.s8(mem, rp) * 0x80000 - S.s32(mem, slot + 0x0C) + 0x40000
        i8 = S.s8(mem, rp + 1) * 0x80000 - S.s32(mem, slot + 0x10) + 0x40000
    return i6, i8


def push_calc(i6, i8):
    u3 = abs(i6) & 0xFFFFFFFF
    u3 = (u3 >> 12) & 0xFFFF
    u4 = abs(i8) & 0xFFFFFFFF
    u4 = (u4 >> 12) & 0xFFFF
    if u4 < u3:
        u3 = (u3 + ((u4 >> 3) & 0xFFFF) * 3) & 0xFFFF
    else:
        u3 = (u4 + ((u3 >> 3) & 0xFFFF) * 3) & 0xFFFF
    if u3 == 0:
        return 0, 0, u3
    return cdiv(i6, u3), cdiv(i8, u3), u3


def mover(mem, slot, e):
    match(mem, slot, e)
    if mem[slot + 0x36] == STATUS_DEAD:
        fallclamp(mem, slot)
    else:
        i6, i8 = steer(mem, slot, e)
        s7, s10, u3 = push_calc(i6, i8)
        if u3 < PUSH_MIN:
            S.put32(mem, slot + 0x68, 0x10000)
        s5 = s16v(S.u32(mem, slot + 0x68) >> 8)
        i2 = wrap32((s5 * s7 >> 4) - S.s32(mem, slot)) >> 5
        i9 = wrap32((s5 * s10 >> 4) - S.s32(mem, slot + 4)) >> 5
        if mem[slot + 0x1A] == MODE_DOLLAR:
            es = max(0x1F - mem[slot + 0x56], 0)
            i2 = s16v(i2 >> 13) * es * 8
            i9 = s16v(i9 >> 13) * es * 8
        S.put32(mem, slot, (S.s32(mem, slot) + i2) & 0xFFFFFFFF)
        S.put32(mem, slot + 4, (S.s32(mem, slot + 4) + i9) & 0xFFFFFFFF)
    dampen(mem, slot, e)


# $15E24: player-slot chase. Scan work RAM for a live
# same-class slot, pick the nearest by the weighted gap,
# update +0x7A and fold the mode through 0x21/0x22/0x20,
# then retarget on a changed '!' or run the mode tail.
def chase_pick(mem, slot, e):
    pu = e["wbase"]
    found = 0
    c = e["cslots"]
    for _ in range(e["nslots"]):
        if (
            mem[pu + 0x18] == 1
            and mem[slot + 0x1B] == mem[pu + 0x1B]
            and mem[pu + 0x36] != STATUS_DEAD
            and mem[pu + 0x1A] in (0, 1, 5)
        ):
            c = (c - 1) & 0xFF
            found = pu
        pu += 0xE2
    if c != e["nslots"]:
        if e["nslots"] == PAIR_SLOTS and c == 0:
            if paircmp(mem, e["wbase"] + 0xE2, e["wbase"]) != 0:
                found = e["wbase"] + 0xE2
            else:
                found = e["wbase"]
        d2 = wrap32(S.s32(mem, found + 0x0C) - S.s32(mem, slot + 0x0C))
        d3 = wrap32(S.s32(mem, found + 0x10) - S.s32(mem, slot + 0x10))
        u6 = abs(d3) >> 12
        if (u6 & 0xFFFF) < ((abs(d2) >> 12) & 0xFFFF):
            u6 = ((abs(d2) >> 12) & 0xFFFF) + (((u6 & 0xFFFF) >> 3) & 0xFFFF) * 3
        else:
            u6 = ((u6 & 0xFFFF) + (((abs(d2) >> 12) & 0xFFFF) >> 3) * 3) & 0xFFFFFFFF
        S.put16(mem, slot + 0x7A, S.s8(mem, found + 0x19) & 0xFFFF)
        return u6
    return None


def chase_fold(mem, slot, u6):
    if (
        u6 < CHASE_NEAR
        and (S.s16(mem, slot + 0x6C) != 0 or mem[slot + 0x1B] in (7, 9))
        and mem[slot + 0x36] == 0
    ):
        mem[slot + 0x1A] = MODE_BANG
    elif S.s16(mem, slot + 0x6C) != 0:
        mem[slot + 0x1A] = MODE_QUOTE
    elif mem[slot + 0x1A] != MODE_HASH:
        mem[slot + 0x1A] = MODE_SPACE


def chase(mem, slot, flag, e):
    c1 = S.s8(mem, slot + 0x1A)
    u6 = chase_pick(mem, slot, e)
    if u6 is not None:
        chase_fold(mem, slot, u6)
    elif mem[slot + 0x1A] != MODE_HASH:
        mem[slot + 0x1A] = MODE_SPACE
    if c1 != S.s8(mem, slot + 0x1A):
        if c1 == MODE_BANG:
            retarget(mem, slot)
        else:
            flag = 1
    if flag != 0:
        c2 = mem[slot + 0x1A]
        if c2 == MODE_BANG:
            s5 = 0xC0
        elif c2 == MODE_QUOTE:
            s5 = 0x80
        elif c2 in (MODE_SPACE, MODE_HASH):
            s5 = 0x70
        else:
            s5 = 0
        S.put32(mem, slot + 0x68, (s5 << 12) & 0xFFFFFFFF)
    if flag != 0:
        modeset(mem, slot, e)


# $26CFA: rebuild 8 palette records from the two
# alternating tables, keyed by fresh rand(2) bits.
# Each pick writes one 5-word head; the tail of each
# 32-byte record is left alone.
def palfire(mem, e, state):
    out = e["pal"]
    for i in range(8):
        state, bit = randb(state, 2)
        tab = e["ptab1"] if bit != 0 else e["ptab0"]
        src = tab + i * 12
        S.put16(mem, out, PAL_A)
        S.put16(mem, out + 2, PAL_B)
        S.put16(mem, out + 4, S.u16(mem, src))
        S.put16(mem, out + 6, S.u16(mem, src + 2))
        S.put16(mem, out + 8, S.u16(mem, src + 4))
        out += 0x20
    return state


# $18E6C box build: marble type 0x2C reads a zero box.
def hitbox00(mem, e):
    for i in range(6):
        S.put16(mem, e["scratch"] + 2 + i * 2, 0)


# $18E6C overlap test of the scratch box against the
# queued record's box table entry.
def overlap(mem, e, q):
    base = S.u32(mem, e["btab"] + S.s8(mem, q) * 4)
    return boxover(mem, base, e["scratch"] + 2)


# $18E6C: spawn-record insert. Build the box for a
# flavor and index, then queue the spawn record at the
# first overlapping or empty entry.
def espawn(mem, e, sub, idx):
    mem[e["scratch"]] = sub & 0xFF
    mem[e["scratch"] + 1] = idx & 0xFF
    hitbox00(mem, e)
    q = e["q"]
    while q < e["qend"] and S.s8(mem, q) != -1 and overlap(mem, e, q) == 0:
        q += 1
    if q >= e["qend"]:
        return None
    s = e["spawn"]
    n = 0
    while s < e["send"] and mem[s] != 0:
        s += 0x0E
        n += 1
    if s >= e["send"]:
        return None
    mem[s] = sub & 0xFF
    mem[s + 1] = idx & 0xFF
    if S.s8(mem, q) != -1:
        p = q
        while p < e["qend"] and S.s8(mem, p) != -1:
            p += 1
        p -= 1
        while True:
            if p < e["qend"] - 1:
                mem[p + 1] = mem[p]
            if p == q:
                break
            p -= 1
    mem[q] = n & 0xFF
    return n


# $18CD2: PRNG scatter. Fill count records at the
# scatter base (stride 10), spawn each through the
# insert, and record the count. Flavor -1 rebuilds
# the palette first; a negative flavor picks the
# direction word from rand(8) (-1) or rand(2), and
# any other flavor is stored directly, shifted up 11.
def scatter(mem, e, count, flavor):
    state = S.u16(mem, e["randst"])
    if flavor == -1:
        state = palfire(mem, e, state)
    rec = e["arec"]
    for i in range(count):
        state, r = randb(state, 0x100)
        S.put16(mem, rec, ((r & 0xFF) + 0x24) * 0x10)
        state, r = randb(state, 0x80)
        S.put16(mem, rec + 2, (r + 0x30) * 0x10)
        state, r = randb(state, 0x60)
        v = r - 0x30
        if v < 0:
            S.put16(mem, rec + 4, (v - 0x10) & 0xFFFF)
        else:
            S.put16(mem, rec + 4, (v + 0x10) & 0xFFFF)
        state, r = randb(state, 0x60)
        v = r - 0x30
        if v < 0:
            S.put16(mem, rec + 6, (v - 0x10) & 0xFFFF)
        else:
            S.put16(mem, rec + 6, (v + 0x10) & 0xFFFF)
        if flavor < 0:
            if flavor == -1:
                state, r = randb(state, 8)
            else:
                state, r = randb(state, 2)
            S.put16(mem, rec + 8, (r << 11) & 0xFFFF)
        else:
            S.put16(mem, rec + 8, (flavor << 11) & 0xFFFF)
        espawn(mem, e, 0x2C, i)
        rec += 10
    S.put16(mem, e["randst"], state)
    mem[e["count"]] = count & 0xFF


def atl_keys():
    # Mover, scatter, and marble-scratch addresses. The
    # marble slots sit off both player bases so every
    # primary-gated arm stays shut.
    return {
        "wbase": WBASE,
        "nslots": NSLOTS,
        "cslots": CSLOTS,
        "meff6": MEFF6,
        "meef8": MEEF8,
        "primary": 0,
        "accflag": ACCFLAG,
        "arec": AREC,
        "pal": PAL,
        "ptab0": PTAB,
        "ptab1": PTAB + 0x60,
        "randst": RANDST,
        "q": QTAB,
        "qend": QTAB + 0x1C,
        "spawn": SPAWN,
        "send": SPAWN + 0x100,
        "btab": BTAB,
        "scratch": SCR,
        "count": COUNT,
    }


def fresh_r():
    # Status-2 world: R tables plus atl scratch.
    mem = bytearray(MEMSZ)
    st, e = R.engine_tables()
    e.update(atl_keys())
    mem[S.DIS] = 1
    mem[S.LATCH] = 0
    cal = R.Callee(st, e)
    return mem, e, st, cal


def fresh_h():
    # Trio world: H tables plus atl scratch. Marble
    # slots stay off the H player base (non-primary).
    mem = bytearray(MEMSZ)
    e = H.base_env()
    e.update(atl_keys())
    st = H.script_st()
    mem[S.DIS] = 1
    mem[S.LATCH] = 0
    cal = R.Callee(st, e)
    return mem, e, st, cal


def ck(label, cond):
    print(f'    check(({cond}), "{label}");')


def hx(v, w=8):
    return f"0x{v & ((1 << (w * 4)) - 1):0{w}X}"


def v_scatter():
    # S0: count-2 scatter, explicit flavor, fixed rand state.
    mem, e, _st, _cal = fresh_r()
    n = 2
    S.put16(mem, e["randst"], 0x1234)
    scatter(mem, e, n, 5)
    print("    /* S0: count-2 explicit-flavor scatter */")
    ck("s0 count", "mem[0x2B43] == 2")
    for i in range(2):
        rec = AREC + i * 10
        ck(f"s0 rec{i} x", f"get16(mem, {hex(rec)}) == {hx(S.u16(mem, rec), 4)}")
        ck(
            f"s0 rec{i} y",
            f"get16(mem, {hex(rec + 2)}) == {hx(S.u16(mem, rec + 2), 4)}",
        )
        ck(
            f"s0 rec{i} dir",
            f"get16(mem, {hex(rec + 8)}) == 0x{(5 << 11) & 0xFFFF:04X}",
        )
    assert S.u16(mem, AREC + 8) == (5 << 11) & 0xFFFF
    assert mem[e["count"]] == n
    # S1: flavor -1 rebuilds the palette and rolls rand(8) dirs.
    mem, e, _st, _cal = fresh_r()
    S.put16(mem, e["randst"], 0x1234)
    S.put16(mem, e["ptab0"], 0x1111)
    S.put16(mem, e["ptab0"] + 2, 0x2222)
    S.put16(mem, e["ptab0"] + 4, 0x3333)
    S.put16(mem, e["ptab1"], 0x4444)
    S.put16(mem, e["ptab1"] + 2, 0x5555)
    S.put16(mem, e["ptab1"] + 4, 0x6666)
    scatter(mem, e, 1, -1)
    print("    /* S1: flavor -1 palette rebuild plus rand8 dir */")
    ck("s1 count", "mem[0x2B43] == 1")
    ck(
        "s1 pal0",
        "get16(mem, 0x2200) == 0xAFFF && get16(mem, 0x2202) == 0xCFC0",
    )
    assert S.u16(mem, PAL) == PAL_A
    assert S.u16(mem, PAL + 2) == PAL_B
    # S2: negative flavor other than -1 rolls rand(2) dirs.
    mem, e, _st, _cal = fresh_r()
    S.put16(mem, e["randst"], 0x1234)
    scatter(mem, e, 1, -2)
    print("    /* S2: negative flavor rand2 dir, no palette touch */")
    assert S.u16(mem, PAL) == 0
    assert mem[e["count"]] == 1
    # S3: count zero plants nothing but records the count.
    mem, e, _st, _cal = fresh_r()
    S.put16(mem, e["randst"], 0x1234)
    scatter(mem, e, 0, 5)
    print("    /* S3: zero-count scatter */")
    ck("s3 count", f"mem[0x2B43] == {mem[e['count']]}")
    ck("s3 untouched", f"get32(mem, 0x2100) == {hx(S.u32(mem, AREC))}")
    assert mem[e["count"]] == 0
    assert S.u32(mem, AREC) == 0
    # E1: full queue drops the spawn.
    mem, e, _st, _cal = fresh_r()
    for i in range(0x1C):
        mem[e["q"] + i] = 1
    assert espawn(mem, e, 0x2C, 7) is None
    print("    /* E1: full queue drops the spawn */")
    ck("e1 kept", "mem[0x2480] == 0")
    assert mem[e["spawn"]] == 0


def v_espawn():
    mem, e, _st, _cal = fresh_r()
    # E2: full table drops the spawn.
    mem[e["q"]] = NONE_B
    for i in range(0x100):
        mem[e["spawn"] + i] = 1
    assert espawn(mem, e, 0x2C, 7) is None
    print("    /* E2: full table drops the spawn */")
    ck("e2 kept", "mem[0x2420] == 0xFF")
    assert mem[e["q"]] == NONE_B


def stage_trio(mem, e):
    # Trio fixture: countdown-armed marble, dead wbase
    # table, fixed +0x72 record list, zeroed extents,
    # and an out-of-range y for the gate arm.
    slot = MARB0
    mem[slot + 0x18] = 1
    mem[slot + 0x1A] = 0x21
    S.put16(mem, slot + 0x6C, 1)
    S.put32(mem, slot + 0x0C, 0x00000080)
    S.put32(mem, slot + 0x10, 0x00000080)
    S.put32(mem, slot + 0x14, 0x00000000)
    S.put32(mem, slot + 0x00, 0)
    S.put32(mem, slot + 0x04, 0)
    S.put32(mem, slot + 0x08, 0)
    S.put16(mem, slot + 0x20, 0x0200)
    mem[slot + 0x1B] = 7
    mem[slot + 0x58] = 0x17
    mem[slot + 0x59] = 3
    S.put32(mem, slot + 0x72, 0x2400)
    mem[0x2400] = 2
    mem[0x2400 + 1] = 3
    mem[0x2400 + 2] = 0
    mem[0x2400 + 3] = 0
    mem[0x2400 + 4] = 0
    mem[0x2400 + 5] = 0
    mem[0x2400 + 6] = 0xFF
    S.put16(mem, e["g696"], 16)
    S.put16(mem, e["h97e"], 0xFEAC)
    mem[MARB1 + 0x18] = 0


def stage_scroll(e, mem):
    # Scroll fixture: stage the quantize block with the
    # slot high words, seed tile indices mismatched so
    # the walk rebuilds, and bind an empty pi record
    # (smax 0 zeroes the cache).
    S.put16(mem, e["h97e"], 0x40)
    S.put16(mem, e["disp"] + 0x10, 0x0080)
    S.put16(mem, e["disp"] + 0x12, 0x0080)
    S.put16(mem, e["g696"], 0)
    S.put16(mem, e["g698"], 0)
    S.put32(mem, e["pib"], 0x2B50)
    S.put16(mem, 0x2B50 + 0x18, 0)


def v_d0():
    # D0: both slots dead, the walk skips both.
    mem, e, st, cal = fresh_r()
    mem[MARB0 + 0x18] = 0
    mem[MARB1 + 0x18] = 0
    mem[MARB0 + 0x1A] = 0x21
    got = walk158cc(mem, (e, st, cal), 1)
    assert got == ["skip", "skip"], got
    print("    /* D0: walk skips dead slots */")
    ck("d0 skip", "mem[0x2000] == 0")
    ck("d0 mode", "mem[0x201A] == 0x21")


def v_d1():
    # D1: countdown '!' arm runs retarget then the trio.
    mem, e, st, cal = fresh_h()
    stage_trio(mem, e)
    got = walk158cc(mem, (e, st, cal), 1)
    assert got == ["trio", "skip"], got
    print("    /* D1: countdown '!' arm retargets then runs trio */")
    ck("d1 mode", f"mem[0x201A] == 0x{mem[MARB0 + 0x1A]:02X}")
    ck("d1 vel", f"get32(mem, 0x2000) == {hx(S.u32(mem, MARB0))}")
    ck("d1 vely", f"get32(mem, 0x2004) == {hx(S.u32(mem, MARB0 + 4))}")
    ck("d1 rec", f"get32(mem, 0x206E) == {hx(S.u32(mem, MARB0 + 0x6E))}")
    ck("d1 y", f"get16(mem, 0x2020) == {hx(S.u16(mem, MARB0 + 0x20), 4)}")
    ck("d1 hist", f"get32(mem, 0x201E) == {hx(S.u32(mem, MARB0 + 0x1E))}")
    ck("d1 hist2", f"get32(mem, 0x2022) == {hx(S.u32(mem, MARB0 + 0x22))}")
    ck("d1 gate", f"mem[0x201C] == {mem[MARB0 + 0x1C]}")
    ck("d1 push", f"get32(mem, 0x2068) == {hx(S.u32(mem, MARB0 + 0x68))}")
    ck("d1 dir", f"mem[0x201D] == {mem[MARB0 + 0x1D]}")


def v_d3():
    # D3: '$' countdown ticks without firing, then the
    # trio folds the mode to 0x20 and runs the mode tail.
    mem, e, st, cal = fresh_h()
    stage_trio(mem, e)
    mem[MARB0 + 0x1A] = MODE_DOLLAR
    mem[MARB0 + 0x56] = 2
    got = walk158cc(mem, (e, st, cal), 1)
    assert got == ["trio", "skip"], got
    print("    /* D3: '$' countdown plus trio mode fold */")
    ck("d3 mode", f"mem[0x201A] == 0x{mem[MARB0 + 0x1A]:02X}")
    ck("d3 count", f"mem[0x2056] == {mem[MARB0 + 0x56]}")
    ck("d3 push", f"get32(mem, 0x2068) == {hx(S.u32(mem, MARB0 + 0x68))}")


def v_d2():
    # D2: status-2 slot ticks the stepper, publishes plus
    # rebuilds through the scroll, and runs the gate.
    mem, e, st, cal = fresh_r()
    stage_scroll(e, mem)
    slot = MARB0
    mem[slot + 0x18] = 2
    mem[slot + 0x1A] = 0x20
    mem[slot + 0x1B] = 7
    S.put32(mem, slot, 0)
    S.put32(mem, slot + 4, 0)
    S.put32(mem, slot + 0x08, 0)
    S.put32(mem, slot + 0x0C, 0x00800000)
    S.put32(mem, slot + 0x10, 0x00800000)
    S.put32(mem, slot + 0x14, 0x00400000)
    S.put16(mem, slot + 0x20, 0x0200)
    mem[slot + 0x24] = 0
    mem[slot + 0x25] = 0
    mem[slot + 0x58] = 0x12
    mem[slot + 0x59] = 0
    S.put32(mem, slot + 0x1E, 0)
    S.put32(mem, slot + 0x22, 0)
    mem[slot + 0x5F] = 0
    mem[slot + 0x60] = 5
    mem[MARB1 + 0x18] = 0
    for a in range(32):
        mem[R.E1C28 + a] = 0xFF
    got = walk158cc(mem, (e, st, cal), 1)
    assert got == ["step", "skip"], got
    print("    /* D2: status-2 stepper plus scroll plus gate */")
    ck("d2 tick", f"mem[0x205F] == 0x{mem[slot + 0x5F]:02X}")
    ck("d2 pub", "get16(mem, 0x1350) == 0x0080")
    ck("d2 puby", "get16(mem, 0x1352) == 0x0080")
    ck("d2 quant", "get16(mem, 0x13B6) == 16")
    ck("d2 quanty", "get16(mem, 0x13B8) == 16")
    ck("d2 out", "get32(mem, 0x1500) == 0")
    ck("d2 out tail", "get32(mem, 0x1520) == 0")
    ck("d2 hist", f"get32(mem, 0x201E) == {hx(S.u32(mem, slot + 0x1E))}")
    ck("d2 y", f"get16(mem, 0x2020) == {hx(S.u16(mem, slot + 0x20), 4)}")
    ck("d2 gate", f"mem[0x201C] == {mem[slot + 0x1C]}")
    ck("d2 vel", "get32(mem, 0x2008) == 0")
    ck("d2 z", "get32(mem, 0x2014) == 0x00400000")
    ck("d2 mode", "mem[0x201A] == 0x20")


def stage_mover(mem, e):
    # Two-entry player table: slot 0 live same-class,
    # slot 1 dead. Eff6 points at a record with a +1/+1
    # tile delta; eef8 holds a flat ramp.
    mem[e["wbase"] + 0x18] = 1
    mem[e["wbase"] + 0x1B] = 7
    mem[e["wbase"] + 0x1A] = 1
    S.put16(mem, e["wbase"] + 0x0C, 0x0080)
    S.put16(mem, e["wbase"] + 0x10, 0x0080)
    mem[e["wbase"] + 0x1B] = 7
    S.put32(mem, e["meff6"], 0x3000)
    S.put16(mem, 0x3000 + 0x0C, 0x0083)
    S.put16(mem, 0x3000 + 0x10, 0x0083)
    for i in range(17):
        S.put16(mem, e["meef8"] + i * 2, 0x100 * (i + 1))


def v_mover():
    # M0: unmatched chase keeps mode, mover steers zero
    # velocity, dampen leaves it alone.
    mem, e, _st, _cal = fresh_r()
    stage_mover(mem, e)
    slot = MARB0
    mem[slot + 0x18] = 1
    mem[slot + 0x1B] = 9
    mem[slot + 0x1A] = 0x20
    S.put16(mem, slot + 0x0C, 0x0080)
    S.put16(mem, slot + 0x10, 0x0080)
    S.put32(mem, slot + 0x68, 0)
    S.put32(mem, slot, 0)
    S.put32(mem, slot + 4, 0)
    S.put32(mem, slot + 0x72, 0x3100)
    mem[0x3100] = 0
    mem[0x3100 + 1] = 0
    mem[0x3100 + 2] = 0xFF
    mover(mem, slot, e)
    print("    /* M0: quiet chase plus steer plus dampen */")
    ck("m0 mode", f"mem[0x201A] == 0x{mem[slot + 0x1A]:02X}")
    ck("m0 vx", f"get32(mem, 0x2000) == {hx(S.u32(mem, slot))}")
    ck("m0 vy", f"get32(mem, 0x2004) == {hx(S.u32(mem, slot + 4))}")
    ck("m0 rec", f"get32(mem, 0x206E) == {hx(S.u32(mem, slot + 0x6E))}")
    assert mem[slot + 0x18] == 1
    # M1: dampen clamps a hot velocity toward the thresh.
    mem, e, _st, _cal = fresh_r()
    stage_mover(mem, e)
    slot = MARB0
    mem[slot + 0x18] = 1
    mem[slot + 0x1A] = 0x20
    mem[slot + 0x1B] = 9
    S.put32(mem, slot, 0x00400000)
    S.put32(mem, slot + 4, 0xFFC00000)
    S.put32(mem, slot + 0x68, 0)
    S.put32(mem, slot + 0x72, 0x3100)
    mem[0x3100] = 0
    mem[0x3100 + 1] = 0
    mem[0x3100 + 2] = 0xFF
    dampen(mem, slot, e)
    print("    /* M1: dampen clamps hot velocity */")
    ck("m1 vx", f"get32(mem, 0x2000) == {hx(S.u32(mem, slot))}")
    ck("m1 vy", f"get32(mem, 0x2004) == {hx(S.u32(mem, slot + 4))}")


if __name__ == "__main__":
    print("    /* generated by tests/models/atl_model.py */")
    v_scatter()
    v_espawn()
    v_d0()
    v_d1()
    v_d2()
    v_d3()
    v_mover()
