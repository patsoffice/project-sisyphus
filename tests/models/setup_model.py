#!/usr/bin/env python3
"""Cross-model for the setup pair: $10456 slot reset.

Covers $10456 (two player slots at stride $E2: clear the
+0xBC long and +0xD2 word, stamp the index byte, set live
status 3 / mode 6 under the count word or clear status,
flag the per-index table byte, then the tail cells).
Written from the Ghidra disassembly, not from the C port:
a second transcription by the same author that catches
slips, not shared misreadings.

Usage: python3 setup_model.py  (prints vectors as C checks)
"""

import script_model as S

MEMSZ = 0x1800

# $11AC2 fixture map. Source and destination live in free
# scratch with guard words on both sides of the target.
WSRC = 0xB00
WDST = 0xC00
WWORDS = 66
WGUARD = 0x5A5A

# $121A6 fixture map. The clear spans $200 longs.
PBASE = 0xD00
PLONGS = 0x200

# $10456 fixture map. The C fixtures mirror these addresses
# one to one: two slots at stride $E2, the count word, the
# per-index table, and the tail cells.
SLOT = 0x800
STRIDE = 0xE2
NSLOTS = 2
COUNT = 0x9D0
TAB = 0x9D4
A4 = 0x9E4
BA = 0x9E5
E0 = 0x9E6
E8 = 0x9E7
OPT = 0x9E8
MODE = 0x9E9
C54 = 0x9EA
C56 = 0x9EB
C58 = 0x9EC
W10 = 0x9F0

SIGN16 = 0x8000

# Expected post-state names for the asserts below.
ST_LIVE = 3  # live player slot status
MODE_LIVE = 6  # live player slot mode
OPT_PASS = 0x30  # masked option bits for the live cases
GARBAGE = 0x5A  # staged garbage the dead arm must preserve


def s16v(v):
    v &= 0xFFFF
    return v - 65536 if v >= SIGN16 else v


def reset10456(mem, slot=SLOT):
    """Run $10456."""
    n = s16v(S.u16(mem, COUNT))
    for c in range(NSLOTS):
        s = slot + c * STRIDE
        S.put32(mem, s + 0xBC, 0)
        S.put16(mem, s + 0xD2, 0)
        mem[s + 0x19] = c
        if c < n:
            mem[s + 0x18] = 3
            mem[s + 0x1A] = 6
        else:
            mem[s + 0x18] = 0
        mem[TAB + c * 12] = 0xFF
    mem[A4] = 0xFF
    mem[BA] = 0
    mem[E0] = 0
    S.put32(mem, W10, 0)
    mem[E8] = 1
    mem[MODE] = mem[OPT] & 0x30
    mem[C54] = 0
    mem[C56] = 0
    mem[C58] = 0


def ck(label, cond):
    print(f'    check(({cond}), "{label}");')


def fresh():
    return bytearray(MEMSZ)


def dirty(mem):
    """Stage garbage in every cell $10456 writes."""
    for c in range(NSLOTS):
        s = SLOT + c * STRIDE
        S.put32(mem, s + 0xBC, 0xA5A5A5A5)
        S.put16(mem, s + 0xD2, 0x5A5A)
        mem[s + 0x18] = 0x5A
        mem[s + 0x19] = 0x5A
        mem[s + 0x1A] = 0x5A
    for c in range(NSLOTS):
        mem[TAB + c * 12] = 0x5A
    mem[A4] = 0x5A
    mem[BA] = 0x5A
    mem[E0] = 0x5A
    S.put32(mem, W10, 0xA5A5A5A5)
    mem[E8] = 0x5A
    mem[MODE] = 0x5A
    mem[C54] = 0x5A
    mem[C56] = 0x5A
    mem[C58] = 0x5A


def tail_checks(tag):
    ck(tag + " a4", "mem[R_A4] == 0xFF")
    ck(tag + " ba", "mem[R_BA] == 0")
    ck(tag + " e0", "mem[R_E0] == 0")
    ck(tag + " w10", "get32(mem, R_W10) == 0")
    ck(tag + " e8", "mem[R_E8] == 1")
    ck(tag + " c54", "mem[R_C54] == 0")
    ck(tag + " c56", "mem[R_C56] == 0")
    ck(tag + " c58", "mem[R_C58] == 0")
    ck(tag + " tab0", "mem[R_TAB] == 0xFF")
    ck(tag + " tab1", "mem[R_TAB + 12] == 0xFF")


def slot_checks(tag, idx, live):
    base = "R_SLOT" if idx == 0 else "R_SLOT + 0xE2u"
    ck(tag + " bc", f"get32(mem, {base} + 0xBC) == 0")
    ck(tag + " d2", f"get16(mem, {base} + 0xD2) == 0")
    ck(tag + " idx", f"mem[{base} + 0x19] == {idx}")
    if live:
        ck(tag + " st", f"mem[{base} + 0x18] == 3")
        ck(tag + " mode", f"mem[{base} + 0x1A] == 6")
    else:
        ck(tag + " st", f"mem[{base} + 0x18] == 0")
        ck(tag + " mode", f"mem[{base} + 0x1A] == 0x5A")


def v_clear():
    # R0: count 0 clears both slots, option bits pass 0.
    mem = fresh()
    dirty(mem)
    S.put16(mem, COUNT, 0)
    mem[OPT] = 0
    reset10456(mem)
    assert S.u32(mem, SLOT + 0xBC) == 0
    assert S.u32(mem, SLOT + STRIDE + 0xBC) == 0
    assert mem[SLOT + 0x18] == 0
    assert mem[SLOT + STRIDE + 0x18] == 0
    assert mem[MODE] == 0
    print("    /* R0: count 0, opt 0 */")
    slot_checks("r0 s0", 0, False)
    slot_checks("r0 s1", 1, False)
    ck("r0 mode", "mem[R_MODE] == 0")
    tail_checks("r0")


def v_full():
    # R1: count 2 takes both slots live, opt 0x30 passes.
    mem = fresh()
    dirty(mem)
    S.put16(mem, COUNT, 2)
    mem[OPT] = 0x30
    reset10456(mem)
    assert mem[SLOT + 0x18] == ST_LIVE
    assert mem[SLOT + STRIDE + 0x18] == ST_LIVE
    assert mem[SLOT + 0x1A] == MODE_LIVE
    assert mem[MODE] == OPT_PASS
    print("    /* R1: count 2, opt 0x30 */")
    slot_checks("r1 s0", 0, True)
    slot_checks("r1 s1", 1, True)
    ck("r1 mode", "mem[R_MODE] == 0x30")
    tail_checks("r1")


def v_split():
    # R2: count 1 splits the pair, opt 0xFF masks to 0x30.
    mem = fresh()
    dirty(mem)
    S.put16(mem, COUNT, 1)
    mem[OPT] = 0xFF
    reset10456(mem)
    assert mem[SLOT + 0x18] == ST_LIVE
    assert mem[SLOT + STRIDE + 0x18] == 0
    assert mem[SLOT + STRIDE + 0x1A] == GARBAGE
    assert mem[MODE] == OPT_PASS
    print("    /* R2: count 1, opt 0xFF */")
    slot_checks("r2 s0", 0, True)
    slot_checks("r2 s1", 1, False)
    ck("r2 mode", "mem[R_MODE] == 0x30")
    tail_checks("r2")


def v_negative():
    # R3: count -1 (signed word) clears both slots,
    # opt 0xC0 masks to 0.
    mem = fresh()
    dirty(mem)
    S.put16(mem, COUNT, 0xFFFF)
    mem[OPT] = 0xC0
    reset10456(mem)
    assert mem[SLOT + 0x18] == 0
    assert mem[SLOT + STRIDE + 0x18] == 0
    assert mem[MODE] == 0
    print("    /* R3: count -1, opt 0xC0 */")
    slot_checks("r3 s0", 0, False)
    slot_checks("r3 s1", 1, False)
    ck("r3 mode", "mem[R_MODE] == 0")
    tail_checks("r3")


def wordcopy11ac2(mem, dst, src, n):
    """Run $11AC2."""
    for i in range(n):
        S.put16(mem, dst + i * 2, S.u16(mem, src + i * 2))


def v_wordcopy():
    # W0: 66-word copy, guards on both sides untouched.
    mem = fresh()
    for i in range(WWORDS):
        S.put16(mem, WSRC + i * 2, (0x100 + i * 0x101) & 0xFFFF)
    S.put16(mem, WDST - 2, WGUARD)
    S.put16(mem, WDST + WWORDS * 2, WGUARD)
    for i in range(WDST, WDST + WWORDS * 2):
        mem[i] = i & 0xFF
    wordcopy11ac2(mem, WDST, WSRC, WWORDS)
    for i in range(WWORDS):
        assert S.u16(mem, WDST + i * 2) == S.u16(mem, WSRC + i * 2)
    assert S.u16(mem, WDST - 2) == WGUARD
    assert S.u16(mem, WDST + WWORDS * 2) == WGUARD
    print("    /* W0: 66-word copy */")
    ck("w0 first", "get16(mem, W_DST) == get16(mem, W_SRC)")
    ck("w0 last", "get16(mem, W_DST + 65 * 2u) == get16(mem, W_SRC + 65 * 2u)")
    ck("w0 lo-guard", "get16(mem, W_DST - 2u) == 0x5A5Au")
    ck("w0 hi-guard", "get16(mem, W_DST + 66 * 2u) == 0x5A5Au")


def palclear121a6(mem, base, n):
    """Run $121A6."""
    for i in range(n):
        S.put32(mem, base + i * 4, 0)


def v_palclear():
    # P0: $200-long clear, guards on both sides untouched.
    mem = fresh()
    for i in range(PLONGS * 2):
        S.put16(mem, PBASE + i * 2, (0x33 + i * 0x101) & 0xFFFF)
    S.put32(mem, PBASE - 4, WGUARD)
    S.put32(mem, PBASE + PLONGS * 4, WGUARD)
    palclear121a6(mem, PBASE, PLONGS)
    for i in range(PLONGS):
        assert S.u32(mem, PBASE + i * 4) == 0
    assert S.u32(mem, PBASE - 4) == WGUARD
    assert S.u32(mem, PBASE + PLONGS * 4) == WGUARD
    print("    /* P0: $200-long palette clear */")
    ck("p0 first", "get32(mem, P_BASE) == 0")
    ck("p0 mid", "get32(mem, P_BASE + 256 * 4u) == 0")
    ck("p0 last", "get32(mem, P_BASE + 511 * 4u) == 0")
    ck("p0 lo-guard", "get32(mem, P_BASE - 4u) == 0x5A5A5A5Au")
    ck("p0 hi-guard", "get32(mem, P_BASE + 512 * 4u) == 0x5A5A5A5Au")


def run_vectors():
    v_clear()
    v_full()
    v_split()
    v_negative()
    v_wordcopy()
    v_palclear()


if __name__ == "__main__":
    print("    /* generated by tests/models/setup_model.py */")
    run_vectors()
