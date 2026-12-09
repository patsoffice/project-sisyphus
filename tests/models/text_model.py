#!/usr/bin/env python3
"""Cross-model for k74: the $1365C text/class
transition engine plus the $18A1E text position packer.

Written from the Ghidra disassembly and live Phosphor reads,
reusing the validated T1b interpreter (tests/models/script_model.py)
for the script runs: a second transcription by the same author
that catches slips, not shared misreadings. Big-endian 68000
semantics throughout.

Usage: python3 text_model.py  (prints vectors as C checks)
"""

import script_model as S

TAB = 0x1000
RECB = 0x1100
S696 = 0x1200
S698 = 0x1202
S69A = 0x1204
S69C = 0x1206
ATTR = 0x1208
VEL0 = 0x1300
VEL1 = 0x1310
SNDT = 0x1320
QCUR = 0x1340
QBUF = 0x1350
QCAPV = 0x136F
ACC = 0x1370
AWT = 0x1380
AWL = 0x13B0
TPREC = 0x1400
G690 = 0x1420
G692 = 0x1422
H97E = 0x1424
STAB2 = 0x1500
SCRB2 = 0x1520
SCRD2 = 0x1540

SIGN16 = 0x8000  # word reads at/above this are negative
NONE_B = 0xFF  # ROM -1 marker for class/attr/record bytes
MODE_DEAD = 2  # slot mode that skips the attr path
SKIP_SECOND = 2  # probe state that skips the $3B jingle
MODE_RECCTL = 4  # record mode that runs the recctl treatment
MODE_SCRIPT = 2  # record mode that runs the flavor treatment
LOOP_CLS = 4  # class taking the class-4 record loop
LOOP_STATE = 3  # probe state taking the class-4 record loop
FLAV_SCRB = 0x0B  # record flavor planting the SCRB2 block
FLAV_SCRD = 0x0D  # record flavor planting the SCRD2 block


def s16v(v):
    v &= 0xFFFF
    return v - 65536 if v >= SIGN16 else v


def textpos(mem, rec, t):
    """Run $18A1E."""
    if S.s8(mem, rec + 10) == -1:
        return
    S.put16(mem, t["g690"], S.u16(mem, rec))
    S.put16(mem, t["g692"], S.u16(mem, rec + 2))
    a = S.u16(mem, t["g690"])
    b = S.u16(mem, t["g692"])
    hi = ((b - a) & 0xFFFF) + 0x88
    hi &= 0xFFFF
    avg = (s16v(a) + s16v(b)) >> 1
    lo = (S.u16(mem, rec + 4) + S.u16(mem, t["h97e"]) + 0x54 - (avg & 0xFFFF)) & 0xFFFF
    S.put32(mem, rec + 6, (hi << 16) | lo)


def award(mem, slot, idx, t):
    delta = s16v(S.u16(mem, t["awt"] + (idx & 0xFF) * 2))
    S.put32(mem, slot + 0xBC, (S.s32(mem, slot + 0xBC) + delta) & 0xFFFFFFFF)
    mem[t["acc"]] = mem[t["acc"]] | ((1 << (mem[slot + 0x19] & 0x3F)) & 0xFF)
    S.put32(mem, slot + 0xD4, S.u32(mem, t["awl"] + (idx & 0xFF) * 4))
    mem[slot + 0x70] = 0
    mem[slot + 0x68] = 0
    mem[slot + 0x69] = 0xFF
    mem[slot + 0xD8] = 1


def scan_found(hdr, cur, new):
    """Scan one record for current/new marble hits. hdr is the
    (d5, d6, lim) record header the walk already read, passed
    as one tuple; cur/new are the current/new (x, y) point
    pairs. Pure: no memory traffic of its own."""
    d5, d6, lim = hdr
    d6a = -d6 if d6 < 0 else d6
    if d5 < 0:
        d3, local = 1, -d5
        if d6a != cur[1] and d6a != new[1]:
            return False, False
    else:
        d3, local = 0, d6a
        if d5 != cur[0] and d5 != new[0]:
            return False, False
    found_cur = False
    found_new = False
    a = local
    while a <= lim:
        l6, l8 = (a, d6a) if d3 else (d5, a)
        if l6 == cur[0] and l8 == cur[1]:
            found_cur = True
        if l6 == new[0] and l8 == new[1]:
            found_new = True
        a += 1
    return found_cur, found_new


def take_attr(mem, slot, e, st, cal):
    """Run the attr/award leg of a class take. Re-reads the
    probe state so the helper stays at five params."""
    s = s16v(S.u16(mem, e["state"]))
    if mem[e["attr"]] == NONE_B and mem[slot + 0x18] != MODE_DEAD:
        mem[e["attr"]] = mem[slot + 0x19]
        v = (S.s8(mem, slot + 0x19) + (2 if s > 0 else 0) + 4) & 0xFF
        cal.qpush(mem, v)
        award(mem, slot, (s * 2 + 3) & 0xFF, st)


def park_vels(mem, slot, e):
    """Plant the post-take velocity from the publish block."""
    s = s16v(S.u16(mem, e["state"]))
    S.put32(mem, slot + 0, (S.s8(mem, e["vel0"] + s) << 16) & 0xFFFFFFFF)
    S.put32(mem, slot + 4, (S.s8(mem, e["vel1"] + s) << 16) & 0xFFFFFFFF)


def rec_loop(mem, e, st, cal):
    """Run the class-4 record loop over the live records."""
    for i in range(25):
        r = e["rec"] + i * 0x56
        if S.u8(mem, r + 0x18) != 1:
            continue
        if S.u8(mem, r + 0x1A) == MODE_RECCTL:
            cal.recctl(mem, r, 1, 0)
        elif S.u8(mem, r + 0x1A) == MODE_SCRIPT:
            if mem[r + 0x1F] == FLAV_SCRB:
                S.put32(mem, r + 0x36, e["scr0b2"])
            elif mem[r + 0x1F] == FLAV_SCRD:
                S.put32(mem, r + 0x36, e["scr0d2"])
            if mem[r + 0x1F] in (FLAV_SCRB, FLAV_SCRD):
                cl = mem[r + 0x1B]
                cal.sound(mem, S.u32(mem, e["stab2"] + (cl - 0x1E) * 4))
                S.interp(mem, r, st, cal)


def text1365c(mem, slot, e, st, cal):
    """Run $1365C. e carries engine cells, st the script tables."""
    s = s16v(S.u16(mem, e["state"]))
    a1 = s16v(S.u16(mem, e["s696"]))
    a4 = s16v(S.u16(mem, e["s698"]))
    c0 = s16v(S.u16(mem, e["s69a"]))
    c1 = s16v(S.u16(mem, e["s69c"]))
    if a1 == c0 and a4 == c1:
        return
    saved = mem[slot + 0x1B]
    base = S.u32(mem, e["tab"] + ((s * 4) & 0xFFFF))
    cur = (a1, a4)
    new = (c0, c1)
    a0 = base - 6
    while True:
        a0 += 6
        d5 = S.s8(mem, a0)
        d6 = S.s8(mem, a0 + 1)
        lim = S.s8(mem, a0 + 2)
        found_cur, found_new = scan_found((d5, d6, lim), cur, new)
        if found_new and not found_cur:
            d6a = -d6 if d6 < 0 else d6
            take3 = a4 <= d6a if d5 < 0 else a1 <= d5
            cls = mem[a0 + 3] if take3 else mem[a0 + 4]
            mem[slot + 0x1B] = cls
            if cls == NONE_B:
                take_attr(mem, slot, e, st, cal)
                mem[slot + 0x6D] = mem[slot + 0x6E]
                mem[slot + 0x6E] = 0xFF
                cal.diesound(mem, s)
                mem[slot + 0x1A] = 6
                if s == 0 and saved in (3, 4):
                    S.put32(mem, slot + 0, 0)
                    S.put32(mem, slot + 4, 0)
                else:
                    park_vels(mem, slot, e)
                mem[slot + 0x57] = 0x1E
                cal.sound(mem, S.u32(mem, e["sndtab"] + mem[slot + 0x19] * 4))
            elif cls == LOOP_CLS and s == LOOP_STATE:
                rec_loop(mem, e, st, cal)
            if saved == mem[slot + 0x1B]:
                return
            S.requester(mem, slot, st, cal)
            return
        if mem[a0 + 3] == NONE_B and mem[a0 + 4] == NONE_B:
            return


class Cal2(S.Callee):
    def qpush(self, mem, v):
        t = self.t
        cur = S.u32(mem, t["qcur"])
        S.put8(mem, cur, v)
        cur += 1
        cur = min(cur, t["qcap"])
        S.put32(mem, t["qcur"], cur)

    def diesound(self, mem, s):
        self.sound(mem, 0x3A)
        if s != SKIP_SECOND:
            self.sound(mem, 0x3B)


def ck(label, cond):
    print(f'    check(({cond}), "{label}");')


def hx(v, w=8):
    return f"0x{v & ((1 << (w * 4)) - 1):0{w}X}u"


def run_vectors():
    # E0: textpos packs the display word
    mem = bytearray(0x2000)
    S.put16(mem, TPREC, 0x0100)
    S.put16(mem, TPREC + 2, 0x0200)
    S.put16(mem, TPREC + 4, 0x0030)
    mem[TPREC + 10] = 0
    S.put16(mem, H97E, 0x0040)
    t = {"g690": G690, "g692": G692, "h97e": H97E}
    textpos(mem, TPREC, t)
    print("    /* E0: textpos */")
    ck("e0 g0", "get16(mem, G690) == 0x0100u")
    ck("e0 g2", "get16(mem, G692) == 0x0200u")
    ck(
        "e0 pack",
        "get32(mem, TPREC + 6) == 0x%08Xu"
        % (((0x200 - 0x100) + 0x88) << 16 | ((0x30 + 0x40 + 0x54 - 0x180) & 0xFFFF)),
    )
    # E1: guard -1 skips
    mem = bytearray(0x2000)
    S.put16(mem, TPREC, 0x0100)
    mem[TPREC + 10] = 0xFF
    textpos(mem, TPREC, t)
    print("    /* E1: textpos guard */")
    ck("e1 skip", "get16(mem, G690) == 0 && get32(mem, TPREC + 6) == 0")


def engine_tables():
    st = S.base_tables()
    st["stab"] = STAB2
    st["qcur"] = QCUR
    st["qcap"] = QCAPV
    st["acc"] = ACC
    st["awt"] = AWT
    st["awl"] = AWL
    e = {
        "state": S.RSTATE,
        "s696": S696,
        "s698": S698,
        "s69a": S69A,
        "s69c": S69C,
        "attr": ATTR,
        "tab": TAB,
        "vel0": VEL0,
        "vel1": VEL1,
        "sndtab": SNDT,
        "rec": S.RREC,
        "stab2": STAB2,
        "scr0b2": SCRB2,
        "scr0d2": SCRD2,
    }
    return st, e


def fresh_eng():
    mem = bytearray(0x2000)
    st, e = engine_tables()
    cal = Cal2(st)
    mem[S.LATCH] = 0xFF
    return mem, st, e, cal


def wrec(mem, addr, *bs):
    b0, b1, lim, ca, cb = bs
    mem[addr] = b0 & 0xFF
    mem[addr + 1] = b1 & 0xFF
    mem[addr + 2] = lim & 0xFF
    mem[addr + 3] = ca & 0xFF
    mem[addr + 4] = cb & 0xFF
    mem[addr + 5] = 0


def t0():
    # T0: scroll pairs unchanged, early return
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S696, 5)
    S.put16(mem, S698, 7)
    S.put16(mem, S69A, 5)
    S.put16(mem, S69C, 7)
    mem[S.SLOT + 0x1B] = 3
    text1365c(mem, S.SLOT, e, st, cal)
    print("    /* T0: no change */")
    ck("t0 cls", "mem[SLOT + 0x1B] == 3")
    ck("t0 quiet", "mem[LATCH] == 0xFF")


def t1():
    # T1: transition to -1 with the attr path
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S.RSTATE, 3)
    S.put16(mem, S696, 1)
    S.put16(mem, S698, 2)
    S.put16(mem, S69A, 5)
    S.put16(mem, S69C, 9)
    mem[ATTR] = 0xFF
    mem[S.SLOT + 0x1B] = 5
    mem[S.SLOT + 0x19] = 7
    mem[S.SLOT + 0x18] = 0
    S.put32(mem, TAB + 12, RECB)
    wrec(mem, RECB, 5, 7, 10, 0xFF, 9)
    wrec(mem, RECB + 6, 0, 0, 0, 0xFF, 0xFF)
    mem[VEL0 + 3] = 0x00
    mem[VEL1 + 3] = 0x02
    S.put32(mem, SNDT + 7 * 4, 0x18)
    S.put32(mem, QCUR, QBUF)
    S.put16(mem, AWT + 18, 0x0044)
    S.put32(mem, AWL + 36, 0xABCD1234)
    text1365c(mem, S.SLOT, e, st, cal)
    print(f"    /* T1: attr path, sounds={cal.sounds} */")
    ck("t1 cls", "mem[SLOT + 0x1B] == 0xFF")
    ck("t1 attr", "mem[ATTR] == 7")
    ck("t1 q", f"mem[QBUF] == 13 && get32(mem, QCUR) == {hx(QBUF + 1)}")
    ck("t1 acc", "get32(mem, SLOT + 0xBC) == 0x44u")
    ck("t1 accf", "mem[ACC] == 0x80")
    ck("t1 awl", "get32(mem, SLOT + 0xD4) == 0xABCD1234u")
    ck("t1 6d", "mem[SLOT + 0x6D] == 0 && mem[SLOT + 0x6E] == 0xFF")
    ck("t1 mode", "mem[SLOT + 0x1A] == 6")
    ck("t1 v0", "get32(mem, SLOT + 0x00) == 0x00000000u")
    ck("t1 v4", "get32(mem, SLOT + 0x04) == 0x00020000u")
    ck("t1 s57", "mem[SLOT + 0x57] == 0x1E")
    ck("t1 last", "mem[LATCH] == 0x18")


def t2():
    # T2: class-4 loop with recctl and a script run
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S.RSTATE, 3)
    S.put16(mem, S696, 1)
    S.put16(mem, S698, 2)
    S.put16(mem, S69A, 5)
    S.put16(mem, S69C, 9)
    mem[S.SLOT + 0x1B] = 9
    S.put32(mem, TAB + 12, RECB)
    wrec(mem, RECB, 5, 7, 10, 4, 9)
    wrec(mem, RECB + 6, 0, 0, 0, 0xFF, 0xFF)
    r0 = S.RREC
    mem[r0 + 0x18] = 1
    mem[r0 + 0x1A] = 4
    mem[r0 + 0x1B] = 0x20
    S.put32(mem, st["req"], r0)
    r1 = S.RREC + 0x56
    mem[r1 + 0x18] = 1
    mem[r1 + 0x1A] = 2
    mem[r1 + 0x1B] = 0x20
    mem[r1 + 0x1F] = 0x0B
    S.put16(mem, SCRB2, 0x03)
    S.put16(mem, SCRB2 + 2, 0xC0DE)
    S.put32(mem, STAB2 + 8, 0x55)
    text1365c(mem, S.SLOT, e, st, cal)
    print(f"    /* T2: class4 loop, sounds={cal.sounds} */")
    ck("t2 cls", "mem[SLOT + 0x1B] == 4")
    ck("t2 reqz", "get32(mem, TREQ) == 0 && get32(mem, TREQ + 4) == 0")
    ck("t2 plant", f"get32(mem, RREC + 0x56 + 0x36) == {hx(SCRB2 + 4)}")
    ck("t2 rec1c", "get16(mem, RREC + 0x56 + 0x1C) == 0xC0DEu")
    ck("t2 last", "mem[LATCH] == 0x55")


def t3():
    # T3: transition to the saved class, no requester
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S.RSTATE, 3)
    S.put16(mem, S696, 1)
    S.put16(mem, S698, 2)
    S.put16(mem, S69A, 5)
    S.put16(mem, S69C, 9)
    mem[S.SLOT + 0x1B] = 5
    S.put32(mem, TAB + 12, RECB)
    wrec(mem, RECB, 5, 7, 10, 5, 9)
    wrec(mem, RECB + 6, 0, 0, 0, 0xFF, 0xFF)
    text1365c(mem, S.SLOT, e, st, cal)
    print("    /* T3: same class */")
    ck("t3 cls", "mem[SLOT + 0x1B] == 5")
    ck("t3 quiet", "mem[LATCH] == 0xFF && mem[RFLAGS] == 0")


def t4():
    # T4: walk off the end with no transition
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S.RSTATE, 3)
    S.put16(mem, S696, 1)
    S.put16(mem, S698, 2)
    S.put16(mem, S69A, 3)
    S.put16(mem, S69C, 4)
    mem[S.SLOT + 0x1B] = 5
    S.put32(mem, TAB + 12, RECB)
    wrec(mem, RECB, 5, 7, 10, 5, 9)
    wrec(mem, RECB + 6, 0, 0, 0, 0xFF, 0xFF)
    text1365c(mem, S.SLOT, e, st, cal)
    print("    /* T4: walk off */")
    ck("t4 cls", "mem[SLOT + 0x1B] == 5")
    ck("t4 quiet", "mem[LATCH] == 0xFF")


def t5():
    # T5: negative-b0 branch with real table bytes, no transition
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S.RSTATE, 3)
    S.put16(mem, S696, 0)
    S.put16(mem, S698, 60)
    S.put16(mem, S69A, 1)
    S.put16(mem, S69C, 61)
    mem[S.SLOT + 0x1B] = 5
    S.put32(mem, TAB + 12, RECB)
    wrec(mem, RECB, 0xD5, 0x3C, 0x36, 0, 1)
    wrec(mem, RECB + 6, 0, 0, 0, 0xFF, 0xFF)
    text1365c(mem, S.SLOT, e, st, cal)
    print("    /* T5: neg-b0 real bytes */")
    ck("t5 cls", "mem[SLOT + 0x1B] == 5")
    ck("t5 quiet", "mem[LATCH] == 0xFF")


def t7():
    # T7: state-0 attrition parks zero velocity for saved 3
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S.RSTATE, 0)
    S.put16(mem, S696, 1)
    S.put16(mem, S698, 2)
    S.put16(mem, S69A, 5)
    S.put16(mem, S69C, 9)
    mem[ATTR] = 0xFF
    mem[S.SLOT + 0x1B] = 3
    mem[S.SLOT + 0x19] = 7
    mem[S.SLOT + 0x18] = 0
    S.put32(mem, TAB, RECB)
    wrec(mem, RECB, 5, 7, 10, 0xFF, 9)
    wrec(mem, RECB + 6, 0, 0, 0, 0xFF, 0xFF)
    S.put32(mem, SNDT + 7 * 4, 0x18)
    S.put32(mem, QCUR, QBUF)
    S.put16(mem, AWT + 6, 0x0011)
    S.put32(mem, AWL + 12, 0x12340000)
    text1365c(mem, S.SLOT, e, st, cal)
    print(f"    /* T7: state-0 attrition, sounds={cal.sounds} */")
    ck("t7 v0", "get32(mem, SLOT + 0x00) == 0")
    ck("t7 v4", "get32(mem, SLOT + 0x04) == 0")
    ck("t7 q", "mem[QBUF] == 11")
    ck("t7 awl", "get32(mem, SLOT + 0xD4) == 0x12340000u")
    ck("t7 last", "mem[LATCH] == 0x18")


def t6():
    # T6: negative-b0 transition through take-[3], tail sounds 0x12
    mem, st, e, cal = fresh_eng()
    S.put16(mem, S.RSTATE, 3)
    S.put16(mem, S696, 1)
    S.put16(mem, S698, 2)
    S.put16(mem, S69A, 7)
    S.put16(mem, S69C, 9)
    mem[S.SLOT + 0x1B] = 5
    S.put32(mem, TAB + 12, RECB)
    wrec(mem, RECB, 0xFB, 9, 10, 6, 9)
    wrec(mem, RECB + 6, 0, 0, 0, 0xFF, 0xFF)
    text1365c(mem, S.SLOT, e, st, cal)
    print(f"    /* T6: neg-b0 take3, sounds={cal.sounds} */")
    ck("t6 cls", "mem[SLOT + 0x1B] == 6")
    ck("t6 last", "mem[LATCH] == 0x12")
    ck("t6 flag", "mem[RFLAGS] == 2")
    ck("t6 timer", "get16(mem, RTIMER) == 0x003Cu")


def run_engine():
    t0()
    t1()
    t2()
    t3()
    t4()
    t5()
    t7()
    t6()


if __name__ == "__main__":
    print("    /* generated by tests/models/text_model.py */")
    run_vectors()
    run_engine()
