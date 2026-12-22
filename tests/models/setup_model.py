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

import dchain_model as D
import rand_model as R
import respawn_model as P
import script_model as S

# PAST $401C48, because ARM_PASSES names the real record arrays
# now. The C fixture's image is calloc'd to $B00800 for the
# palette; this only has to cover what the model simulates.
MEMSZ = 0x402000

# $11AC2 fixture map. Source and destination live in free
# scratch with guard words on both sides of the target.
WSRC = 0xB00
WDST = 0xC00
WWORDS = 66
WGUARD = 0x5A5A

# $121A6 fixture map. The clear spans $200 longs.
PBASE = 0xD00
PLONGS = 0x200

# $26E14 fixture map. Cursor cells plus two display pages
# of four stride-$80 streams. E0 stops at the k=3 match
# with the ae bit clear; E1 plants a high-pen word at k=5.
EB0 = 0x1500
E0_N = 4
E0_B0 = 8
E1_HI = 5
EAE = 0x1502
EC402 = 0x1504
ECF6 = 0x1508
ECFE = 0x150C
ECFA = 0x1510
EPLAY = 0x1520
ESTRS = (0x00, 0x80, 0x100, 0x180)
EPAGE = 0x200
EMAX = 60

# $12D6E fixture map. Pointer table plus three records.
FTAB = 0x1940
FREC = 0x19B0
FREC2 = 0x19D0
FN = 25
FMISS = 0xFFFFFFFF

# $1599A fixture map. Two-long pointer table plus two
# marble records a $7C stride apart (the $159D8 holder
# check walks the same pair); the scan only reads +0x18.
V_TAB = 0x3620
V_BASE = 0x3630
V_STRIDE = 0x7C
V_N = 2
VMISS = 0xFFFFFFFF

# $159D8 fixture map. Caller entry plus the V marble pair;
# the check compares the caller +0x2 long against each live
# record +0x72 long. The second record +0x72 read lands past
# 0x3700, so the image grows to 0x3800 here.
MREC = 0x9F4
MWANT = 0x1E000

# $15A12 fixture map. Level table plus two entry lists, the
# caller pointer record, the publish/ground/scroll cells,
# the rcaba zero-fill tables, the spawn insert tables, the
# kill queue pair, and the 0x2276E adjust pointer. The tail
# past 0x3800 grows the image to 0x3900 here.
P_LVL = 0x3728
P_LV0 = 0x3730
P_LV1 = 0x3748
P_LIDX = 0x3758
P_PTR = 0x375A
P_PTR2 = 0x375E
P_DISP = 0x3762
P_C38 = 0x378A
P_C42 = 0x378C
P_C36 = 0x378E
P_C2C = 0x3790
P_M69E = 0x3792
P_H97E = 0x3796
P_PIB = 0x3798
P_PI = 0x379C
P_STP = 0x37B6
P_OUT = 0x37CE
P_SPX = 0x37EE
P_M8 = 0x37FC
P_M8R = 0x3800
P_SQ = 0x381A
P_SSP = 0x381E
P_SEND = 0x383A
P_BT = 0x383A
P_BX = 0x3846
P_KQ = 0x3852
P_KT1 = 0x3855
P_KE = 0x385D
ROMPTR = 0x2276E  # record pointer the +0x72 compare names
P_B0 = 0x10  # first entry class byte
P_B1 = 0x15  # second entry class byte
P_B6 = 0x07  # entry flavor byte planted at +0x1B
P_PX = 0x04  # pointer-record x byte
P_PY = 0x05  # pointer-record y byte
P_C1 = 0x16  # straddling class below the pair
P_C2 = 0x10  # straddling class matching b0
P_IDX0 = 0  # first marble slot index
P_IDX1 = 1  # second marble slot index
P_X0 = 0x240000  # +0x0C position long for x byte 4
P_Y0 = 0x2C0000  # +0x10 position long for y byte 5
P_X1 = 0x340000  # +0x0C position long for x byte 6
P_Y1 = 0x3C0000  # +0x10 position long for y byte 7
# $14BCE fixture map. Four-long pointer table plus four
# stride-$60 foe records (the $14C0C holder check walks the
# same records); the scan only reads +0x18. The tail past
# 0x3900 grows the image to 0x3B00 here.
J_TAB = 0x3860
J_BASE = 0x3870
J_STRIDE = 0x60
J_N = 4
JMISS = 0xFFFFFFFF

# $14C0C fixture map. Caller entry plus the J foe records;
# the check compares the caller +0x2 long against each live
# record +0x4E long. The caller cell sits past the records,
# inside the 0x3B00 image.
J_REC = 0x39F0
JWANT = 0x1F000

# $14C46 fixture map. Level table plus an entry list with
# room for two entries, the caller pointer record, the
# publish/ground/pack cells, the
# rcaba zero-fill tables, the flavor-4 spawn insert tables,
# the kill queue pair, the sight sequence record, and the
# sight address cells. The quiet sight walk only reads the
# sequence record, so the sight tables stay unpointed. The
# tail past 0x3B00 grows the image to 0x3C00 here. The foe
# slots reuse the J records.
Z_LVL = 0x39F8
Z_LV0 = 0x3A00
Z_LIDX = 0x3A18
Z_PTR = 0x3A1A
Z_DISP = 0x3A1E
Z_C38 = 0x3A46
Z_C42 = 0x3A48
Z_C36 = 0x3A4A
Z_C2C = 0x3A4C
Z_M69E = 0x3A4E
Z_H97E = 0x3A52
Z_PIB = 0x3A54
Z_PI = 0x3A58
Z_STP = 0x3A72
Z_OUT = 0x3A8A
Z_SPX = 0x3AA6
Z_M10 = 0x3AB4
Z_M10R = 0x3ABC
Z_M10C = 0x3B18
Z_SQ = 0x3B1C
Z_SSP = 0x3B1E
Z_BT = 0x3B2A
Z_KQ = 0x3B2E
Z_KT1 = 0x3B31
Z_KE = 0x3B39
Z_SEQ = 0x3B3B
Z_SEQREC = 0x3B3F
Z_EABA = 0x3B43
Z_EABF = 0x3B45
Z_EAC4 = 0x3B47
Z_SLVL = 0x3B49
Z_VAR = 0x3B4D
Z_PTR2 = 0x3B51  # second pointer record, past the sight cells
Z_NULLBOX = 0xFFFFFFFF  # null box pointer taking the flat arm

# $1730C fixture map. Caller entry plus seven stride-$42
# acid records; the check compares the caller +0x2 long
# against each live record +0x30 long. The tail past
# 0x3C00 grows the image to 0x3E00 here.
Y_BASE = 0x3B5C
Y_STRIDE = 0x42
Y_N = 7
Y_REC = 0x3D24
Y_WANT = 0x1E000

# $1D242 fixture map. Stepper slot plus target record;
# the player scan reuses the R slots with the R count
# cell, which every vector re-stages.
A_SLOT = 0x3D60
A_REC = 0x3DA8
A_V8 = 0x00080000  # +8 velocity long
A_VN8 = 0xFFF80000  # -8 velocity long
A_FEA4 = 0x20EA4  # +x frame pointer
A_FEC4 = 0x20EC4  # +y frame pointer
A_FEE4 = 0x20EE4  # -y frame pointer
A_FF24 = 0x20F24  # zeroed frame pointer
A_IDX6 = 6  # player index that arms the flag
A_TBL = 0x3DB0  # record pointer table for the advance
A_REC2 = 0x3DC8  # post-advance target record
A_MX = 24  # matching x word and record byte
A_MY = 0xAC  # matching y record byte (-84)
A_TX2 = 3  # post-advance target x byte
A_TY2 = 4  # post-advance target y byte
A_NEXT = 6  # advance index: A_TBL + 6 * 4 == A_REC2
A_TBL2 = 0x3DD8  # second table base for the negative stride
A_REC3 = 0x3DD0  # A_TBL2 - 8, negative-stride target record
A_SET2 = 2  # untouched +0x25 flag value

# $1778E fixture map. Scratch slot plus the shared publish
# cells; the pack reads the slot words and the height cell.
Q_SLOT = 0x3D2A
Q_X0 = 0x24  # slot high words staging hi=0x90
Q_Y0 = 0x2C
Q_PACK0 = 0x0090002C  # pack long over zeroed ground cells
Q_X1 = 0x03FC  # slot high words staging a wrapped hi
Q_Y1 = 0x0004
Q_PACK1 = 0xFC90FE54  # pack long with wrapped hi
Q_PACK2 = 0x0090003D  # pack long with ground and height
Z_B0 = 0x10  # first entry class byte
Z_B1 = 0x15  # second entry class byte
Z_B6 = 0x07  # entry flavor byte planted at +0x1B
Z_PX = 0x11  # pointer-record x byte staging hi=0
Z_PY = 0x00  # pointer-record y byte
Z_C1 = 0x16  # straddling class below the pair
Z_C2 = 0x10  # straddling class matching b0
Z_X0 = 0x8C0000  # +0x0C position long for the staged bytes
Z_Y0 = 0x040000  # +0x10 position long for the staged bytes
Z_PACK = 0x000C  # pack long over zeroed ground cells
Z_TILEX = 17  # published tile x for the staged bytes
Z_TILEY = 0  # published tile y for the staged bytes
Z_SPAWN_A = 4  # flavor $14C46 passes to $18E6C
Z_MODE = 0  # planted slot mode
Z_SET2 = 2  # planted +0x25 cell
Z_BOXX = 0x1C  # hitbox x for the staged m10 record
Z_BOXY = 0x2C  # hitbox y for the staged m10 record
Z_BOXZ = 0x40  # hitbox z for the staged m10 record

P_MODE = 0x20  # planted slot mode
P_TIMER = 0xFFFF  # planted +0x6C timer word
P_PACK = 0x90002C  # scroll pack over zeroed ground cells
P_TILEX = 4  # published tile x for the P0 pointer bytes
P_TILEY = 5  # published tile y for the P0 pointer bytes
P_SPAWN_A = 2  # flavor $15A12 passes to $18E6C
P_OCC = 9  # occupied spawn mark
P_BOXX = 0x1D  # hitbox x for the staged m8 record
P_BOXY = 0x2D  # hitbox y for the staged m8 record
P_BOXZ = 0x41  # hitbox z for the staged m8 record

# $12D46 planter pointer, staged as a plain value.
GPTR = 0x1D854
GMODE = 3

# $12FD0 fixture map. Scan cells, copy areas, and the 25
# drive slots at stride $56.
HSTATE = 0x23C0
HCOUNT = 0x23C2
HF75E = 0x23C4
HF75C = 0x23C5
HBASE = 0x1A40
HN = 25
HSTRIDE = 0x56
HCOPY_DST = 0x22A0
HCOPY_SRC = 0x2330
HCOPY_N = 66

# $12FD0 expected post-state names.
HSCAN = 2  # state running the plant scan
HFLAVOR3 = 3  # flavor running the countdown trio
HDEC = 4  # countdown word after one tick
HGARB = 0xBBBB  # staged garbage proving no copy
HCOPY0 = 0x1000  # first staged copy source word

# $26B10 fixture map. Fixed 32-word copy with guard words
# on both sides of the destination.
TBSRC = 0xA00
TBDST = 0xA80
TBN = 32

# $26B2A fixture map. Pointer table, two level slices a
# $186 stride apart, and a distinct destination block;
# the tail reuses the TB pair.
LTAB = 0x2400
LBASE = 0x2710
LDST = 0x2A20
LN = 0xC3
LST = 0x186

# $28F28 fixture map. Scratch string with a sentinel past
# the end.
STSTR = 0x80
STLEN = 12
STSENT = 0x5A
STSPACE = 0x20  # byte the terminator hunts
STWRAP = 256  # byte-counter modulus
STNEG = 127  # largest positive counter byte

# $1A41E fixture map. Pointer table, fixed source block,
# and a distinct destination block; the tail reuses TB.
MTAB = 0x2C00
MSRC = 0x2F00
MDST = 0x3080
MN = 0xC0

# $190EE fixture map. Nine stride-$28 records, a one-entry
# queue, and a one-long entry table.
NREC = 0x3200
NSTRIDE = 0x28
NN = 9
NQ = 0x3300
NT1 = 0x3310
NENTRY = 0x3320
NQTERM = 0xFF  # queue terminator proving the shift
NBANK0 = 0x20  # record-0 bank staged into the entry

# $12DAE fixture map. Caller record plus the shared drive
# table (same ROM table as the H fixtures, re-poked).
OREC = 0x9F4
OWANT = 0x1D000  # staged caller pointer
OFLAG = 0x0C  # null-pointer flag byte

# $12F44 fixture map. Control record reusing N_REC, request
# cells, and counter byte; queue and table reuse the N
# fixtures outright.
Q_REC = 0x3200
Q_REQ = 0x3330
Q_CNT = 0x3338
Q_PTR = 0x1234  # staged plant pointer
QMODE = 3  # mode byte the plant writes
QTICK = 6  # +0x1F value ticking the counter
QTICKED = 4  # counter after one tick from 5
QNOMATCH = 0x999  # request value matching nothing

# $12DFA fixture map. Pointer table, four plant records,
# two-level table, two entry tables, and the rand-indexed
# sub-table; sweep and control cells reuse the H/N/Q maps.
# Four stride-$56 records span $158 past D_REC.
D_PTAB = 0x3400
D_REC = 0x3464
D_STRIDE = 0x56
D_N = 4
D_LVL = 0x35BC
D_LV0 = 0x35C4
D_LV1 = 0x35D0
D_SUB = 0x35D2
D_RCELL = 0x3612
D_E0 = (0x10, 0x15, 0x1E000)  # level-0 plant entry
D_E1 = (0x20, 0x25, 0)  # level-0 null-pointer entry
D_C0 = (0x16, 0x10)  # classes straddling E0 only
D_C1 = (0x26, 0x20)  # classes straddling E1 only
DSEED = 0x1234  # rand seed for the zero-pointer path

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
SIGN8 = 0x80

# Expected post-state names for the asserts below.
ST_LIVE = 3  # live player slot status
MODE_LIVE = 6  # live player slot mode
OPT_PASS = 0x30  # masked option bits for the live cases
GARBAGE = 0x5A  # staged garbage the dead arm must preserve


def s16v(v):
    v &= 0xFFFF
    return v - 65536 if v >= SIGN16 else v


def s8v(v):
    v &= 0xFF
    return v - 256 if v >= SIGN8 else v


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


def curseed26e14(mem, e, param):
    """Run $26E14. Returns entries written."""
    b0 = S.u16(mem, e["ae"]) ^ 8
    S.put16(mem, e["b0"], b0 & 0xFFFF)
    wpg = ((b0 & 8) << 5) * 2
    rpg = EPAGE - wpg
    S.put32(mem, e["c402"], e["play"] + wpg + 0x180)
    S.put32(mem, e["cf6"], e["play"] + wpg)
    S.put32(mem, e["cfe"], e["play"] + wpg + 0x100)
    S.put32(mem, e["cfa"], e["play"] + wpg + 0x80)
    sh = (param << 5) & 0xFFFF
    n = 0
    for k in range(EMAX):
        w0 = S.u16(mem, e["play"] + rpg + k * 2)
        packed = ((w0 + sh) & 0xFFFF) & 0x3FFF | (w0 & 0xC000)
        S.put16(mem, e["play"] + wpg + k * 2, packed & 0xFFFF)
        for st in ESTRS[1:]:
            S.put16(
                mem,
                e["play"] + wpg + st + k * 2,
                S.u16(mem, e["play"] + rpg + st + k * 2),
            )
        n = k + 1
        if k == S.s16(mem, e["play"] + rpg + 0x180 + k * 2):
            break
    S.put32(mem, e["c402"], e["play"] + wpg + 0x180 + n * 2)
    S.put32(mem, e["cf6"], e["play"] + wpg + n * 2)
    S.put32(mem, e["cfe"], e["play"] + wpg + 0x100 + n * 2)
    S.put32(mem, e["cfa"], e["play"] + wpg + 0x80 + n * 2)
    return n


def engine_e():
    return {
        "b0": EB0,
        "ae": EAE,
        "c402": EC402,
        "cf6": ECF6,
        "cfe": ECFE,
        "cfa": ECFA,
        "play": EPLAY,
    }


def stage_streams(mem, e, pages, w0fn, r3fn):
    """Stage the read page: stream0 from w0fn, stream3 matches
    from r3fn, streams 1 and 2 as index-tagged words. Dirties
    the write page with garbage. pages is the (read, write)
    page pair."""
    rpg, wpg = pages
    for k in range(EMAX):
        S.put16(mem, e["play"] + rpg + k * 2, w0fn(k) & 0xFFFF)
        S.put16(mem, e["play"] + rpg + 0x80 + k * 2, (0x3000 + k) & 0xFFFF)
        S.put16(mem, e["play"] + rpg + 0x100 + k * 2, (0x4000 + k) & 0xFFFF)
        S.put16(mem, e["play"] + rpg + 0x180 + k * 2, r3fn(k) & 0xFFFF)
    for k in range(EMAX):
        for st in ESTRS:
            S.put16(mem, e["play"] + wpg + k * 2 + st, 0xAAAA)


def v_curseed():
    # E0: bit3-clear ae reads low, writes high, stops at k=3.
    mem = fresh()
    e = engine_e()
    S.put16(mem, EAE, 0)
    stage_streams(mem, e, (0, EPAGE), lambda k: 0x2000 + k, lambda k: 3)
    n = curseed26e14(mem, e, 0)
    assert n == E0_N
    assert S.u16(mem, EB0) == E0_B0
    assert S.u32(mem, EC402) == EPLAY + EPAGE + 0x180 + n * 2
    assert S.u32(mem, ECF6) == EPLAY + EPAGE + n * 2
    print("    /* E0: ae 0, param 0, match at k=3 */")
    ck("e0 b0", "get16(mem, E_B0) == 8")
    ck("e0 c402", "get32(mem, E_C402) == E_PLAY + 0x200u + 0x180u + 8u")
    ck("e0 cf6", "get32(mem, E_CF6) == E_PLAY + 0x200u + 8u")
    ck("e0 first", "get16(mem, E_PLAY + 0x200u) == 0x2000u")
    ck("e0 third", "get16(mem, E_PLAY + 0x200u + 3u * 2u) == 0x2003u")
    ck("e0 s3", "get16(mem, E_PLAY + 0x200u + 0x180u + 3u * 2u) == 3")

    # E1: bit3-set ae reads high, writes low, full 60.
    mem = fresh()
    e = engine_e()
    S.put16(mem, EAE, 8)
    stage_streams(
        mem,
        e,
        (EPAGE, 0),
        lambda k: 0xC123 if k == E1_HI else 0x1000 + k,
        lambda k: 0x7FFF,
    )
    n = curseed26e14(mem, e, 2)
    assert n == EMAX
    assert S.u16(mem, EB0) == 0
    assert S.u32(mem, ECF6) == EPLAY + n * 2
    print("    /* E1: ae 8, param 2, full 60 */")
    ck("e1 b0", "get16(mem, E_B0) == 0")
    ck("e1 cf6", "get32(mem, E_CF6) == E_PLAY + 120u")
    ck("e1 first", "get16(mem, E_PLAY) == 0x1040u")
    ck("e1 hipen", "get16(mem, E_PLAY + 5u * 2u) == 0xC163u")
    ck("e1 last", "get16(mem, E_PLAY + 59u * 2u) == 0x107Bu")

    # E2: negative param shifts through the word wrap.
    mem = fresh()
    e = engine_e()
    S.put16(mem, EAE, 8)
    stage_streams(mem, e, (EPAGE, 0), lambda k: 0x1000, lambda k: 0)
    n = curseed26e14(mem, e, -4)
    assert n == 1
    print("    /* E2: ae 8, param -4, match at k=0 */")
    ck("e2 first", "get16(mem, E_PLAY) == 0x0F80u")
    ck("e2 cf6", "get32(mem, E_CF6) == E_PLAY + 2u")


def freescan12d6e(mem, tab, n):
    """Run $12D6E."""
    for c in range(n):
        rec = S.u32(mem, tab + c * 4)
        if S.s8(mem, rec + 0x18) == 0:
            return rec
    return FMISS


def stage_scan(mem, statuses):
    """Stage the pointer table cycling three records with the
    given +0x18 status bytes."""
    for c in range(FN):
        S.put32(mem, FTAB + c * 4, FREC + (c % 3) * 0x10)
    mem[FREC + 0x18] = statuses[0]
    mem[FREC + 0x10 + 0x18] = statuses[1]
    mem[FREC + 0x20 + 0x18] = statuses[2]


def marbfree1599a(mem, tab):
    """Run $1599A."""
    found = VMISS
    for c in range(V_N):
        rec = S.u32(mem, tab + c * 4)
        if mem[rec + 0x18] == 0:
            found = rec
    return found


def stage_marb(mem, statuses):
    """Stage the two-long table over the stride-$7C pair
    with the given +0x18 status bytes."""
    S.put32(mem, V_TAB, V_BASE)
    S.put32(mem, V_TAB + 4, V_BASE + V_STRIDE)
    mem[V_BASE + 0x18] = statuses[0]
    mem[V_BASE + V_STRIDE + 0x18] = statuses[1]


def marbmatch159d8(mem, e):
    """Run $159D8."""
    want = S.u32(mem, e["rec"] + 2)
    for k in range(V_N):
        s = e["base"] + k * V_STRIDE
        if mem[s + 0x18] != 0 and S.u32(mem, s + 0x72) == want:
            return 1
    return 0


def stage_mmatch(mem, want):
    S.put32(mem, MREC + 2, want)
    for k in range(V_N):
        s = V_BASE + k * V_STRIDE
        mem[s + 0x18] = 0
        S.put32(mem, s + 0x72, 0)


def live_mheld(mem, k, ptr):
    mem[V_BASE + k * V_STRIDE + 0x18] = 1
    S.put32(mem, V_BASE + k * V_STRIDE + 0x72, ptr)


def boxover15a12(mem, a, b):
    """Run $1A80A."""
    x1 = S.s16(mem, a)
    y1 = S.s16(mem, a + 2)
    z1 = S.s16(mem, a + 4)
    xw1 = S.s16(mem, a + 6)
    yh1 = S.s16(mem, a + 8)
    zd1 = S.s16(mem, a + 10)
    x2 = S.s16(mem, b)
    y2 = S.s16(mem, b + 2)
    z2 = S.s16(mem, b + 4)
    xw2 = S.s16(mem, b + 6)
    yh2 = S.s16(mem, b + 8)
    zd2 = S.s16(mem, b + 10)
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


def hitbox15a12(mem, e, rec):
    """Run the $1B12A type-2 arm. Other types fall outside
    the marble fixtures and fail loudly."""
    if S.s8(mem, rec) != P_SPAWN_A:
        raise AssertionError("unstaged hitbox type")
    idx = S.s8(mem, rec + 1)
    r = S.u32(mem, e["m8"] + idx * 4)
    x = S.s16(mem, r + 0x0C) - 3
    y = S.s16(mem, r + 0x10) - 3
    z = S.s16(mem, r + 0x14) + 1
    S.put16(mem, rec + 2, x & 0xFFFF)
    S.put16(mem, rec + 4, y & 0xFFFF)
    S.put16(mem, rec + 6, z & 0xFFFF)
    S.put16(mem, rec + 8, (x + 6) & 0xFFFF)
    S.put16(mem, rec + 10, (y + 6) & 0xFFFF)
    S.put16(mem, rec + 12, (z + 6) & 0xFFFF)


def hitboxfoe15a12(mem, e, rec):
    """Run the $1B12A type-4 arm. Other types and a live
    box pointer fall outside the foe fixtures and fail
    loudly."""
    if S.s8(mem, rec) != Z_SPAWN_A:
        raise AssertionError("unstaged hitbox type")
    idx = S.s8(mem, rec + 1)
    r = S.u32(mem, e["m10"] + idx * 4)
    bp = S.u32(mem, S.u32(mem, r + 0x58))
    if bp != Z_NULLBOX:
        raise AssertionError("unstaged box pointer")
    x = -4 + S.s16(mem, r + 0x0C)
    y = -4 + S.s16(mem, r + 0x10)
    z = S.s16(mem, r + 0x14)
    S.put16(mem, rec + 2, x & 0xFFFF)
    S.put16(mem, rec + 4, y & 0xFFFF)
    S.put16(mem, rec + 6, z & 0xFFFF)
    S.put16(mem, rec + 8, (x + 8) & 0xFFFF)
    S.put16(mem, rec + 10, (y + 8) & 0xFFFF)
    S.put16(mem, rec + 12, z & 0xFFFF)


def spawnrec15a12(mem, e, a, b, hitbox):
    """Run $18E6C with the given hitbox arm."""
    box = e["scratch"]
    mem[box] = a & 0xFF
    mem[box + 1] = b & 0xFF
    hitbox(mem, e, box)
    q = e["q"]
    while (
        q < e["qend"]
        and S.s8(mem, q) != -1
        and boxover15a12(mem, S.u32(mem, e["btab"] + S.s8(mem, q) * 4), box + 2) == 0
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


def killclear15a12(mem, e, s):
    """Run the $15BD0 clear arm."""
    mem[s + 0x18] = 0
    unqueue18f46(mem, e["q"], e["t1"], 2, S.s8(mem, s + 0x19))


def marbplace_env(c1, c2):
    rsp = {
        "disp": P_DISP,
        "g690": P_DISP + 0x10,
        "g692": P_DISP + 0x12,
        "g694": P_DISP + 0x14,
        "g696": P_DISP + 0x16,
        "g698": P_DISP + 0x18,
        "h97e": P_H97E,
        "g6a2": P_DISP + 0x22,
        "g6a4": P_DISP + 0x24,
        "g6a6": P_DISP + 0x26,
        "m69e": P_M69E,
        "c38": P_C38,
        "c42": P_C42,
        "c36": P_C36,
        "c2c": P_C2C,
        "pib": P_PIB,
        "e1c28": P_OUT,
        "stp0": P_STP,
        "stp1": P_STP,
        "extb": P_OUT,
    }
    spawn = {
        "scratch": P_SPX,
        "m8": P_M8,
        "q": P_SQ,
        "qend": P_SQ + 3,
        "spawn": P_SSP,
        "send": P_SSP + 2 * 0x0E,
        "btab": P_BT,
    }
    return {
        "lvl_tab": P_LVL,
        "lvl_idx": P_LIDX,
        "free_tab": V_TAB,
        "marb_base": V_BASE,
        "hi": P_DISP + 0x16,
        "lo": P_DISP + 0x18,
        "c1": c1,
        "c2": c2,
        "rsp": rsp,
        "spawn": spawn,
        "kill": {"q": P_KQ, "t1": P_KT1},
    }


def foefree14bce(mem, tab):
    """Run $14BCE."""
    found = JMISS
    for c in range(J_N):
        rec = S.u32(mem, tab + c * 4)
        if mem[rec + 0x18] == 0:
            found = rec
    return found


def stage_foe(mem, statuses):
    """Stage the four-long table over the stride-$60 records
    with the given +0x18 status bytes."""
    for c in range(J_N):
        S.put32(mem, J_TAB + c * 4, J_BASE + c * J_STRIDE)
    for k, st in enumerate(statuses):
        mem[J_BASE + k * J_STRIDE + 0x18] = st


def foeheld14c0c(mem, e):
    """Run $14C0C."""
    want = S.u32(mem, e["rec"] + 2)
    for k in range(J_N):
        s = e["base"] + k * J_STRIDE
        if mem[s + 0x18] != 0 and S.u32(mem, s + 0x4E) == want:
            return 1
    return 0


def stage_fheld(mem, want):
    S.put32(mem, J_REC + 2, want)
    for k in range(J_N):
        s = J_BASE + k * J_STRIDE
        mem[s + 0x18] = 0
        S.put32(mem, s + 0x4E, 0)


def live_fheld(mem, k, ptr):
    mem[J_BASE + k * J_STRIDE + 0x18] = 1
    S.put32(mem, J_BASE + k * J_STRIDE + 0x4E, ptr)


def marbsweep15a12(mem, e, c1, c2):
    """Run the $15A12 stale-record sweep."""
    for k in range(V_N):
        s = e["marb_base"] + k * V_STRIDE
        if mem[s + 0x18] != 0:
            w76 = S.s16(mem, s + 0x76)
            w78 = S.s16(mem, s + 0x78)
            if (c1 == w76 and c2 < w76) or (c1 == w78 and w78 < c2):
                killclear15a12(mem, e["kill"], s)


def foeplace_env(c1, c2):
    rsp = {
        "disp": Z_DISP,
        "g690": Z_DISP + 0x10,
        "g692": Z_DISP + 0x12,
        "g694": Z_DISP + 0x14,
        "g696": Z_DISP + 0x16,
        "g698": Z_DISP + 0x18,
        "h97e": Z_H97E,
        "g6a2": Z_DISP + 0x22,
        "g6a4": Z_DISP + 0x24,
        "g6a6": Z_DISP + 0x26,
        "m69e": Z_M69E,
        "c38": Z_C38,
        "c42": Z_C42,
        "c36": Z_C36,
        "c2c": Z_C2C,
        "pib": Z_PIB,
        "e1c28": Z_OUT,
        "stp0": Z_STP,
        "stp1": Z_STP,
        "extb": Z_OUT,
    }
    pub = {
        "g690": Z_DISP + 0x10,
        "g692": Z_DISP + 0x12,
        "g69e": Z_DISP + 0x1E,
        "g6a0": Z_DISP + 0x20,
        "g696": Z_DISP + 0x16,
        "g698": Z_DISP + 0x18,
        "g6a2": Z_DISP + 0x22,
    }
    sight = {
        "eaba": Z_EABA,
        "eabf": Z_EABF,
        "eac4": Z_EAC4,
        "lvl": Z_SLVL,
        "var45c": Z_VAR,
    }
    pack = {
        "g690": Z_DISP + 0x10,
        "g692": Z_DISP + 0x12,
        "h97e": Z_H97E,
        "sight": sight,
    }
    spawn = {
        "scratch": Z_SPX,
        "m10": Z_M10,
        "q": Z_SQ,
        "qend": Z_SQ + 3,
        "spawn": Z_SSP,
        "send": Z_SSP + 0x0E,
        "btab": Z_BT,
    }
    return {
        "lvl_tab": Z_LVL,
        "lvl_idx": Z_LIDX,
        "free_tab": J_TAB,
        "foe_base": J_BASE,
        "seq": Z_SEQ,
        "c1": c1,
        "c2": c2,
        "rsp": rsp,
        "pub": pub,
        "pack": pack,
        "spawn": spawn,
        "unq": Z_KQ,
        "unt1": Z_KT1,
    }


def foesweep14c46(mem, e, c1, c2):
    """Run the $14C46 stale-record sweep."""
    for k in range(J_N):
        s = e["foe_base"] + k * J_STRIDE
        if mem[s + 0x18] != 0:
            w52 = S.s16(mem, s + 0x52)
            w54 = S.s16(mem, s + 0x54)
            if (c1 == w52 and c2 < w52) or (c1 == w54 and w54 < c2):
                mem[s + 0x18] = 0
                unqueue18f46(mem, e["unq"], e["unt1"], 4, S.s8(mem, s + 0x19))


def foeplace14c46(mem, e):
    """Run $14C46."""
    idx = S.u16(mem, e["lvl_idx"])
    el = S.u32(mem, e["lvl_tab"] + idx * 4)
    c1 = s8v(e["c1"])
    c2 = s8v(e["c2"])
    while S.s8(mem, el) != -1:
        rec = foefree14bce(mem, e["free_tab"])
        if rec == JMISS:
            break
        if foeheld14c0c(mem, {"rec": el, "base": e["foe_base"]}) == 0:
            b0 = S.s8(mem, el)
            b1 = S.s8(mem, el + 1)
            if c2 in (b0, b1) and (c1 < b0 or b1 < c1):
                ptr = S.u32(mem, el + 2)
                S.put32(mem, rec + 0x4A, ptr)
                S.put32(mem, rec + 0x4E, ptr)
                mem[rec + 0x1B] = mem[el + 6]
                S.put16(mem, rec + 0x52, b0 & 0xFFFF)
                S.put16(mem, rec + 0x54, b1 & 0xFFFF)
                px = S.s8(mem, ptr)
                py = S.s8(mem, ptr + 1)
                S.put32(mem, rec + 0x0C, (px * 0x80000 + 0x40000) & 0xFFFFFFFF)
                S.put32(mem, rec + 0x10, (py * 0x80000 + 0x40000) & 0xFFFFFFFF)
                D.pubxy(mem, rec, e["pub"])
                g = P.ground(mem, 1, e["rsp"])
                S.put32(mem, rec + 0x14, g & 0xFFFFFFFF)
                S.put32(mem, rec + 0x04, 0)
                S.put32(mem, rec + 0x00, 0)
                mem[rec + 0x18] = 1
                mem[rec + 0x1A] = 0
                S.put32(mem, rec + 0x28, 0)
                for j in range(5):
                    S.put16(mem, rec + 0x2C + j * 6, 0)
                S.put32(mem, rec + 0x5C, e["seq"])
                S.put32(mem, rec + 0x58, e["seq"])
                mem[rec + 0x26] = 1
                mem[rec + 0x24] = 0
                mem[rec + 0x25] = 2
                D.spack(mem, rec, rec + 0x28, e["pack"])
                D.swalk(mem, rec, D.KIND_REF, None, e["pack"]["sight"])
                spawnrec15a12(
                    mem, e["spawn"], Z_SPAWN_A, S.s8(mem, rec + 0x19), hitboxfoe15a12
                )
        el += 8
    foesweep14c46(mem, e, c1, c2)


def marbplace15a12(mem, e):
    """Run $15A12."""
    idx = S.u16(mem, e["lvl_idx"])
    el = S.u32(mem, e["lvl_tab"] + idx * 4)
    c1 = s8v(e["c1"])
    c2 = s8v(e["c2"])
    while S.s8(mem, el) != -1:
        rec = marbfree1599a(mem, e["free_tab"])
        if rec == VMISS:
            break
        if marbmatch159d8(mem, {"rec": el, "base": e["marb_base"]}) == 0:
            b0 = S.s8(mem, el)
            b1 = S.s8(mem, el + 1)
            if c2 in (b0, b1) and (c1 < b0 or b1 < c1):
                ptr = S.u32(mem, el + 2)
                S.put32(mem, rec + 0x6E, ptr)
                S.put32(mem, rec + 0x72, ptr)
                mem[rec + 0x1B] = mem[el + 6]
                S.put16(mem, rec + 0x76, b0 & 0xFFFF)
                S.put16(mem, rec + 0x78, b1 & 0xFFFF)
                if S.u32(mem, rec + 0x72) == ROMPTR:
                    S.put16(mem, rec + 0x78, (S.u16(mem, rec + 0x78) - 0x10) & 0xFFFF)
                px = S.s8(mem, ptr)
                py = S.s8(mem, ptr + 1)
                S.put32(mem, rec + 0x0C, (px * 0x80000 + 0x40000) & 0xFFFFFFFF)
                S.put32(mem, rec + 0x10, (py * 0x80000 + 0x40000) & 0xFFFFFFFF)
                S.put16(mem, e["hi"], 0xFFFF)
                S.put16(mem, e["lo"], 0xFFFF)
                P.bab2(mem, rec, e["rsp"])
                g = P.ground(mem, 0, e["rsp"])
                S.put32(mem, rec + 0x14, g & 0xFFFFFFFF)
                S.put16(mem, rec + 0x6C, 0xFFFF)
                S.put32(mem, rec + 0x04, 0)
                S.put32(mem, rec + 0x00, 0)
                mem[rec + 0x18] = 1
                mem[rec + 0x36] = 0
                mem[rec + 0x1A] = 0x20
                S.put32(mem, rec + 0x22, 0)
                S.put32(mem, rec + 0x1E, 0)
                mem[rec + 0x67] = 0
                mem[rec + 0x56] = 0
                mem[rec + 0x58] = 0
                for j in range(5):
                    S.put16(mem, rec + 0x38 + j * 6, 0)
                P.scroll(mem, rec, 0, e["rsp"])
                spawnrec15a12(
                    mem, e["spawn"], P_SPAWN_A, S.s8(mem, rec + 0x19), hitbox15a12
                )
        el += 8
    marbsweep15a12(mem, e, c1, c2)


def plantrec12d46(mem, e):
    """Run $12D46."""
    rec = freescan12d6e(mem, e["ftab"], FN)
    if rec != FMISS:
        S.put32(mem, rec + 0x3A, e["ptr"])
        mem[rec + 0x1A] = 3
        mem[rec + 0x18] = 1


def drive_quiet(mem, slot):
    """$13068 early-out plus mode-0 countdown only. Other
    dispatch paths stay out of the $12FD0 fixture; the call
    fails loudly on them (verified in Ghidra)."""
    if mem[slot + 0x18] == 0:
        return
    if mem[slot + 0x1F] == HFLAVOR3:
        raise AssertionError("trio outside $12FD0 fixture")
    if mem[slot + 0x1A] != 0 or mem[slot + 0x1E] != 1:
        raise AssertionError("dispatch outside $12FD0 fixture")
    if S.u16(mem, slot + 0x1C) != 0:
        S.put16(mem, slot + 0x1C, (S.u16(mem, slot + 0x1C) - 1) & 0xFFFF)


def helper12fd0(mem, e):
    """Run $12FD0."""
    if S.u16(mem, e["state"]) == HSCAN:
        n = S.u16(mem, e["count"])
        i = 0
        while i != n:
            s = e["slot"] + i * 0xE2
            if mem[s + 0x18] == 1 and mem[e["f75e"]] != 0 and mem[s + 0x1B] in (10, 9):
                plantrec12d46(mem, e["plant"])
                break
            i += 1
    if mem[e["f75c"]] != 0:
        wordcopy11ac2(mem, e["copy_dst"], e["copy_src"], HCOPY_N)
    for k in range(HN):
        drive_quiet(mem, e["base9c"] + k * HSTRIDE)


def stage_drives(mem, e, live):
    """Stage the 25 drive slots dead, with the live index
    taking the mode-0 countdown shape."""
    for k in range(HN):
        mem[e["base9c"] + k * HSTRIDE + 0x18] = 0
    if live >= 0:
        s = e["base9c"] + live * HSTRIDE
        mem[s + 0x18] = 1
        mem[s + 0x1F] = 0
        mem[s + 0x1A] = 0
        S.put16(mem, s + 0x1C, 5)
        mem[s + 0x1E] = 1


def helper_env():
    return {
        "state": HSTATE,
        "slot": SLOT,
        "count": HCOUNT,
        "f75e": HF75E,
        "f75c": HF75C,
        "plant": {"ftab": FTAB, "ptr": GPTR},
        "copy_dst": HCOPY_DST,
        "copy_src": HCOPY_SRC,
        "base9c": HBASE,
    }


def v_h0():
    # H0: state 0 skips the scan; drives still run.
    mem = fresh()
    e = helper_env()
    S.put16(mem, HSTATE, 0)
    S.put16(mem, HCOUNT, 2)
    mem[HF75C] = 0
    stage_drives(mem, e, 24)
    for k in range(HCOPY_N):
        S.put16(mem, HCOPY_DST + k * 2, 0xBBBB)
    helper12fd0(mem, e)
    assert S.u16(mem, HBASE + 24 * HSTRIDE + 0x1C) == HDEC
    assert mem[HBASE + 0x18] == 0
    assert S.u32(mem, FREC2 + 0x3A) == 0
    assert S.u16(mem, HCOPY_DST) == HGARB
    print("    /* H0: state 0, drives run, no plant, no copy */")
    ck("h0 drive", "get16(mem, H_BASE + 24u * 0x56u + 0x1C) == 4")
    ck("h0 dead", "mem[H_BASE + 0x18] == 0")
    ck("h0 noplant", "get32(mem, F_REC2 + 0x3Au) == 0")
    ck("h0 nocopy", "get16(mem, H_COPY_DST) == 0xBBBBu")


def v_h1():
    # H1: qualifying slot plants, copy runs, drives run.
    mem = fresh()
    e = helper_env()
    S.put16(mem, HSTATE, 2)
    S.put16(mem, HCOUNT, 2)
    mem[SLOT + 0x18] = 1
    mem[SLOT + 0x1B] = 10
    mem[HF75E] = 1
    mem[HF75C] = 1
    stage_scan(mem, (1, 2, 0))
    for k in range(HCOPY_N):
        S.put16(mem, HCOPY_SRC + k * 2, (0x1000 + k) & 0xFFFF)
    stage_drives(mem, e, 24)
    helper12fd0(mem, e)
    assert S.u32(mem, FREC2 + 0x3A) == GPTR
    assert S.u16(mem, HCOPY_DST) == HCOPY0
    assert S.u16(mem, HBASE + 24 * HSTRIDE + 0x1C) == HDEC
    print("    /* H1: plant, copy, drives */")
    ck("h1 plant", "get32(mem, F_REC2 + 0x3Au) == 0x1D854u")
    ck("h1 copy", "get16(mem, H_COPY_DST) == 0x1000u")
    ck("h1 drive", "get16(mem, H_BASE + 24u * 0x56u + 0x1C) == 4")


def v_h2():
    # H2: wrong class skips the plant; flag clear skips copy.
    mem = fresh()
    e = helper_env()
    S.put16(mem, HSTATE, 2)
    S.put16(mem, HCOUNT, 2)
    mem[SLOT + 0x18] = 1
    mem[SLOT + 0x1B] = 5
    mem[HF75E] = 1
    mem[HF75C] = 0
    stage_scan(mem, (1, 2, 0))
    for k in range(HCOPY_N):
        S.put16(mem, HCOPY_DST + k * 2, 0xBBBB)
    stage_drives(mem, e, 24)
    helper12fd0(mem, e)
    assert S.u32(mem, FREC2 + 0x3A) == 0
    assert S.u16(mem, HCOPY_DST) == HGARB
    assert S.u16(mem, HBASE + 24 * HSTRIDE + 0x1C) == HDEC
    print("    /* H2: no plant, no copy, drives run */")
    ck("h2 noplant", "get32(mem, F_REC2 + 0x3Au) == 0")
    ck("h2 nocopy", "get16(mem, H_COPY_DST) == 0xBBBBu")
    ck("h2 drive", "get16(mem, H_BASE + 24u * 0x56u + 0x1C) == 4")


def v_helper():
    v_h0()
    v_h1()
    v_h2()


def tabcopy26b10(mem, dst, src):
    """Run $26B10."""
    for k in range(TBN):
        S.put16(mem, dst + k * 2, S.u16(mem, src + k * 2))


def stage_tabcopy(mem, down):
    if down:
        base = 0x2000
        step = -0x101
    else:
        base = 0x1000
        step = 0x101
    for k in range(TBN):
        S.put16(mem, TBSRC + k * 2, (base + k * step) & 0xFFFF)
    S.put16(mem, TBDST - 2, WGUARD)
    S.put16(mem, TBDST + TBN * 2, WGUARD)
    for k in range(TBDST, TBDST + TBN * 2):
        mem[k] = k & 0xFF


def v_tab0():
    # T0: ascending pattern copies all 32 words, guards kept.
    mem = fresh()
    stage_tabcopy(mem, False)
    tabcopy26b10(mem, TBDST, TBSRC)
    for k in range(TBN):
        assert S.u16(mem, TBDST + k * 2) == S.u16(mem, TBSRC + k * 2)
    assert S.u16(mem, TBDST - 2) == WGUARD
    assert S.u16(mem, TBDST + TBN * 2) == WGUARD
    print("    /* T0: ascending pattern, 32 words */")
    ck("t0 first", "get16(mem, T_DST) == get16(mem, T_SRC)")
    ck("t0 last", "get16(mem, T_DST + 31 * 2u) == get16(mem, T_SRC + 31 * 2u)")
    ck("t0 lo-guard", "get16(mem, T_DST - 2u) == 0x5A5Au")
    ck("t0 hi-guard", "get16(mem, T_DST + 32 * 2u) == 0x5A5Au")


def v_tab1():
    # T1: descending pattern catches a reversed copy.
    mem = fresh()
    stage_tabcopy(mem, True)
    tabcopy26b10(mem, TBDST, TBSRC)
    for k in range(TBN):
        assert S.u16(mem, TBDST + k * 2) == S.u16(mem, TBSRC + k * 2)
    assert S.u16(mem, TBDST - 2) == WGUARD
    assert S.u16(mem, TBDST + TBN * 2) == WGUARD
    print("    /* T1: descending pattern, 32 words */")
    ck("t1 first", "get16(mem, T_DST) == get16(mem, T_SRC)")
    ck("t1 last", "get16(mem, T_DST + 31 * 2u) == get16(mem, T_SRC + 31 * 2u)")
    ck("t1 lo-guard", "get16(mem, T_DST - 2u) == 0x5A5Au")
    ck("t1 hi-guard", "get16(mem, T_DST + 32 * 2u) == 0x5A5Au")


def v_tabcopy():
    v_tab0()
    v_tab1()


def lvltable26b2a(mem, e):
    """Run $26B2A."""
    p = e["tab"]
    # Low-word multiply, matching the ROM's MULU.W.
    s = e["base"] + (e["level"] & 0xFFFF) * 0xC3 * 2
    for k in range(LN):
        S.put16(mem, S.u32(mem, p), S.u16(mem, s))
        p += 4
        s += 2
    tabcopy26b10(mem, e["tail_dst"], e["tail_src"])


def stage_lvltable(mem, level):
    for k in range(LN):
        S.put32(mem, LTAB + k * 4, LDST + k * 2)
        S.put16(mem, LBASE + k * 2, (0x1000 + k * 0x101) & 0xFFFF)
        S.put16(mem, LBASE + LST + k * 2, (0x2000 + (LN - 1 - k) * 0x101) & 0xFFFF)
    stage_tabcopy(mem, level != 0)


def lvl_env(level):
    return {
        "tab": LTAB,
        "base": LBASE,
        "level": level,
        "tail_dst": TBDST,
        "tail_src": TBSRC,
    }


def v_lvl0():
    # L0: level 0 slice copies through the table, tail runs.
    mem = fresh()
    e = lvl_env(0)
    stage_lvltable(mem, 0)
    lvltable26b2a(mem, e)
    for k in range(LN):
        assert S.u16(mem, LDST + k * 2) == S.u16(mem, LBASE + k * 2)
    assert S.u16(mem, TBDST) == S.u16(mem, TBSRC)
    assert S.u16(mem, TBDST - 2) == WGUARD
    assert S.u16(mem, TBDST + TBN * 2) == WGUARD
    print("    /* L0: level 0 slice, tail runs */")
    ck("l0 first", "get16(mem, L_DST) == get16(mem, L_BASE)")
    ck("l0 last", "get16(mem, L_DST + 194 * 2u) == get16(mem, L_BASE + 194 * 2u)")
    ck("l0 tail", "get16(mem, T_DST) == get16(mem, T_SRC)")
    ck("l0 tail-lo", "get16(mem, T_DST - 2u) == 0x5A5Au")
    ck("l0 tail-hi", "get16(mem, T_DST + 32 * 2u) == 0x5A5Au")


def v_lvl1():
    # L1: level 1 slice copies through the table, tail runs.
    mem = fresh()
    e = lvl_env(1)
    stage_lvltable(mem, 1)
    lvltable26b2a(mem, e)
    for k in range(LN):
        assert S.u16(mem, LDST + k * 2) == S.u16(mem, LBASE + LST + k * 2)
    assert S.u16(mem, TBDST) == S.u16(mem, TBSRC)
    assert S.u16(mem, TBDST - 2) == WGUARD
    assert S.u16(mem, TBDST + TBN * 2) == WGUARD
    print("    /* L1: level 1 slice, tail runs */")
    ck("l1 first", "get16(mem, L_DST) == get16(mem, L_BASE + L_ST)")
    ck(
        "l1 last",
        "get16(mem, L_DST + 194 * 2u) == get16(mem, L_BASE + L_ST + 194 * 2u)",
    )
    ck("l1 tail", "get16(mem, T_DST) == get16(mem, T_SRC)")
    ck("l1 tail-lo", "get16(mem, T_DST - 2u) == 0x5A5Au")
    ck("l1 tail-hi", "get16(mem, T_DST + 32 * 2u) == 0x5A5Au")


def v_lvltable():
    v_lvl0()
    v_lvl1()


def spcterm28f28(mem, s, n):
    """Run $28F28."""
    c = 0
    while True:
        if mem[s] == STSPACE:
            break
        cs = c - STWRAP if c > STNEG else c
        if cs >= n:
            break
        s += 1
        # Wraps like the ROM's ADDQ.B counter.
        c = (c + 1) % STWRAP
    cs = c - STWRAP if c > STNEG else c
    if cs < n and mem[s] == STSPACE:
        mem[s] = 0


def stage_spcterm(mem, text):
    for k in range(STLEN):
        mem[STSTR + k] = text[k]
    mem[STSTR + STLEN] = STSENT


def v_s0():
    # S0: space at 2 terminates with n=8.
    mem = fresh()
    text = [0x41, 0x42, STSPACE, 0x43, 0x44, 0x45] + [0x41] * 6
    stage_spcterm(mem, text)
    spcterm28f28(mem, STSTR, 8)
    assert mem[STSTR + 2] == 0
    assert mem[STSTR] == text[0]
    assert mem[STSTR + 3] == text[3]
    assert mem[STSTR + STLEN] == STSENT
    print("    /* S0: space at 2 terminates */")
    ck("s0 term", "mem[S_STR + 2u] == 0")
    ck("s0 head", "mem[S_STR] == 0x41")
    ck("s0 tail", "mem[S_STR + 3u] == 0x43")
    ck("s0 sent", "mem[S_STR + S_LEN] == 0x5A")


def v_s1():
    # S1: no space in the window leaves the string alone.
    mem = fresh()
    text = [0x41 + k for k in range(STLEN)]
    stage_spcterm(mem, text)
    spcterm28f28(mem, STSTR, 8)
    for k in range(STLEN):
        assert mem[STSTR + k] == text[k]
    assert mem[STSTR + STLEN] == STSENT
    print("    /* S1: no space, untouched */")
    ck("s1 head", "mem[S_STR] == 0x41")
    ck("s1 edge", "mem[S_STR + 7u] == 0x48")
    ck("s1 sent", "mem[S_STR + S_LEN] == 0x5A")


def v_s2():
    # S2: n=0 keeps even a leading space.
    mem = fresh()
    text = [STSPACE, 0x42, 0x43] + [0x41] * 9
    stage_spcterm(mem, text)
    spcterm28f28(mem, STSTR, 0)
    assert mem[STSTR] == text[0]
    assert mem[STSTR + 1] == text[1]
    assert mem[STSTR + STLEN] == STSENT
    print("    /* S2: n=0 keeps the space */")
    ck("s2 space", "mem[S_STR] == 0x20")
    ck("s2 next", "mem[S_STR + 1u] == 0x42")
    ck("s2 sent", "mem[S_STR + S_LEN] == 0x5A")


def v_s3():
    # S3: space exactly at n stays.
    mem = fresh()
    text = [0x41, 0x42, 0x43, STSPACE] + [0x41] * 8
    stage_spcterm(mem, text)
    spcterm28f28(mem, STSTR, 3)
    assert mem[STSTR + 3] == text[3]
    assert mem[STSTR + 2] == text[2]
    assert mem[STSTR + STLEN] == STSENT
    print("    /* S3: space at n stays */")
    ck("s3 space", "mem[S_STR + 3u] == 0x20")
    ck("s3 prev", "mem[S_STR + 2u] == 0x43")
    ck("s3 sent", "mem[S_STR + S_LEN] == 0x5A")


def v_spcterm():
    v_s0()
    v_s1()
    v_s2()
    v_s3()


# BIOS $3874 decimal path. The $3850 divisor table runs 1e9 down
# to 10; the units digit has no divisor and is the remainder the
# loop leaves behind. $39F0 puts a separator after the 1e9, 1e6
# and 1e3 digits, which the ROM spells as the table addresses
# $3850, $385C and $3868.
FMTPOW = [1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10]
FMTSEP = (0, 3, 6)

FMTBLANK = 0
FMTZEROS = 1
FMTLEFT = 2

FMTBUF = 0x4200
FMTSENT = 0x7E
TBDESC = 0x4240
TBSTR = 0x4250
TBFIELD = 0x4260

# $286EE caps the word at 99 and takes row 0 only for index 3.
SWCLAMP = 99
SWROW0 = 3
# An ASL.L by a byte count yields zero at 32 and above.
SHIFTCAP = 32

# $286B0 fixture: the source-pointer cell and the string itself.
SGPTR = 0x4280
SGSRC = 0x4290
# The live ROM column tables, staged into the fixture image.
SWXTAB = 0x42B0
SWTAB = (0x13, 0x0D, 0x19, 0x13)
SUXTAB = 0x42C0
SUTAB = (0x03, 0x20)
# $28624 fixture: two stride-$E2 slots and the shared cells.
SUSLOTS = 0x4300
SUSTRIDE = 0xE2
SUCOUNT = 0x42D0
SUFLAG = 0x42D4

# $283C2 and the BIOS video addressing it uses.
PENROWS = 0x1E
PENBLANK = (0, 1, 2, 0x27, 0x28, 0x29)
PENFILL = 0x3400
PENATTR = 0x1C00
PENONE = 12
PENTWO = 24

# $283C2 fixture: a video window wide enough for the row-major
# layout's furthest blank (row 29 word $29, at offset $ED2), the
# two BIOS cells, and the three position tables. Columns stay
# under 16 so the rotated layout lands inside the window too.
PNVID = 0x4500
PNWORDS = 2048
PNSENT = 0x1111
PNMODE = 0x5500
PNSHTAB = 0x5504
PNCOUNT = 0x5508
PNC1 = 0x5510
PNC2 = 0x5530
PNR = 0x5560
PNV = 0x5590
PNCOLS1 = tuple(3 + i for i in range(PENONE))
PNCOLS2 = tuple(1 + (i % 15) for i in range(PENTWO))
PNROWS = tuple(i % PENROWS for i in range(PENTWO))
PNVALS = tuple(0x40 + i for i in range(PENTWO))

# The BIOS blitter entries the $28F62/$28FA0 pair ends on.
BLITWORDS = 0x2572
BLITGLYPH = 0x3520


def ck8(label, cond):
    """ck at the indent a case block wants."""
    print(f'        check(({cond}), "{label}");')


def fmt3874(mem, buf, value, flags, width):
    """Run the decimal path of BIOS $3874."""
    idx = 10 - width
    if flags == FMTZEROS:
        pad = 0x30
        fw = width
    else:
        # The ROM subtracts in a byte and keeps a byte-wide field.
        pad = 0x20
        fw = (width + ((width - 1) & 0xFF) // 3) & 0xFF
    mem[buf + fw] = 0
    for i in range(fw):
        mem[buf + i] = pad
    at = buf
    latched = flags
    while True:
        digit = 0
        while 0 <= idx < len(FMTPOW) and value >= FMTPOW[idx]:
            value -= FMTPOW[idx]
            digit += 1
        if digit == 0 and latched == FMTLEFT:
            # $398E: close the column up.
            pass
        elif digit == 0 and latched == FMTBLANK:
            # $3998: hold the digit column and its separator.
            at += 2 if idx in FMTSEP else 1
        else:
            latched |= 4
            mem[at] = 0x30 + digit
            at += 1
            if not (latched & 1) and idx in FMTSEP:
                mem[at] = 0x2C
                at += 1
        idx += 1
        if idx >= len(FMTPOW):
            break
    mem[at] = (0x30 + value) & 0xFF


def desc255a(mem, desc, x, y):
    """Run BIOS $255A: two position bytes, +6 link byte cleared."""
    mem[desc] = x & 0xFF
    mem[desc + 1] = y & 0xFF
    mem[desc + 6] = 0


def stage_fmt(mem):
    for k in range(24):
        mem[FMTBUF + k] = FMTSENT


def fmt_case(tag, value, flags, width):
    mem = fresh()
    stage_fmt(mem)
    fmt3874(mem, FMTBUF, value, flags, width)
    end = mem.index(0, FMTBUF) - FMTBUF
    name = {FMTZEROS: "zeros", FMTBLANK: "blank", FMTLEFT: "left"}[flags]
    print(f"    /* {tag.upper()}: {value} as {name}, width {width} */")
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print("        base_fmt();")
    print(f"        run_fmt({value}, {flags}, {width});")
    for i in range(end):
        ck8(f"{tag} byte {i}", f"mem[BF_BUF + {i}u] == 0x{mem[FMTBUF + i]:02X}u")
    ck8(f"{tag} nul", f"mem[BF_BUF + {end}u] == 0")
    ck8(f"{tag} sent", f"mem[BF_BUF + {end + 1}u] == BF_SENT")
    print("    }")
    print()


def v_biosfmt():
    # BF0-BF3: zero pad, no separators, field exactly width wide.
    fmt_case("bf0", 5, FMTZEROS, 2)
    fmt_case("bf1", 99, FMTZEROS, 2)
    fmt_case("bf2", 0, FMTZEROS, 4)
    fmt_case("bf3", 1234567, FMTZEROS, 10)
    # BF4-BF7: space pad, right-aligned, separator columns held.
    fmt_case("bf4", 7, FMTBLANK, 2)
    fmt_case("bf5", 0, FMTBLANK, 4)
    fmt_case("bf6", 12, FMTBLANK, 4)
    fmt_case("bf7", 7, FMTBLANK, 10)
    # BF8-BF9: the separators themselves.
    fmt_case("bf8", 1234567, FMTBLANK, 10)
    fmt_case("bf9", 1234567890, FMTBLANK, 10)
    # BFA-BFD: space pad, left-aligned.
    fmt_case("bfa", 7, FMTLEFT, 2)
    fmt_case("bfb", 0, FMTLEFT, 4)
    fmt_case("bfc", 12, FMTLEFT, 4)
    fmt_case("bfd", 7, FMTLEFT, 10)


def tb_case(tag, entry, x, y):
    mem = fresh()
    for k in range(12):
        mem[TBDESC + k] = FMTSENT
    S.put32(mem, TBDESC + 2, TBSTR)
    desc255a(mem, TBDESC, x, y)
    which = "28f62" if entry == BLITWORDS else "28fa0"
    print(f"    /* {tag.upper()}: ${which.upper()} with x {x:#x}, y {y:#x} */")
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print("        base_tb();")
    print(f"        run_{which}({x}, {y}, 0x2800);")
    ck8(f"{tag} x", f"mem[TB_DESC] == 0x{mem[TBDESC]:02X}u")
    ck8(f"{tag} y", f"mem[TB_DESC + 1u] == 0x{mem[TBDESC + 1]:02X}u")
    ck8(f"{tag} link", "mem[TB_DESC + 6u] == 0")
    ck8(f"{tag} str", f"get32(mem, TB_DESC + 2u) == 0x{TBSTR:X}u")
    ck8(f"{tag} untouched", "mem[TB_DESC + 7u] == BF_SENT")
    ck8(f"{tag} entry", f"tb_stage.entry == 0x{entry:X}u")
    ck8(f"{tag} desc", "tb_stage.desc == TB_DESC")
    ck8(f"{tag} arg", "tb_stage.arg == 0x2800u")
    ck8(f"{tag} once", "tb_stage.n == 1u")
    print("    }")
    print()


def field28e3c(mem, desc, a):
    """Run $28E3C/$28EB2 up to the staged blit."""
    # $28E5E: the field is the descriptor's own +2 string pointer.
    fmt3874(mem, S.u32(mem, desc + 2), a["value"], a["flags"] & 0xFF, a["width"] & 0xFF)
    # $28E6E: a word compare, unlike the byte the formatter saw.
    if (a["flags"] & 0xFFFF) == FMTLEFT:
        spcterm28f28(mem, S.u32(mem, desc + 2), a["width"])
    desc255a(mem, desc, a["x"], a["y"])


def tf_case(tag, entry, value, flags, width):
    mem = fresh()
    for k in range(12):
        mem[TBDESC + k] = FMTSENT
    S.put32(mem, TBDESC + 2, TBFIELD)
    for k in range(24):
        mem[TBFIELD + k] = FMTSENT
    field28e3c(
        mem, TBDESC, {"value": value, "flags": flags, "width": width, "x": 5, "y": 9}
    )
    which = "28e3c" if entry == BLITWORDS else "28eb2"
    end = mem.index(0, TBFIELD) - TBFIELD
    print(
        f"    /* {tag.upper()}: ${which.upper()} {value}, flags {flags:#x},"
        f" width {width} */"
    )
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print("        base_tf();")
    print(f"        run_{which}({value}, {flags}, 5, 9, {width}, 0x2800);")
    for i in range(end):
        ck8(f"{tag} byte {i}", f"mem[TB_FIELD + {i}u] == 0x{mem[TBFIELD + i]:02X}u")
    ck8(f"{tag} nul", f"mem[TB_FIELD + {end}u] == 0")
    ck8(f"{tag} desc x", "mem[TB_DESC] == 0x05u")
    ck8(f"{tag} desc y", "mem[TB_DESC + 1u] == 0x09u")
    ck8(f"{tag} link", "mem[TB_DESC + 6u] == 0")
    ck8(f"{tag} entry", f"tb_stage.entry == 0x{entry:X}u")
    ck8(f"{tag} once", "tb_stage.n == 1u")
    print("    }")
    print()


def v_textfield():
    # TF0-TF1: zero pad through each tail, no terminate.
    tf_case("tf0", BLITWORDS, 7, FMTZEROS, 2)
    tf_case("tf1", BLITGLYPH, 7, FMTZEROS, 2)
    # TF2: blank pad holds the leading column, no terminate.
    tf_case("tf2", BLITWORDS, 7, FMTBLANK, 2)
    # TF3: flags 2 left-aligns, then terminates at the first space.
    tf_case("tf3", BLITWORDS, 7, FMTLEFT, 2)
    # TF4: $102 is 2 in its low byte but not as a word, so the
    # field is left-aligned and the trailing pad stands.
    tf_case("tf4", BLITWORDS, 7, 0x102, 2)
    # TF5-TF6: a wider terminate, and a separator column.
    tf_case("tf5", BLITGLYPH, 12, FMTLEFT, 4)
    tf_case("tf6", BLITWORDS, 1234, FMTBLANK, 4)


def stage286b0(mem, desc, srcptr, x, y):
    """Run $286B0."""
    src = S.u32(mem, srcptr)
    dst = S.u32(mem, desc + 2)
    while True:
        # $286CA: the terminator is copied and ends the loop.
        c = mem[src]
        mem[dst] = c
        src += 1
        dst += 1
        if c == 0:
            break
    desc255a(mem, desc, x, y)


def slotword286ee(mem, desc, xtab, wordaddr, idx):
    """Run $286EE."""
    v = S.s16(mem, wordaddr)
    # $28704: a signed word compare, capping only the top.
    v = min(v, SWCLAMP)
    fmt3874(mem, S.u32(mem, desc + 2), v, FMTZEROS, 2)
    # $2875E: a signed byte at the signed index, read live.
    x = S.s8(mem, xtab + s8v(idx))
    desc255a(mem, desc, x, 0 if idx == SWROW0 else 1)


def scoreup28624(mem, e):
    """Run $28624."""
    slot = e["slots"]
    b = 0
    while s16v(s8v(b)) != S.s16(mem, e["count"]):
        # $2863A: the request byte sign-extends to a long before
        # the mask, so bit 7 reads as every bit from 7 up.
        mask = S.s8(mem, e["flag"])
        # $28638: an ASL.L by a byte count is zero at 32 and up.
        bit = (1 << b) if b < SHIFTCAP else 0
        if bit & mask:
            x = S.s8(mem, e["xtab"] + s8v(b))
            field28e3c(
                mem,
                e["desc"],
                {
                    "value": S.s32(mem, slot + 0xBC),
                    "flags": FMTLEFT,
                    "width": 7,
                    "x": x,
                    "y": 2,
                },
            )
        # $2868C: the slot advances either way.
        slot += e["stride"]
        b = (b + 1) & 0xFF
    # $286A4: cleared as a byte.
    mem[e["flag"]] = 0


def sg_case(tag, text, x, y):
    mem = fresh()
    for k in range(12):
        mem[TBDESC + k] = FMTSENT
    S.put32(mem, TBDESC + 2, TBFIELD)
    for k in range(24):
        mem[TBFIELD + k] = FMTSENT
    S.put32(mem, SGPTR, SGSRC)
    for k, c in enumerate(text):
        mem[SGSRC + k] = c
    mem[SGSRC + len(text)] = 0
    stage286b0(mem, TBDESC, SGPTR, x, y)
    print(f"    /* {tag.upper()}: $286B0 {len(text)} bytes at x {x:#x} */")
    print("    {")
    if text:
        body = ", ".join(f"0x{c:02X}" for c in text)
        print(f"        static const uint8_t src[] = {{ {body} }};")
    print("        const uint8_t *mem = mem_image;")
    print()
    if text:
        print("        base_sg(src, sizeof src);")
    else:
        print("        base_sg(NULL, 0);")
    print(f"        run_286b0({x}, {y}, 0x2800);")
    for i in range(len(text)):
        ck8(f"{tag} byte {i}", f"mem[TB_FIELD + {i}u] == 0x{mem[TBFIELD + i]:02X}u")
    ck8(f"{tag} nul", f"mem[TB_FIELD + {len(text)}u] == 0")
    ck8(f"{tag} stop", f"mem[TB_FIELD + {len(text) + 1}u] == BF_SENT")
    ck8(f"{tag} desc x", f"mem[TB_DESC] == 0x{mem[TBDESC]:02X}u")
    ck8(f"{tag} desc y", f"mem[TB_DESC + 1u] == 0x{mem[TBDESC + 1]:02X}u")
    ck8(f"{tag} link", "mem[TB_DESC + 6u] == 0")
    ck8(f"{tag} entry", f"tb_stage.entry == 0x{BLITWORDS:X}u")
    print("    }")
    print()


def v_stager():
    # SG0: a plain string copies with its terminator, and the
    # byte past it keeps the sentinel.
    sg_case("sg0", [0x41, 0x42, 0x43], 5, 9)
    # SG1: an empty source writes only the terminator.
    sg_case("sg1", [], 3, 4)
    # SG2: the position pair narrows to bytes.
    sg_case("sg2", [0x5A], 0x11223344, 0x55667788)
    # SG3: high bytes copy and stage unchanged.
    sg_case("sg3", [0xFF, 0x80, 0x7F], 0xFF, 0x80)


def sw_case(tag, v, idx):
    mem = fresh()
    for k in range(12):
        mem[TBDESC + k] = FMTSENT
    S.put32(mem, TBDESC + 2, TBFIELD)
    for k in range(24):
        mem[TBFIELD + k] = FMTSENT
    S.put16(mem, SGPTR, v & 0xFFFF)
    for k, c in enumerate(SWTAB):
        mem[SWXTAB + k] = c
    slotword286ee(mem, TBDESC, SWXTAB, SGPTR, idx)
    print(f"    /* {tag.upper()}: $286EE {v} at index {idx} */")
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print(f"        base_sw({v});")
    print(f"        run_286ee({idx});")
    ck8(f"{tag} digit 0", f"mem[TB_FIELD] == 0x{mem[TBFIELD]:02X}u")
    ck8(f"{tag} digit 1", f"mem[TB_FIELD + 1u] == 0x{mem[TBFIELD + 1]:02X}u")
    ck8(f"{tag} nul", "mem[TB_FIELD + 2u] == 0")
    ck8(f"{tag} stop", "mem[TB_FIELD + 3u] == BF_SENT")
    ck8(f"{tag} column", f"mem[TB_DESC] == 0x{mem[TBDESC]:02X}u")
    ck8(f"{tag} row", f"mem[TB_DESC + 1u] == 0x{mem[TBDESC + 1]:02X}u")
    ck8(f"{tag} link", "mem[TB_DESC + 6u] == 0")
    ck8(f"{tag} entry", f"tb_stage.entry == 0x{BLITGLYPH:X}u")
    print("    }")
    print()


def v_slotword():
    # SW0-SW3: each index picks its own column, and only index 3
    # takes row 0.
    sw_case("sw0", 7, 0)
    sw_case("sw1", 7, 1)
    sw_case("sw2", 7, 2)
    sw_case("sw3", 7, 3)
    # SW4-SW7: the clamp, its boundary, and zero.
    sw_case("sw4", 99, 0)
    sw_case("sw5", 1234, 0)
    sw_case("sw6", 100, 0)
    sw_case("sw7", 0, 0)


def su_case(tag, count, flag, s0, s1):
    mem = fresh()
    for k in range(12):
        mem[TBDESC + k] = FMTSENT
    S.put32(mem, TBDESC + 2, TBFIELD)
    for k in range(24):
        mem[TBFIELD + k] = FMTSENT
    for k, c in enumerate(SUTAB):
        mem[SUXTAB + k] = c
    S.put16(mem, SUCOUNT, count & 0xFFFF)
    mem[SUFLAG] = flag
    S.put32(mem, SUSLOTS + 0xBC, s0)
    S.put32(mem, SUSLOTS + SUSTRIDE + 0xBC, s1)
    e = {
        "slots": SUSLOTS,
        "stride": SUSTRIDE,
        "count": SUCOUNT,
        "flag": SUFLAG,
        "xtab": SUXTAB,
        "desc": TBDESC,
    }
    scoreup28624(mem, e)
    end = mem.index(0, TBFIELD) - TBFIELD
    wrote = mem[TBFIELD] != FMTSENT
    print(f"    /* {tag.upper()}: $28624 count {count}, flag {flag:#x} */")
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print(f"        base_su({count}, {flag}, {s0}, {s1});")
    print("        run_28624();")
    if wrote:
        for i in range(end):
            ck8(f"{tag} byte {i}", f"mem[TB_FIELD + {i}u] == 0x{mem[TBFIELD + i]:02X}u")
        ck8(f"{tag} nul", f"mem[TB_FIELD + {end}u] == 0")
        ck8(f"{tag} column", f"mem[TB_DESC] == 0x{mem[TBDESC]:02X}u")
        ck8(f"{tag} row", f"mem[TB_DESC + 1u] == 0x{mem[TBDESC + 1]:02X}u")
    else:
        ck8(f"{tag} untouched", "mem[TB_FIELD] == BF_SENT")
    ck8(f"{tag} cleared", "mem[SU_FLAG] == 0")
    print("    }")
    print()


def v_scoreup():
    # SU0-SU2: per-slot columns, and the shared field going to
    # whichever slot wrote last.
    su_case("su0", 2, 0x01, 1234, 9999)
    su_case("su1", 2, 0x02, 1234, 9999)
    su_case("su2", 2, 0x03, 1234, 9999)
    # SU3: a zero count runs nothing yet still clears the byte.
    su_case("su3", 0, 0x03, 1234, 9999)
    # SU4: bit 7 sign-extends but does not reach bit 0.
    su_case("su4", 1, 0x80, 1234, 9999)
    # SU5: a seven digit score fills the width exactly.
    su_case("su5", 1, 0x01, 1234567, 0)


def vaddr37e4(mem, v, col, row):
    """Run BIOS $37E4: a video word address from a position."""
    mode = S.u16(mem, v["mode"])
    # $379A: the mode word picks the layout.
    rterm = (0x29 - row) if mode != 0 else (row << 6)
    # $37C4: the shift byte sits one past the table base.
    sh = mem[v["shtab"] + mode * 2]
    cterm = (col << sh) if sh < SHIFTCAP else 0
    # $37D2: the word index doubles into a byte offset.
    return v["base"] + (rterm + cterm) * 2


def vpoke3784(mem, v, col, row, value):
    """Run BIOS $3784: the same address, then one word store."""
    S.put16(mem, vaddr37e4(mem, v, col, row), value | PENATTR)


def peninit283c2(mem, e):
    """Run $283C2."""
    v = e["video"]
    for row in range(PENROWS):
        at = vaddr37e4(mem, v, 0, row)
        # $283E2: raw word offsets from the row base, not columns.
        for k in PENBLANK:
            S.put16(mem, at + k * 2, PENFILL)
    # $28412: a word compare picks the run and its column table.
    if S.u16(mem, e["count"]) == 1:
        cols, n = e["cols1"], PENONE
    else:
        cols, n = e["cols2"], PENTWO
    for i in range(n):
        k = i * 2
        vpoke3784(
            mem,
            v,
            s8v(S.u16(mem, cols + k)),
            s8v(S.u16(mem, e["rows"] + k)),
            S.u16(mem, e["vals"] + k),
        )


def pn_case(tag, mode, count):
    mem = fresh()
    for i in range(PNWORDS):
        S.put16(mem, PNVID + i * 2, PNSENT)
    S.put16(mem, PNMODE, mode)
    mem[PNSHTAB] = 0
    mem[PNSHTAB + 2] = 6
    S.put16(mem, PNCOUNT, count)
    for k, c in enumerate(PNCOLS1):
        S.put16(mem, PNC1 + k * 2, c)
    for k, c in enumerate(PNCOLS2):
        S.put16(mem, PNC2 + k * 2, c)
    for k, c in enumerate(PNROWS):
        S.put16(mem, PNR + k * 2, c)
    for k, c in enumerate(PNVALS):
        S.put16(mem, PNV + k * 2, c)
    e = {
        "video": {"base": PNVID, "mode": PNMODE, "shtab": PNSHTAB},
        "count": PNCOUNT,
        "cols1": PNC1,
        "cols2": PNC2,
        "rows": PNR,
        "vals": PNV,
    }
    peninit283c2(mem, e)
    words = [
        (i * 2, S.u16(mem, PNVID + i * 2))
        for i in range(PNWORDS)
        if S.u16(mem, PNVID + i * 2) != PNSENT
    ]
    print(
        f"    /* {tag.upper()}: $283C2 mode {mode}, count {count}:"
        f" {len(words)} words */"
    )
    print("    {")
    print("        static const struct pn_word want[] = {")
    for k in range(0, len(words), 3):
        row = ", ".join(f"{{0x{o:04X}u, 0x{w:04X}u}}" for o, w in words[k : k + 3])
        print(f"            {row},")
    print("        };")
    print()
    print(f"        base_pn({mode}, {count});")
    print("        run_283c2();")
    ck8(f"{tag} words", "pn_verify(want, sizeof want / sizeof want[0])")
    ck8(f"{tag} count", f"pn_written() == {len(words)}u")
    print("    }")
    print()


def v_peninit():
    # PN0-PN1: the row-major layout, each run length.
    pn_case("pn0", 0, 1)
    pn_case("pn1", 0, 2)
    # PN2: a count of 0 is not 1, so it takes the longer run.
    pn_case("pn2", 0, 0)
    # PN3: the rotated layout moves every word, and its blanks
    # overlap because the offsets are raw words, not columns.
    pn_case("pn3", 1, 1)


def v_textblit():
    # TB0: the word blitter tail. TB1: the glyph blitter tail.
    tb_case("tb0", BLITWORDS, 5, 7)
    tb_case("tb1", BLITGLYPH, 9, 11)
    # TB2-TB3: a long argument survives only as its low byte.
    tb_case("tb2", BLITWORDS, 0x11223344, 0x55667788)
    tb_case("tb3", BLITGLYPH, 0x11223344, 0x55667788)
    # TB4: the top bit of each byte goes through.
    tb_case("tb4", BLITWORDS, 0xFF, 0x80)


def tablecopy1a41e(mem, e):
    """Run $1A41E."""
    p = e["tab"]
    s = e["base"]
    for k in range(MN):
        S.put16(mem, S.u32(mem, p), S.u16(mem, s))
        p += 4
        s += 2
    tabcopy26b10(mem, e["tail_dst"], e["tail_src"])


def stage_mtable(mem):
    for k in range(MN):
        S.put32(mem, MTAB + k * 4, MDST + k * 2)
        S.put16(mem, MSRC + k * 2, (0x3000 + k * 0x101) & 0xFFFF)
    stage_tabcopy(mem, False)


def mtable_env():
    return {
        "tab": MTAB,
        "base": MSRC,
        "tail_dst": TBDST,
        "tail_src": TBSRC,
    }


def v_mtable():
    # M0: fixed block copies through the table, tail runs.
    mem = fresh()
    e = mtable_env()
    stage_mtable(mem)
    tablecopy1a41e(mem, e)
    for k in range(MN):
        assert S.u16(mem, MDST + k * 2) == S.u16(mem, MSRC + k * 2)
    assert S.u16(mem, TBDST) == S.u16(mem, TBSRC)
    assert S.u16(mem, TBDST - 2) == WGUARD
    assert S.u16(mem, TBDST + TBN * 2) == WGUARD
    print("    /* M0: fixed block, tail runs */")
    ck("m0 first", "get16(mem, M_DST) == get16(mem, M_SRC)")
    ck("m0 last", "get16(mem, M_DST + 191 * 2u) == get16(mem, M_SRC + 191 * 2u)")
    ck("m0 tail", "get16(mem, T_DST) == get16(mem, T_SRC)")
    ck("m0 tail-lo", "get16(mem, T_DST - 2u) == 0x5A5Au")
    ck("m0 tail-hi", "get16(mem, T_DST + 32 * 2u) == 0x5A5Au")


def unqueue18f46(mem, q, t1, bank, iden):
    """Run $18F46."""
    e = q
    while True:
        qb = S.s8(mem, e)
        if qb == -1 or e >= q + 0x1F:
            return 0
        entry = S.u32(mem, t1 + qb * 4)
        if bank == S.s8(mem, entry) and iden == S.s8(mem, entry + 1):
            break
        e += 1
    mem[entry] = 0
    p3 = e
    while True:
        p1 = p3
        p3 = p1 + 1
        if S.s8(mem, p3) == -1:
            break
        if not p3 < q + 0x1F:
            break
    p2 = e
    while p2 < p1:
        mem[p2] = mem[p2 + 1]
        p2 += 1
    mem[p2] = 0xFF
    return 1


def stage_recclr(mem, hit):
    for k in range(NN):
        mem[NREC + k * NSTRIDE + 0x18] = 1
        mem[NREC + k * NSTRIDE + 0x19] = 0x10 + k
        mem[NREC + k * NSTRIDE + 0x25] = NBANK0 + k
    mem[NQ] = 0 if hit else NQTERM
    mem[NQ + 1] = NQTERM
    S.put32(mem, NT1, NENTRY)
    mem[NENTRY] = NBANK0
    mem[NENTRY + 1] = 0x10


def recclr_env():
    return {"base": NREC, "q": NQ, "t1": NT1}


def recclr190ee(mem, e):
    """Run $190EE."""
    s = e["base"]
    for _ in range(NN):
        mem[s + 0x18] = 0
        unqueue18f46(mem, e["q"], e["t1"], S.s8(mem, s + 0x25), S.s8(mem, s + 0x19))
        s += NSTRIDE


def v_n0():
    # N0: record 0 unqueues, every status clears.
    mem = fresh()
    e = recclr_env()
    stage_recclr(mem, True)
    recclr190ee(mem, e)
    for k in range(NN):
        assert mem[NREC + k * NSTRIDE + 0x18] == 0
    assert mem[NENTRY] == 0
    assert mem[NQ] == NQTERM
    print("    /* N0: hit unqueues, statuses clear */")
    ck("n0 entry", "mem[N_ENTRY] == 0")
    ck("n0 queue", "mem[N_Q] == 0xFF")
    ck("n0 status", "mem[N_REC + 0x18] == 0")


def v_n1():
    # N1: empty queue leaves entries alone, statuses clear.
    mem = fresh()
    e = recclr_env()
    stage_recclr(mem, False)
    recclr190ee(mem, e)
    for k in range(NN):
        assert mem[NREC + k * NSTRIDE + 0x18] == 0
    assert mem[NENTRY] == NBANK0
    assert mem[NQ] == NQTERM
    print("    /* N1: miss keeps the entry, statuses clear */")
    ck("n1 entry", "mem[N_ENTRY] == 0x20")
    ck("n1 queue", "mem[N_Q] == 0xFF")
    ck("n1 status", "mem[N_REC + 0x18] == 0")


def v_recclr():
    v_n0()
    v_n1()


def ptrmatch12dae(mem, e):
    """Run $12DAE."""
    want = S.u32(mem, e["rec"] + 2)
    for k in range(HN):
        s = e["tab"] + k * HSTRIDE
        if mem[s + 0x18] == 1 and (
            S.u32(mem, s + 0x3A) == want or (want == 0 and mem[s + 0x1F] == OFLAG)
        ):
            return 1
    return 0


def stage_ptrmatch(mem, want):
    S.put32(mem, OREC + 2, want)
    for k in range(HN):
        mem[HBASE + k * HSTRIDE + 0x3A] = 0
        mem[HBASE + k * HSTRIDE + 0x1F] = 0


def live_match(mem, k, ptr):
    mem[HBASE + k * HSTRIDE + 0x18] = 1
    S.put32(mem, HBASE + k * HSTRIDE + 0x3A, ptr)


def v_o0():
    # O0: late match at entry 20 reports 1.
    mem = fresh()
    stage_ptrmatch(mem, OWANT)
    live_match(mem, 7, OWANT + 1)
    live_match(mem, 20, OWANT)
    assert ptrmatch12dae(mem, {"rec": OREC, "tab": HBASE}) == 1
    print("    /* O0: late match reports 1 */")
    ck("o0 hit", "run_ptr() == 1")


def v_o1():
    # O1: null pointer with the flag byte reports 1.
    mem = fresh()
    stage_ptrmatch(mem, 0)
    mem[HBASE + 2 * HSTRIDE + 0x18] = 1
    S.put32(mem, HBASE + 2 * HSTRIDE + 0x3A, OWANT + 2)
    mem[HBASE + 5 * HSTRIDE + 0x18] = 1
    S.put32(mem, HBASE + 5 * HSTRIDE + 0x3A, OWANT + 3)
    mem[HBASE + 5 * HSTRIDE + 0x1F] = OFLAG
    assert ptrmatch12dae(mem, {"rec": OREC, "tab": HBASE}) == 1
    print("    /* O1: null pointer with flag reports 1 */")
    ck("o1 hit", "run_ptr() == 1")


def v_o2():
    # O2: full miss reports 0.
    mem = fresh()
    stage_ptrmatch(mem, OWANT)
    for k in range(0, HN, 2):
        mem[HBASE + k * HSTRIDE + 0x18] = 1
        S.put32(mem, HBASE + k * HSTRIDE + 0x3A, OWANT + k + 1)
    assert ptrmatch12dae(mem, {"rec": OREC, "tab": HBASE}) == 0
    print("    /* O2: full miss reports 0 */")
    ck("o2 miss", "run_ptr() == 0")


def v_o3():
    # O3: matching but dead record reports 0.
    mem = fresh()
    stage_ptrmatch(mem, OWANT)
    S.put32(mem, HBASE + 20 * HSTRIDE + 0x3A, OWANT)
    assert ptrmatch12dae(mem, {"rec": OREC, "tab": HBASE}) == 0
    print("    /* O3: dead record reports 0 */")
    ck("o3 dead", "run_ptr() == 0")


def v_o4():
    # O4: null pointer without the flag reports 0.
    mem = fresh()
    stage_ptrmatch(mem, 0)
    mem[HBASE + 5 * HSTRIDE + 0x18] = 1
    S.put32(mem, HBASE + 5 * HSTRIDE + 0x3A, OWANT + 3)
    assert ptrmatch12dae(mem, {"rec": OREC, "tab": HBASE}) == 0
    print("    /* O4: null pointer without flag reports 0 */")
    ck("o4 noflag", "run_ptr() == 0")


def v_ptrmatch():
    v_o0()
    v_o1()
    v_o2()
    v_o3()
    v_o4()


def recctl12f44(mem, e):
    """Run $12F44."""
    rec = e["rec"]
    sub = e["sub"]
    if sub < 0:
        return
    if sub == 0:
        S.put32(mem, rec + 0x3A, e["ptr"])
        mem[rec + 0x1A] = 3
        mem[rec + 0x18] = 1
    elif sub == 1:
        if S.u32(mem, e["req"]) == rec:
            S.put32(mem, e["req"] + 4, 0)
            S.put32(mem, e["req"], 0)
        mem[rec + 0x18] = 0
        mem[rec + 0x1A] = 0
        if S.s8(mem, rec + 0x1F) == QTICK:
            mem[e["cnt"]] = (mem[e["cnt"]] - 1) & 0xFF
        if S.s8(mem, rec + 0x1E) != 1:
            unqueue18f46(
                mem, e["q"], e["t1"], S.s8(mem, rec + 0x1F), S.s8(mem, rec + 0x19)
            )


def stage_recctl(mem):
    S.put32(mem, Q_REQ, Q_REC)
    mem[Q_CNT] = 5
    mem[NQ] = 3
    mem[NQ + 1] = 0xFF
    S.put32(mem, NT1 + 3 * 4, NENTRY)
    mem[NENTRY] = 6
    mem[NENTRY + 1] = 7


def v_q0():
    # Q0: negative sub does nothing.
    mem = fresh()
    stage_recctl(mem)
    recctl12f44(
        mem,
        {
            "rec": Q_REC,
            "sub": -1,
            "ptr": 0,
            "req": Q_REQ,
            "cnt": Q_CNT,
            "q": NQ,
            "t1": NT1,
        },
    )
    assert mem[Q_REC + 0x18] == 0
    assert mem[Q_REC + 0x1A] == 0
    print("q0 neg ignored")


def v_q1():
    # Q1: sub 0 plants the pointer and wakes the record.
    mem = fresh()
    stage_recctl(mem)
    recctl12f44(
        mem,
        {
            "rec": Q_REC,
            "sub": 0,
            "ptr": Q_PTR,
            "req": Q_REQ,
            "cnt": Q_CNT,
            "q": NQ,
            "t1": NT1,
        },
    )
    assert S.u32(mem, Q_REC + 0x3A) == Q_PTR
    assert mem[Q_REC + 0x1A] == QMODE
    assert mem[Q_REC + 0x18] == 1
    print("q1 plant ok")


def v_q2():
    # Q2: sub 1 clears the named request and unqueues.
    mem = fresh()
    stage_recctl(mem)
    mem[Q_REC + 0x18] = 1
    mem[Q_REC + 0x1A] = 1
    mem[Q_REC + 0x1F] = 6
    mem[Q_REC + 0x1E] = 0
    mem[Q_REC + 0x19] = 7
    recctl12f44(
        mem,
        {
            "rec": Q_REC,
            "sub": 1,
            "ptr": 0,
            "req": Q_REQ,
            "cnt": Q_CNT,
            "q": NQ,
            "t1": NT1,
        },
    )
    assert S.u32(mem, Q_REQ) == 0
    assert S.u32(mem, Q_REQ + 4) == 0
    assert mem[Q_REC + 0x18] == 0
    assert mem[Q_REC + 0x1A] == 0
    assert mem[Q_CNT] == QTICKED
    assert mem[NQ] == NQTERM
    assert mem[NENTRY] == 0
    print("q2 unplant ok")


def v_q3():
    # Q3: the exempt record skips the queue.
    mem = fresh()
    stage_recctl(mem)
    S.put32(mem, Q_REQ, QNOMATCH)
    mem[Q_REC + 0x18] = 1
    mem[Q_REC + 0x1A] = 1
    mem[Q_REC + 0x1F] = QTICK
    mem[Q_REC + 0x1E] = 1
    recctl12f44(
        mem,
        {
            "rec": Q_REC,
            "sub": 1,
            "ptr": 0,
            "req": Q_REQ,
            "cnt": Q_CNT,
            "q": NQ,
            "t1": NT1,
        },
    )
    assert S.u32(mem, Q_REQ) == QNOMATCH
    assert mem[Q_CNT] == QTICKED
    print("q3 exempt ok")


def v_q4():
    # Q4: request and queue mismatch keeps everything.
    mem = fresh()
    stage_recctl(mem)
    S.put32(mem, Q_REQ, QNOMATCH)
    mem[Q_REC + 0x18] = 1
    mem[Q_REC + 0x1A] = 1
    mem[Q_REC + 0x1F] = QTICK
    mem[Q_REC + 0x1E] = 0
    mem[Q_REC + 0x19] = 7
    qi = 9
    keep = 3
    mem[NQ] = qi
    S.put32(mem, NT1 + qi * 4, NENTRY + 4)
    mem[NENTRY + 4] = keep
    recctl12f44(
        mem,
        {
            "rec": Q_REC,
            "sub": 1,
            "ptr": 0,
            "req": Q_REQ,
            "cnt": Q_CNT,
            "q": NQ,
            "t1": NT1,
        },
    )
    assert S.u32(mem, Q_REQ) == QNOMATCH
    assert mem[Q_CNT] == QTICKED
    assert mem[NQ] == qi
    assert mem[NENTRY + 4] == keep
    print("q4 kept ok")


def v_q5():
    # Q5: sub 5 does nothing.
    mem = fresh()
    stage_recctl(mem)
    recctl12f44(
        mem,
        {
            "rec": Q_REC,
            "sub": 5,
            "ptr": 0,
            "req": Q_REQ,
            "cnt": Q_CNT,
            "q": NQ,
            "t1": NT1,
        },
    )
    assert mem[Q_REC + 0x18] == 0
    assert mem[Q_REC + 0x1A] == 0
    print("q5 other ignored")


def v_recctl():
    v_q0()
    v_q1()
    v_q2()
    v_q3()
    v_q4()
    v_q5()


# $193D8 absolute difference. Wraps mod 2^16 like the
# ROM word subtract, then signs the result.
ADSIGN = 0x8000  # sign bit splitting the wrapped difference
UNEARD = 0x0C  # neighbor window half-width
UEXEMPT = 2  # exempt record mode skipped by the scan


def adiff(a, b):
    d = (a - b) & 0xFFFF
    return d - 0x10000 if d >= ADSIGN else d


def nearscan193d8(mem, e):
    """Run $193D8."""
    for k in range(NN):
        s = e["tab"] + k * NSTRIDE
        if s == e["rec"] or mem[s + 0x18] == 0 or mem[s + 0x1A] == UEXEMPT:
            continue
        if (
            abs(adiff(S.u16(mem, s + 0x0C), e["x"])) < UNEARD
            and abs(adiff(S.u16(mem, s + 0x10), e["y"])) < UNEARD
        ):
            return 1
    return 0


def stage_near(mem):
    for k in range(NN):
        mem[NREC + k * NSTRIDE + 0x18] = 0


def v_u0():
    # U0: live record within 12 reports 1.
    mem = fresh()
    stage_near(mem)
    e = {"rec": NREC + 5 * NSTRIDE, "tab": NREC, "x": 0x100, "y": 0x200}
    mem[NREC + 3 * NSTRIDE + 0x18] = 1
    S.put16(mem, NREC + 3 * NSTRIDE + 0x0C, 0x105)
    S.put16(mem, NREC + 3 * NSTRIDE + 0x10, 0x1FA)
    assert nearscan193d8(mem, e) == 1
    print("    /* U0: neighbor reports 1 */")
    ck("u0 hit", "run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 1")


def v_u1():
    # U1: no live record nearby reports 0.
    mem = fresh()
    stage_near(mem)
    e = {"rec": NREC + 5 * NSTRIDE, "tab": NREC, "x": 0x100, "y": 0x200}
    assert nearscan193d8(mem, e) == 0
    print("    /* U1: empty table reports 0 */")
    ck("u1 miss", "run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 0")


def v_u2():
    # U2: self and mode-2 records do not count.
    mem = fresh()
    stage_near(mem)
    e = {"rec": NREC + 5 * NSTRIDE, "tab": NREC, "x": 0x100, "y": 0x200}
    mem[NREC + 5 * NSTRIDE + 0x18] = 1
    S.put16(mem, NREC + 5 * NSTRIDE + 0x0C, 0x100)
    S.put16(mem, NREC + 5 * NSTRIDE + 0x10, 0x200)
    mem[NREC + 2 * NSTRIDE + 0x18] = 1
    mem[NREC + 2 * NSTRIDE + 0x1A] = 2
    S.put16(mem, NREC + 2 * NSTRIDE + 0x0C, 0x100)
    S.put16(mem, NREC + 2 * NSTRIDE + 0x10, 0x200)
    assert nearscan193d8(mem, e) == 0
    print("    /* U2: self and exempt records report 0 */")
    ck("u2 skip", "run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 0")


def v_u3():
    # U3: exactly 12 away is not near.
    mem = fresh()
    stage_near(mem)
    e = {"rec": NREC + 5 * NSTRIDE, "tab": NREC, "x": 0x100, "y": 0x200}
    mem[NREC + 3 * NSTRIDE + 0x18] = 1
    S.put16(mem, NREC + 3 * NSTRIDE + 0x0C, 0x10C)
    S.put16(mem, NREC + 3 * NSTRIDE + 0x10, 0x200)
    assert nearscan193d8(mem, e) == 0
    print("    /* U3: twelve away reports 0 */")
    ck("u3 edge", "run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 0")


def v_u4():
    # U4: eleven away on the far axis reports 1.
    mem = fresh()
    stage_near(mem)
    e = {"rec": NREC + 5 * NSTRIDE, "tab": NREC, "x": 0x100, "y": 0x200}
    mem[NREC + 3 * NSTRIDE + 0x18] = 1
    S.put16(mem, NREC + 3 * NSTRIDE + 0x0C, 0x10B)
    S.put16(mem, NREC + 3 * NSTRIDE + 0x10, 0x200)
    assert nearscan193d8(mem, e) == 1
    print("    /* U4: eleven away reports 1 */")
    ck("u4 edge", "run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 1")


def v_nearscan():
    v_u0()
    v_u1()
    v_u2()
    v_u3()
    v_u4()


def transplant12dfa(mem, e):
    """Run $12DFA."""
    tab = S.u32(mem, e["lvl"] + e["level"] * 4)
    pc = tab
    done = False
    while S.s8(mem, pc) != -1 and not done:
        b0 = S.s8(mem, pc)
        b1 = S.s8(mem, pc + 1)
        if (
            ptrmatch12dae(mem, {"rec": pc, "tab": e["base9c"]}) == 0
            and (e["c2"] == b0 or e["c2"] == b1)
            and (e["c1"] < b0 or b1 < e["c1"])
        ):
            ptr = S.u32(mem, pc + 2)
            if ptr == 0:
                st = S.u16(mem, e["rand"])
                slot, st = R.rand13a98(st, 4)
                S.put16(mem, e["rand"], st)
                for j in range(4):
                    rec = freescan12d6e(mem, e["ptab"], HN)
                    if rec == FMISS:
                        done = True
                        break
                    S.put16(mem, rec + 0x52, b0 & 0xFFFF)
                    S.put16(mem, rec + 0x54, b1 & 0xFFFF)
                    recctl12f44(
                        mem,
                        {
                            "rec": rec,
                            "sub": 0,
                            "ptr": S.u32(mem, e["sub"] + slot * 16 + j * 4),
                            "req": e["req"],
                            "cnt": e["cnt"],
                            "q": e["q"],
                            "t1": e["t1"],
                        },
                    )
            else:
                rec = freescan12d6e(mem, e["ptab"], HN)
                if rec == FMISS:
                    done = True
                else:
                    S.put16(mem, rec + 0x52, b0 & 0xFFFF)
                    S.put16(mem, rec + 0x54, b1 & 0xFFFF)
                    recctl12f44(
                        mem,
                        {
                            "rec": rec,
                            "sub": 0,
                            "ptr": ptr,
                            "req": e["req"],
                            "cnt": e["cnt"],
                            "q": e["q"],
                            "t1": e["t1"],
                        },
                    )
        pc += 6
    for k in range(HN):
        s = e["base9c"] + k * HSTRIDE
        if mem[s + 0x18] == 1 and (
            (e["c1"] == S.s16(mem, s + 0x52) and e["c2"] < S.s16(mem, s + 0x52))
            or (e["c1"] == S.s16(mem, s + 0x54) and S.s16(mem, s + 0x54) < e["c2"])
        ):
            recctl12f44(
                mem,
                {
                    "rec": s,
                    "sub": 1,
                    "ptr": 0,
                    "req": e["req"],
                    "cnt": e["cnt"],
                    "q": e["q"],
                    "t1": e["t1"],
                },
            )


def stage_transplant(mem):
    for k in range(HN):
        S.put32(mem, D_PTAB + k * 4, D_REC + (k % D_N) * D_STRIDE)
    S.put32(mem, D_LVL, D_LV0)
    S.put32(mem, D_LVL + 4, D_LV1)
    mem[D_LV0] = D_E0[0]
    mem[D_LV0 + 1] = D_E0[1]
    S.put32(mem, D_LV0 + 2, D_E0[2])
    mem[D_LV0 + 6] = D_E1[0]
    mem[D_LV0 + 7] = D_E1[1]
    S.put32(mem, D_LV0 + 8, D_E1[2])
    # The terminator doubles as level 1's empty table.
    mem[D_LV0 + 12] = 0xFF
    for s in range(4):
        for j in range(4):
            S.put32(mem, D_SUB + s * 16 + j * 4, 0x6000 + s * 0x100 + j)


def transplant_env(level, c1, c2):
    return {
        "lvl": D_LVL,
        "level": level,
        "sub": D_SUB,
        "c1": c1,
        "c2": c2,
        "base9c": HBASE,
        "ptab": D_PTAB,
        "rand": D_RCELL,
        "req": Q_REQ,
        "cnt": Q_CNT,
        "q": NQ,
        "t1": NT1,
    }


def v_d0():
    # D0: entry E0 plants one record, sweep hits.
    mem = fresh()
    stage_transplant(mem)
    e = transplant_env(0, *D_C0)
    S.put32(mem, Q_REQ, 0x999)
    mem[Q_CNT] = 5
    mem[NQ] = 0
    mem[NQ + 1] = 0xFF
    S.put32(mem, NT1, NENTRY)
    mem[NENTRY] = 6
    mem[NENTRY + 1] = 0
    mem[HBASE + 3 * HSTRIDE + 0x18] = 1
    S.put16(mem, HBASE + 3 * HSTRIDE + 0x52, D_C0[0])
    S.put16(mem, HBASE + 3 * HSTRIDE + 0x54, D_E0[0])
    mem[HBASE + 3 * HSTRIDE + 0x1E] = 0
    mem[HBASE + 3 * HSTRIDE + 0x19] = 0
    mem[HBASE + 3 * HSTRIDE + 0x1F] = 6
    transplant12dfa(mem, e)
    assert S.u32(mem, D_REC + 0x3A) == D_E0[2]
    assert S.u16(mem, D_REC + 0x52) == D_E0[0]
    assert S.u16(mem, D_REC + 0x54) == D_E0[1]
    assert mem[D_REC + 0x1A] == QMODE
    assert mem[D_REC + 0x18] == 1
    assert mem[HBASE + 3 * HSTRIDE + 0x18] == 0
    assert mem[Q_CNT] == QTICKED
    assert mem[NQ] == NQTERM
    print("    /* D0: one plant, sweep hits */")
    ck("d0 ptr", "get32(mem, D_REC + 0x3Au) == 0x1E000u")
    ck("d0 pos", "get16(mem, D_REC + 0x52u) == 0x10u")
    ck("d0 wake", "mem[D_REC + 0x1Au] == 3")
    ck("d0 swept", "mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0")
    ck("d0 count", "mem[Q_CNT] == 4")


def v_d1():
    # D1: null entry plants four through the rand slot.
    mem = fresh()
    stage_transplant(mem)
    e = transplant_env(0, *D_C1)
    S.put16(mem, D_RCELL, DSEED)
    slot, _ = R.rand13a98(DSEED, 4)
    transplant12dfa(mem, e)
    for j in range(4):
        assert S.u32(mem, D_REC + j * D_STRIDE + 0x3A) == S.u32(
            mem, D_SUB + slot * 16 + j * 4
        )
        assert S.u16(mem, D_REC + j * D_STRIDE + 0x52) == D_E1[0]
        assert mem[D_REC + j * D_STRIDE + 0x18] == 1
    print(f"    /* D1: rand slot {slot}, four plants */")
    for j in range(4):
        ck(
            f"d1 plant{j}",
            f"get32(mem, D_REC + {j}u * D_STRIDE + 0x3Au) == "
            f"get32(mem, D_SUB + {slot * 16 + j * 4}u)",
        )
    ck("d1 wake", "mem[D_REC + 0x1Au] == 3")


def v_d2():
    # D2: live pointer skips the plant.
    mem = fresh()
    stage_transplant(mem)
    e = transplant_env(0, *D_C0)
    mem[HBASE + 5 * HSTRIDE + 0x18] = 1
    S.put32(mem, HBASE + 5 * HSTRIDE + 0x3A, D_E0[2])
    S.put16(mem, HBASE + 5 * HSTRIDE + 0x52, 0x30)
    S.put16(mem, HBASE + 5 * HSTRIDE + 0x54, 0x40)
    transplant12dfa(mem, e)
    for k in range(D_N):
        assert mem[D_REC + k * D_STRIDE + 0x18] == 0
    assert mem[HBASE + 5 * HSTRIDE + 0x18] == 1
    print("    /* D2: held pointer skips, sweep misses */")
    ck("d2 noplant", "mem[D_REC + 0x18] == 0")
    ck("d2 kept", "mem[H_BASE + 5u * H_STRIDE + 0x18u] == 1")


def v_d3():
    # D3: classes missing every entry plant nothing.
    mem = fresh()
    stage_transplant(mem)
    e = transplant_env(0, -1, -2)
    mem[HBASE + 7 * HSTRIDE + 0x18] = 1
    S.put16(mem, HBASE + 7 * HSTRIDE + 0x52, 0x30)
    S.put16(mem, HBASE + 7 * HSTRIDE + 0x54, 0x40)
    transplant12dfa(mem, e)
    for k in range(D_N):
        assert mem[D_REC + k * D_STRIDE + 0x18] == 0
    assert mem[HBASE + 7 * HSTRIDE + 0x18] == 1
    print("    /* D3: class miss plants nothing */")
    ck("d3 noplant", "mem[D_REC + 0x18] == 0")
    ck("d3 kept", "mem[H_BASE + 7u * H_STRIDE + 0x18u] == 1")


def v_d4():
    # D4: level 1 holds no table.
    mem = fresh()
    stage_transplant(mem)
    e = transplant_env(1, *D_C0)
    mem[HBASE + 7 * HSTRIDE + 0x18] = 1
    S.put16(mem, HBASE + 7 * HSTRIDE + 0x52, 0x30)
    S.put16(mem, HBASE + 7 * HSTRIDE + 0x54, 0x40)
    transplant12dfa(mem, e)
    for k in range(D_N):
        assert mem[D_REC + k * D_STRIDE + 0x18] == 0
    assert mem[HBASE + 7 * HSTRIDE + 0x18] == 1
    print("    /* D4: empty level plants nothing */")
    ck("d4 noplant", "mem[D_REC + 0x18] == 0")
    ck("d4 kept", "mem[H_BASE + 7u * H_STRIDE + 0x18u] == 1")


def v_transplant():
    v_d0()
    v_d1()
    v_d2()
    v_d3()
    v_d4()


def v_plantrec():
    # G0: free record plants through sub 0.
    mem = fresh()
    e = {"ftab": FTAB, "ptr": GPTR}
    stage_scan(mem, (1, 2, 0))
    plantrec12d46(mem, e)
    assert S.u32(mem, FREC2 + 0x3A) == GPTR
    assert mem[FREC2 + 0x1A] == GMODE
    assert mem[FREC2 + 0x18] == 1
    print("    /* G0: free record plants */")
    ck("g0 ptr", "get32(mem, F_REC2 + 0x3Au) == 0x1D854u")
    ck("g0 mode", "mem[F_REC2 + 0x1A] == 3")
    ck("g0 status", "mem[F_REC2 + 0x18] == 1")
    # G1: none free leaves the records alone.
    mem = fresh()
    stage_scan(mem, (1, 2, 3))
    plantrec12d46(mem, e)
    assert S.u32(mem, FREC + 0x3A) == 0
    assert mem[FREC + 0x1A] == 0
    assert mem[FREC + 0x18] == 1
    print("    /* G1: none free, no write */")
    ck("g1 ptr", "get32(mem, F_REC + 0x3Au) == 0")
    ck("g1 mode", "mem[F_REC + 0x1A] == 0")
    ck("g1 status", "mem[F_REC + 0x18] == 1")


def v_freescan():
    # F0: first free record wins.
    mem = fresh()
    stage_scan(mem, (1, 2, 0))
    assert freescan12d6e(mem, FTAB, FN) == FREC2
    print("    /* F0: first free record */")
    ck("f0 rec", "run_scan() == F_REC2")
    # F1: none free returns -1.
    mem = fresh()
    stage_scan(mem, (1, 2, 3))
    assert freescan12d6e(mem, FTAB, FN) == FMISS
    print("    /* F1: none free */")
    ck("f1 miss", "run_scan() == -1")


def v_m0():
    # M0: first-slot holder reports 1.
    mem = fresh()
    stage_mmatch(mem, MWANT)
    live_mheld(mem, 0, MWANT)
    assert marbmatch159d8(mem, {"rec": MREC, "base": V_BASE}) == 1
    print("    /* M0: first holder reports 1 */")
    ck("m0 hit", "run_mmatch() == 1")


def v_m1():
    # M1: second-slot holder reports 1.
    mem = fresh()
    stage_mmatch(mem, MWANT)
    live_mheld(mem, 1, MWANT)
    assert marbmatch159d8(mem, {"rec": MREC, "base": V_BASE}) == 1
    print("    /* M1: second holder reports 1 */")
    ck("m1 hit", "run_mmatch() == 1")


def v_m2():
    # M2: live records holding other pointers report 0.
    mem = fresh()
    stage_mmatch(mem, MWANT)
    live_mheld(mem, 0, MWANT + 1)
    live_mheld(mem, 1, MWANT + 2)
    assert marbmatch159d8(mem, {"rec": MREC, "base": V_BASE}) == 0
    print("    /* M2: live miss reports 0 */")
    ck("m2 miss", "run_mmatch() == 0")


def v_m3():
    # M3: matching but dead records report 0.
    mem = fresh()
    stage_mmatch(mem, MWANT)
    S.put32(mem, V_BASE + 0x72, MWANT)
    assert marbmatch159d8(mem, {"rec": MREC, "base": V_BASE}) == 0
    print("    /* M3: dead match reports 0 */")
    ck("m3 dead", "run_mmatch() == 0")


def v_marbmatch():
    v_m0()
    v_m1()
    v_m2()
    v_m3()


def put_place_entry(mem, e, *spec):
    b0, b1, ptr, b6 = spec
    mem[e] = b0 & 0xFF
    mem[e + 1] = b1 & 0xFF
    S.put32(mem, e + 2, ptr)
    mem[e + 6] = b6 & 0xFF
    mem[e + 8] = 0xFF


def stage_place_common(mem):
    S.put32(mem, P_LVL, P_LV0)
    S.put32(mem, P_LVL + 4, P_LV1)
    S.put32(mem, P_PIB, P_PI)
    S.put32(mem, P_M8, P_M8R)
    S.put32(mem, P_M8 + 4, P_M8R)
    S.put16(mem, P_M8R + 0x0C, 0x20)
    S.put16(mem, P_M8R + 0x10, 0x30)
    S.put16(mem, P_M8R + 0x14, 0x40)


def v_p0():
    # P0: straddling entry plants the free slot and inserts.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, P_B0, P_B1, P_PTR, P_B6)
    mem[P_PTR] = P_PX
    mem[P_PTR + 1] = P_PY
    stage_marb(mem, (0, 0))
    mem[V_BASE + 0x19] = P_IDX0
    mem[V_BASE + V_STRIDE + 0x19] = P_IDX1
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    s = V_BASE + V_STRIDE
    assert S.u32(mem, s + 0x6E) == P_PTR
    assert S.u32(mem, s + 0x72) == P_PTR
    assert mem[s + 0x1B] == P_B6
    assert S.u16(mem, s + 0x76) == P_B0
    assert S.u16(mem, s + 0x78) == P_B1
    assert S.u32(mem, s + 0x0C) == P_X0
    assert S.u32(mem, s + 0x10) == P_Y0
    assert mem[s + 0x18] == 1
    assert mem[s + 0x1A] == P_MODE
    assert S.u16(mem, s + 0x6C) == P_TIMER
    assert mem[s + 0x36] == 0
    assert S.u32(mem, s + 0x22) == 0
    assert S.u32(mem, s + 0x26) == 0
    assert S.u32(mem, s + 0x1E) == P_PACK
    assert S.u16(mem, P_DISP + 0x16) == P_TILEX
    assert S.u16(mem, P_DISP + 0x18) == P_TILEY
    assert mem[V_BASE + 0x18] == 0
    assert mem[P_SSP] == P_SPAWN_A
    assert mem[P_SSP + 1] == P_IDX1
    assert mem[P_SQ] == 0
    assert S.u16(mem, P_SPX + 2) == P_BOXX
    assert S.u16(mem, P_SPX + 4) == P_BOXY
    assert S.u16(mem, P_SPX + 6) == P_BOXZ
    print("    /* P0: plant and insert */")
    ck("p0 hold", "get32(mem, V_BASE + V_STRIDE + 0x6Eu) == P_PTR")
    ck("p0 class", "get16(mem, V_BASE + V_STRIDE + 0x76u) == 0x10")
    ck("p0 pos", "get32(mem, V_BASE + V_STRIDE + 0x0Cu) == 0x240000ul")
    ck("p0 live", "mem[V_BASE + V_STRIDE + 0x18u] == 1")
    ck("p0 mode", "mem[V_BASE + V_STRIDE + 0x1Au] == 0x20")
    ck("p0 timer", "get16(mem, V_BASE + V_STRIDE + 0x6Cu) == 0xFFFF")
    ck("p0 pack", "get32(mem, V_BASE + V_STRIDE + 0x1Eu) == 0x90002Cul")
    ck("p0 box", "get16(mem, P_SPX + 2u) == 0x1D")
    ck("p0 spawn", "mem[P_SSP] == 2")
    ck("p0 queue", "mem[P_SQ] == 0")
    ck("p0 kept", "mem[V_BASE + 0x18] == 0")
    ck("p0 tiles", "get16(mem, P_DISP + 0x16u) == 4")


def v_p1():
    # P1: empty list plants nothing.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    mem[P_LV0] = 0xFF
    stage_marb(mem, (0, 0))
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    assert mem[V_BASE + 0x18] == 0
    assert mem[V_BASE + V_STRIDE + 0x18] == 0
    assert mem[P_SSP] == 0
    assert mem[P_SQ] == NQTERM
    print("    /* P1: empty list, nothing planted */")
    ck("p1 dead0", "mem[V_BASE + 0x18] == 0")
    ck("p1 dead1", "mem[V_BASE + V_STRIDE + 0x18u] == 0")
    ck("p1 spawn", "mem[P_SSP] == 0")
    ck("p1 queue", "mem[P_SQ] == 0xFF")


def v_p2():
    # P2: full table breaks to a sweep kill.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, P_B0, P_B1, P_PTR, P_B6)
    stage_marb(mem, (1, 1))
    S.put16(mem, V_BASE + 0x76, P_C1)
    mem[V_BASE + 0x19] = 5
    S.put16(mem, V_BASE + V_STRIDE + 0x76, 0x77)
    mem[V_BASE + V_STRIDE + 0x19] = 6
    mem[P_KQ] = 0
    mem[P_KQ + 1] = 0xFF
    S.put32(mem, P_KT1, P_KE)
    mem[P_KE] = 2
    mem[P_KE + 1] = 5
    marbplace15a12(mem, e)
    assert mem[V_BASE + 0x18] == 0
    assert mem[P_KE] == 0
    assert mem[P_KQ] == NQTERM
    assert mem[V_BASE + V_STRIDE + 0x18] == 1
    assert mem[P_SSP] == 0
    print("    /* P2: full table, sweep kills */")
    ck("p2 cleared", "mem[V_BASE + 0x18] == 0")
    ck("p2 entry", "mem[P_KE] == 0")
    ck("p2 queue", "mem[P_KQ] == 0xFF")
    ck("p2 kept", "mem[V_BASE + V_STRIDE + 0x18u] == 1")
    ck("p2 noplant", "mem[P_SSP] == 0")


def v_p3():
    # P3: held pointer skips planting.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, P_B0, P_B1, P_PTR, P_B6)
    stage_marb(mem, (1, 0))
    S.put32(mem, V_BASE + 0x72, P_PTR)
    S.put16(mem, V_BASE + 0x76, 0x77)
    S.put16(mem, V_BASE + V_STRIDE + 0x76, 0x77)
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    assert mem[V_BASE + 0x18] == 1
    assert mem[V_BASE + V_STRIDE + 0x18] == 0
    assert mem[P_SSP] == 0
    print("    /* P3: held pointer, no plant */")
    ck("p3 kept", "mem[V_BASE + 0x18] == 1")
    ck("p3 free", "mem[V_BASE + V_STRIDE + 0x18u] == 0")
    ck("p3 noplant", "mem[P_SSP] == 0")


def v_p4():
    # P4: missing classes plant nothing.
    mem = fresh()
    e = marbplace_env(0x7F, 0x7E)
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, P_B0, P_B1, P_PTR, P_B6)
    stage_marb(mem, (0, 0))
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    assert mem[V_BASE + 0x18] == 0
    assert mem[V_BASE + V_STRIDE + 0x18] == 0
    assert mem[P_SSP] == 0
    print("    /* P4: class miss, no plant */")
    ck("p4 dead0", "mem[V_BASE + 0x18] == 0")
    ck("p4 dead1", "mem[V_BASE + V_STRIDE + 0x18u] == 0")
    ck("p4 noplant", "mem[P_SSP] == 0")


def v_p5():
    # P5: held entry skipped, later entry plants.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, 0x30, 0x31, P_PTR, P_B6)
    put_place_entry(mem, P_LV0 + 8, P_B0, P_B1, P_PTR2, P_B6)
    mem[P_PTR2] = 0x06
    mem[P_PTR2 + 1] = 0x07
    stage_marb(mem, (1, 0))
    S.put32(mem, V_BASE + 0x72, P_PTR)
    S.put16(mem, V_BASE + 0x76, 0x77)
    S.put16(mem, V_BASE + V_STRIDE + 0x76, 0x77)
    mem[V_BASE + V_STRIDE + 0x19] = P_IDX1
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    s = V_BASE + V_STRIDE
    assert S.u32(mem, s + 0x6E) == P_PTR2
    assert S.u32(mem, s + 0x72) == P_PTR2
    assert S.u16(mem, s + 0x76) == P_B0
    assert S.u16(mem, s + 0x78) == P_B1
    assert S.u32(mem, s + 0x0C) == P_X1
    assert S.u32(mem, s + 0x10) == P_Y1
    assert mem[s + 0x18] == 1
    assert mem[V_BASE + 0x18] == 1
    assert S.u32(mem, V_BASE + 0x6E) == 0
    print("    /* P5: held entry skipped, later plants */")
    ck("p5 hold", "get32(mem, V_BASE + V_STRIDE + 0x6Eu) == P_PTR2")
    ck("p5 pos", "get32(mem, V_BASE + V_STRIDE + 0x0Cu) == 0x340000ul")
    ck("p5 bound", "get16(mem, V_BASE + V_STRIDE + 0x78u) == 0x15")
    ck("p5 live", "mem[V_BASE + V_STRIDE + 0x18u] == 1")
    ck("p5 kept", "mem[V_BASE + 0x18] == 1")
    ck("p5 noplant", "get32(mem, V_BASE + 0x6Eu) == 0")


def v_p6():
    # P6: full spawn table skips the insert.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    e["spawn"]["send"] = P_SSP
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, P_B0, P_B1, P_PTR, P_B6)
    mem[P_PTR] = P_PX
    mem[P_PTR + 1] = P_PY
    stage_marb(mem, (0, 0))
    mem[V_BASE + 0x19] = P_IDX0
    mem[V_BASE + V_STRIDE + 0x19] = P_IDX1
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    s = V_BASE + V_STRIDE
    assert mem[s + 0x18] == 1
    assert mem[P_SSP] == 0
    assert mem[P_SQ] == NQTERM
    print("    /* P6: spawn full, plant stands */")
    ck("p6 live", "mem[V_BASE + V_STRIDE + 0x18u] == 1")
    ck("p6 spawn", "mem[P_SSP] == 0")
    ck("p6 queue", "mem[P_SQ] == 0xFF")


def stage_place_overlap(mem):
    S.put32(mem, P_BT, P_BX)
    S.put32(mem, P_BT + 4, P_BX)
    S.put16(mem, P_BX, 0x1D)
    S.put16(mem, P_BX + 2, 0x2D)
    S.put16(mem, P_BX + 4, 0x41)
    S.put16(mem, P_BX + 6, 0x23)
    S.put16(mem, P_BX + 8, 0x33)
    S.put16(mem, P_BX + 10, 0x47)


def v_p7():
    # P7: overlapping entry advances, insert lands past it.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, P_B0, P_B1, P_PTR, P_B6)
    mem[P_PTR] = P_PX
    mem[P_PTR + 1] = P_PY
    stage_marb(mem, (0, 0))
    mem[V_BASE + 0x19] = P_IDX0
    mem[V_BASE + V_STRIDE + 0x19] = P_IDX1
    mem[P_SQ] = 0
    mem[P_SQ + 1] = 0xFF
    stage_place_overlap(mem)
    mem[P_SSP] = 9
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    assert mem[P_SQ] == 1
    assert mem[P_SQ + 1] == 0
    assert mem[P_SSP] == P_OCC
    assert mem[P_SSP + 0x0E] == P_SPAWN_A
    assert mem[P_SSP + 0x0E + 1] == P_IDX1
    assert mem[V_BASE + V_STRIDE + 0x18] == 1
    print("    /* P7: overlap stops, insert shifts */")
    ck("p7 slot", "mem[P_SQ] == 1")
    ck("p7 kept", "mem[P_SQ + 1u] == 0")
    ck("p7 held", "mem[P_SSP] == 9")
    ck("p7 spawn", "mem[P_SSP + 0x0Eu] == 2")
    ck("p7 live", "mem[V_BASE + V_STRIDE + 0x18u] == 1")


def v_p8():
    # P8: no overlap anywhere skips the insert.
    mem = fresh()
    e = marbplace_env(P_C1, P_C2)
    e["spawn"]["qend"] = P_SQ + 2
    stage_place_common(mem)
    S.put16(mem, P_LIDX, 0)
    put_place_entry(mem, P_LV0, P_B0, P_B1, P_PTR, P_B6)
    mem[P_PTR] = P_PX
    mem[P_PTR + 1] = P_PY
    stage_marb(mem, (0, 0))
    mem[V_BASE + 0x19] = P_IDX0
    mem[V_BASE + V_STRIDE + 0x19] = P_IDX1
    mem[P_SQ] = 0
    mem[P_SQ + 1] = 1
    S.put32(mem, P_BT, P_M8R)
    S.put32(mem, P_BT + 4, P_M8R)
    mem[P_KQ] = 0xFF
    marbplace15a12(mem, e)
    assert mem[P_SQ] == 0
    assert mem[P_SQ + 1] == 1
    assert mem[P_SSP] == 0
    assert mem[V_BASE + V_STRIDE + 0x18] == 1
    print("    /* P8: no overlap, no insert */")
    ck("p8 q0", "mem[P_SQ] == 0")
    ck("p8 q1", "mem[P_SQ + 1u] == 1")
    ck("p8 spawn", "mem[P_SSP] == 0")
    ck("p8 live", "mem[V_BASE + V_STRIDE + 0x18u] == 1")


def v_marbplace():
    v_p0()
    v_p1()
    v_p2()
    v_p3()
    v_p4()
    v_p5()
    v_p6()
    v_p7()
    v_p8()


def v_j0():
    # J0: all clear, the later entry wins.
    mem = fresh()
    stage_foe(mem, (0, 0, 0, 0))
    assert foefree14bce(mem, J_TAB) == J_BASE + 3 * J_STRIDE
    print("    /* J0: all clear, later wins */")
    ck("j0 last", "run_foefree() == J_BASE + 3 * J_STRIDE")


def v_j1():
    # J1: first clear only.
    mem = fresh()
    stage_foe(mem, (0, 1, 2, 3))
    assert foefree14bce(mem, J_TAB) == J_BASE
    print("    /* J1: first clear only */")
    ck("j1 first", "run_foefree() == J_BASE")


def v_j2():
    # J2: none clear returns -1.
    mem = fresh()
    stage_foe(mem, (1, 2, 3, 4))
    assert foefree14bce(mem, J_TAB) == JMISS
    print("    /* J2: none clear */")
    ck("j2 miss", "run_foefree() == -1")


def v_j3():
    # J3: scattered clears, the last one wins.
    mem = fresh()
    stage_foe(mem, (1, 0, 1, 0))
    assert foefree14bce(mem, J_TAB) == J_BASE + 3 * J_STRIDE
    print("    /* J3: scattered clears, last wins */")
    ck("j3 last", "run_foefree() == J_BASE + 3 * J_STRIDE")


def v_foefree():
    v_j0()
    v_j1()
    v_j2()
    v_j3()


def v_k0():
    # K0: first-slot holder reports 1.
    mem = fresh()
    stage_fheld(mem, JWANT)
    live_fheld(mem, 0, JWANT)
    assert foeheld14c0c(mem, {"rec": J_REC, "base": J_BASE}) == 1
    print("    /* K0: first holder reports 1 */")
    ck("k0 hit", "run_fheld() == 1")


def v_k1():
    # K1: last-slot holder reports 1.
    mem = fresh()
    stage_fheld(mem, JWANT)
    live_fheld(mem, 3, JWANT)
    assert foeheld14c0c(mem, {"rec": J_REC, "base": J_BASE}) == 1
    print("    /* K1: last holder reports 1 */")
    ck("k1 hit", "run_fheld() == 1")


def v_k2():
    # K2: live records holding other pointers report 0.
    mem = fresh()
    stage_fheld(mem, JWANT)
    live_fheld(mem, 0, JWANT + 1)
    live_fheld(mem, 1, JWANT + 2)
    live_fheld(mem, 2, JWANT + 3)
    live_fheld(mem, 3, JWANT + 4)
    assert foeheld14c0c(mem, {"rec": J_REC, "base": J_BASE}) == 0
    print("    /* K2: live miss reports 0 */")
    ck("k2 miss", "run_fheld() == 0")


def v_k3():
    # K3: matching but dead records report 0.
    mem = fresh()
    stage_fheld(mem, JWANT)
    S.put32(mem, J_BASE + 0x4E, JWANT)
    live_fheld(mem, 2, JWANT + 1)
    assert foeheld14c0c(mem, {"rec": J_REC, "base": J_BASE}) == 0
    print("    /* K3: dead match reports 0 */")
    ck("k3 dead", "run_fheld() == 0")


def v_foeheld():
    v_k0()
    v_k1()
    v_k2()
    v_k3()


def acidheld1730c(mem, e):
    """Run $1730C."""
    want = S.u32(mem, e["rec"] + 2)
    for k in range(Y_N):
        s = e["base"] + k * Y_STRIDE
        if mem[s + 0x18] != 0 and S.u32(mem, s + 0x30) == want:
            return 1
    return 0


def stage_acid(mem, want):
    S.put32(mem, Y_REC + 2, want)
    for k in range(Y_N):
        s = Y_BASE + k * Y_STRIDE
        mem[s + 0x18] = 0
        S.put32(mem, s + 0x30, 0)


def live_acid(mem, k, ptr):
    mem[Y_BASE + k * Y_STRIDE + 0x18] = 1
    S.put32(mem, Y_BASE + k * Y_STRIDE + 0x30, ptr)


def v_l0():
    # L0: first holder reports 1.
    mem = fresh()
    stage_acid(mem, Y_WANT)
    live_acid(mem, 0, Y_WANT)
    assert acidheld1730c(mem, {"rec": Y_REC, "base": Y_BASE}) == 1
    print("    /* L0: first holder reports 1 */")
    ck("l0 hit", "run_acidheld() == 1")


def v_l1():
    # L1: last holder reports 1.
    mem = fresh()
    stage_acid(mem, Y_WANT)
    live_acid(mem, 6, Y_WANT)
    assert acidheld1730c(mem, {"rec": Y_REC, "base": Y_BASE}) == 1
    print("    /* L1: last holder reports 1 */")
    ck("l1 hit", "run_acidheld() == 1")


def v_l2():
    # L2: live records holding other pointers report 0.
    mem = fresh()
    stage_acid(mem, Y_WANT)
    for k in range(Y_N):
        live_acid(mem, k, Y_WANT + k + 1)
    assert acidheld1730c(mem, {"rec": Y_REC, "base": Y_BASE}) == 0
    print("    /* L2: live miss reports 0 */")
    ck("l2 miss", "run_acidheld() == 0")


def v_l3():
    # L3: matching but dead records report 0.
    mem = fresh()
    stage_acid(mem, Y_WANT)
    S.put32(mem, Y_BASE + 0x30, Y_WANT)
    live_acid(mem, 3, Y_WANT + 1)
    assert acidheld1730c(mem, {"rec": Y_REC, "base": Y_BASE}) == 0
    print("    /* L3: dead match reports 0 */")
    ck("l3 dead", "run_acidheld() == 0")


def v_acidheld():
    v_l0()
    v_l1()
    v_l2()
    v_l3()


def acidstepx1d242(tx, ty, x, y):
    """X-first step pair."""
    if x > tx:
        return (-8, 0)
    if x < tx:
        return (8, 0)
    if y > ty:
        return (0, -8)
    if y < ty:
        return (0, 8)
    return (0, 0)


def acidstepy1d242(tx, ty, x, y):
    """Y-first step pair."""
    if y > ty:
        return (0, -8)
    if y < ty:
        return (0, 8)
    if x > tx:
        return (-8, 0)
    if x < tx:
        return (8, 0)
    return (0, 0)


def acidstep1d242(mem, e):
    """Run $1D242."""
    slot = e["slot"]
    x = s16v((S.s32(mem, slot + 0x0C) >> 19) & 0xFFFF)
    y = s16v((S.s32(mem, slot + 0x10) >> 19) & 0xFFFF)
    rec = S.u32(mem, slot + 0x2C)
    tx = S.s8(mem, rec)
    ty = S.s8(mem, rec + 1)
    if S.u32(mem, slot) == 0:
        dx, dy = acidstepx1d242(tx, ty, x, y)
    else:
        dx, dy = acidstepy1d242(tx, ty, x, y)
    if dy > 0:
        S.put32(mem, slot + 0x3E, 0x20EC4)
    elif dy < 0:
        S.put32(mem, slot + 0x3E, 0x20EE4)
    elif dx > 0:
        S.put32(mem, slot + 0x3E, 0x20EA4)
    else:
        S.put32(mem, slot + 0x3E, 0x20F24)
    S.put32(mem, slot, (dx << 16) & 0xFFFFFFFF)
    S.put32(mem, slot + 4, (dy << 16) & 0xFFFFFFFF)
    S.put32(mem, slot + 0x3A, S.u32(mem, slot + 0x3E))
    mem[slot + 0x24] = 0
    mem[slot + 0x25] = 2
    acidscan1d242(mem, e)


def acidscan1d242(mem, e):
    """Run the $1D242 player-slot scan."""
    slot = e["slot"]
    n = S.u16(mem, e["cnt"])
    c = 0
    while c != n:
        s = e["base"] + c * 0xE2
        if (
            mem[s + 0x18] == 1
            and mem[s + 0x1B] == mem[slot + 0x1B]
            and mem[s + 0x1B] == A_IDX6
        ):
            mem[slot + 0x25] = 1
            break
        c = (c + 1) & 0xFF


def v_a0():
    # A0: x-first step toward +x.
    mem = fresh()
    e = {"slot": A_SLOT, "base": SLOT, "cnt": COUNT}
    S.put32(mem, A_SLOT + 0x2C, A_REC)
    mem[A_REC] = 5
    mem[A_REC + 1] = 7
    S.put16(mem, COUNT, 2)
    acidstep1d242(mem, e)
    assert S.u32(mem, A_SLOT) == A_V8
    assert S.u32(mem, A_SLOT + 4) == 0
    assert S.u32(mem, A_SLOT + 0x3E) == A_FEA4
    assert S.u32(mem, A_SLOT + 0x3A) == A_FEA4
    assert mem[A_SLOT + 0x24] == 0
    assert mem[A_SLOT + 0x25] == A_SET2
    print("    /* A0: x-first step toward +x */")
    ck("a0 vel", "get32(mem, A_SLOT) == 0x80000")
    ck("a0 frame", "get32(mem, A_SLOT + 0x3Eu) == 0x20EA4")
    ck("a0 kept", "mem[A_SLOT + 0x25] == 2")


def v_a1():
    # A1: y-first step toward +y with a player match.
    mem = fresh()
    e = {"slot": A_SLOT, "base": SLOT, "cnt": COUNT}
    S.put32(mem, A_SLOT, 1)
    S.put32(mem, A_SLOT + 0x2C, A_REC)
    mem[A_REC] = 3
    mem[A_REC + 1] = 9
    mem[A_SLOT + 0x1B] = 6
    S.put16(mem, COUNT, 2)
    mem[SLOT + 0x18] = 1
    mem[SLOT + 0x1B] = 6
    acidstep1d242(mem, e)
    assert S.u32(mem, A_SLOT + 4) == A_V8
    assert S.u32(mem, A_SLOT) == 0
    assert S.u32(mem, A_SLOT + 0x3E) == A_FEC4
    assert mem[A_SLOT + 0x25] == 1
    print("    /* A1: y-first step toward +y */")
    ck("a1 vel", "get32(mem, A_SLOT + 4u) == 0x80000")
    ck("a1 frame", "get32(mem, A_SLOT + 0x3Eu) == 0x20EC4")
    ck("a1 flag", "mem[A_SLOT + 0x25] == 1")


def v_a2():
    # A2: y-first step toward -y.
    mem = fresh()
    e = {"slot": A_SLOT, "base": SLOT, "cnt": COUNT}
    S.put32(mem, A_SLOT, 1)
    S.put32(mem, A_SLOT + 0x10, 0x480000)
    S.put32(mem, A_SLOT + 0x2C, A_REC)
    mem[A_REC] = 0
    mem[A_REC + 1] = 3
    S.put16(mem, COUNT, 0)
    acidstep1d242(mem, e)
    assert S.u32(mem, A_SLOT + 4) == A_VN8
    assert S.u32(mem, A_SLOT) == 0
    assert S.u32(mem, A_SLOT + 0x3E) == A_FEE4
    assert mem[A_SLOT + 0x25] == A_SET2
    print("    /* A2: y-first step toward -y */")
    ck("a2 vel", "get32(mem, A_SLOT + 4u) == 0xFFF80000")
    ck("a2 frame", "get32(mem, A_SLOT + 0x3Eu) == 0x20EE4")
    ck("a2 kept", "mem[A_SLOT + 0x25] == 2")


def v_a3():
    # A3: arrival steps nothing.
    mem = fresh()
    e = {"slot": A_SLOT, "base": SLOT, "cnt": COUNT}
    S.put32(mem, A_SLOT + 0x2C, A_REC)
    mem[A_SLOT + 0x1B] = 7
    S.put16(mem, COUNT, 2)
    mem[SLOT + 0x18] = 1
    mem[SLOT + 0x1B] = 6
    acidstep1d242(mem, e)
    assert S.u32(mem, A_SLOT) == 0
    assert S.u32(mem, A_SLOT + 4) == 0
    assert S.u32(mem, A_SLOT + 0x3E) == A_FF24
    assert mem[A_SLOT + 0x25] == A_SET2
    print("    /* A3: arrival steps nothing */")
    ck("a3 zero", "get32(mem, A_SLOT) == 0")
    ck("a3 frame", "get32(mem, A_SLOT + 0x3Eu) == 0x20F24")
    ck("a3 kept", "mem[A_SLOT + 0x25] == 2")


def v_acidstep():
    v_a0()
    v_a1()
    v_a2()
    v_a3()


def acidmove1d1ec(mem, e):
    """Run $1D1EC."""
    slot = e["slot"]
    rec = S.u32(mem, slot + 0x2C)
    x = s16v((S.s32(mem, slot + 0x0C) >> 19) & 0xFFFF)
    y = s16v((S.s32(mem, slot + 0x10) >> 19) & 0xFFFF)
    if S.s8(mem, rec) == x and S.s8(mem, rec + 1) == y:
        S.put32(
            mem,
            slot + 0x2C,
            (S.u32(mem, slot + 0x30) + S.s8(mem, rec + 2) * 4) & 0xFFFFFFFF,
        )
    acidstep1d242(mem, e)


def v_gm0():
    # GM0: arrival matches, advance fires, x-first step.
    mem = fresh()
    e = {"slot": A_SLOT, "base": SLOT, "cnt": COUNT}
    S.put32(mem, A_SLOT + 0x0C, (A_MX << 19) & 0xFFFFFFFF)
    S.put32(mem, A_SLOT + 0x10, (-84 << 19) & 0xFFFFFFFF)
    S.put32(mem, A_SLOT + 0x2C, A_REC)
    S.put32(mem, A_SLOT + 0x30, A_TBL)
    mem[A_REC] = A_MX
    mem[A_REC + 1] = A_MY
    mem[A_REC + 2] = A_NEXT
    mem[A_REC2] = A_TX2
    mem[A_REC2 + 1] = A_TY2
    S.put16(mem, COUNT, 0)
    acidmove1d1ec(mem, e)
    assert S.u32(mem, A_SLOT + 0x2C) == A_REC2
    assert S.u32(mem, A_SLOT) == A_VN8
    assert S.u32(mem, A_SLOT + 4) == 0
    assert S.u32(mem, A_SLOT + 0x3E) == A_FF24
    assert S.u32(mem, A_SLOT + 0x3A) == A_FF24
    assert mem[A_SLOT + 0x24] == 0
    assert mem[A_SLOT + 0x25] == A_SET2
    print("    /* GM0: arrival matches, advance fires */")
    ck("gm0 next", "get32(mem, A_SLOT + 0x2Cu) == A_REC2")
    ck("gm0 vel", "get32(mem, A_SLOT) == 0xFFF80000ul")
    ck("gm0 still", "get32(mem, A_SLOT + 0x04u) == 0")
    ck("gm0 frame", "get32(mem, A_SLOT + 0x3Eu) == 0x20F24u")
    ck("gm0 link", "get32(mem, A_SLOT + 0x3Au) == 0x20F24u")


def v_gm1():
    # GM1: x mismatch, no advance, x-first step at same record.
    mem = fresh()
    e = {"slot": A_SLOT, "base": SLOT, "cnt": COUNT}
    S.put32(mem, A_SLOT + 0x0C, (A_MX << 19) & 0xFFFFFFFF)
    S.put32(mem, A_SLOT + 0x10, (-84 << 19) & 0xFFFFFFFF)
    S.put32(mem, A_SLOT + 0x2C, A_REC)
    S.put32(mem, A_SLOT + 0x30, A_TBL)
    mem[A_REC] = A_MX + 1
    mem[A_REC + 1] = A_MY
    mem[A_REC + 2] = A_NEXT
    S.put16(mem, COUNT, 0)
    acidmove1d1ec(mem, e)
    assert S.u32(mem, A_SLOT + 0x2C) == A_REC
    assert S.u32(mem, A_SLOT) == A_V8
    assert S.u32(mem, A_SLOT + 4) == 0
    assert S.u32(mem, A_SLOT + 0x3E) == A_FEA4
    print("    /* GM1: x mismatch, no advance */")
    ck("gm1 kept", "get32(mem, A_SLOT + 0x2Cu) == A_REC")
    ck("gm1 vel", "get32(mem, A_SLOT) == 0x80000")
    ck("gm1 still", "get32(mem, A_SLOT + 0x04u) == 0")
    ck("gm1 frame", "get32(mem, A_SLOT + 0x3Eu) == 0x20EA4u")


def v_gm2():
    # GM2: arrival matches with negative stride, y-first step.
    mem = fresh()
    e = {"slot": A_SLOT, "base": SLOT, "cnt": COUNT}
    S.put32(mem, A_SLOT, 1)
    S.put32(mem, A_SLOT + 0x0C, (10 << 19) & 0xFFFFFFFF)
    S.put32(mem, A_SLOT + 0x10, (20 << 19) & 0xFFFFFFFF)
    S.put32(mem, A_SLOT + 0x2C, A_REC)
    mem[A_REC] = 10
    mem[A_REC + 1] = 20
    mem[A_REC + 2] = 0xFE  # -2: A_TBL2 - 8 == A_REC3
    S.put32(mem, A_SLOT + 0x30, A_TBL2)
    mem[A_REC3] = 10
    mem[A_REC3 + 1] = 30
    S.put16(mem, COUNT, 0)
    acidmove1d1ec(mem, e)
    assert S.u32(mem, A_SLOT + 0x2C) == A_REC3
    assert S.u32(mem, A_SLOT) == 0
    assert S.u32(mem, A_SLOT + 4) == A_V8
    assert S.u32(mem, A_SLOT + 0x3E) == A_FEC4
    print("    /* GM2: negative stride, y-first step */")
    ck("gm2 next", "get32(mem, A_SLOT + 0x2Cu) == A_REC3")
    ck("gm2 still", "get32(mem, A_SLOT) == 0")
    ck("gm2 vel", "get32(mem, A_SLOT + 0x04u) == 0x80000")
    ck("gm2 frame", "get32(mem, A_SLOT + 0x3Eu) == 0x20EC4u")


def v_acidmove():
    v_gm0()
    v_gm1()
    v_gm2()


def acidfree172c2(mem, base):
    """Run $172C2."""
    found = JMISS
    for c in range(Y_N):
        rec = base + c * Y_STRIDE
        if mem[rec + 0x18] == 0:
            found = rec
    return found


def stage_acidfree(mem, statuses):
    for k, st in enumerate(statuses):
        mem[Y_BASE + k * Y_STRIDE + 0x18] = st


def v_x0():
    # X0: all clear, the later entry wins.
    mem = fresh()
    stage_acidfree(mem, (0, 0, 0, 0, 0, 0, 0))
    assert acidfree172c2(mem, Y_BASE) == Y_BASE + 6 * Y_STRIDE
    print("    /* X0: all clear, later wins */")
    ck("x0 last", "run_acidfree() == Y_BASE + 6 * Y_STRIDE")


def v_x1():
    # X1: first clear only.
    mem = fresh()
    stage_acidfree(mem, (0, 1, 2, 3, 4, 5, 6))
    assert acidfree172c2(mem, Y_BASE) == Y_BASE
    print("    /* X1: first clear only */")
    ck("x1 first", "run_acidfree() == Y_BASE")


def v_x2():
    # X2: none clear returns -1.
    mem = fresh()
    stage_acidfree(mem, (1, 2, 3, 4, 5, 6, 7))
    assert acidfree172c2(mem, Y_BASE) == JMISS
    print("    /* X2: none clear */")
    ck("x2 miss", "run_acidfree() == -1")


def v_x3():
    # X3: scattered clears, the last one wins.
    mem = fresh()
    stage_acidfree(mem, (1, 0, 1, 0, 1, 0, 1))
    assert acidfree172c2(mem, Y_BASE) == Y_BASE + 5 * Y_STRIDE
    print("    /* X3: scattered clears, last wins */")
    ck("x3 last", "run_acidfree() == Y_BASE + 5 * Y_STRIDE")


def v_acidfree():
    v_x0()
    v_x1()
    v_x2()
    v_x3()


# The port reaches all three of these absolutely now, so the emitted
# checks name the real cells ($400690 is DISPBLOCK+$26, the address
# every shipped closure's `g690` held) while the model keeps computing
# at its own fixture addresses - MEMSZ here is 0x7000 and cannot hold a
# $40xxxx one. Same values either way; only the spelling differs.
def pack1778e_env():
    return {
        "g690": Z_DISP + 0x10,
        "g692": Z_DISP + 0x12,
        "h97e": Z_H97E,
    }


def v_w0():
    # W0: pack over zeroed ground cells.
    mem = fresh()
    e = pack1778e_env()
    S.put16(mem, Q_SLOT + 0x0C, Q_X0)
    S.put16(mem, Q_SLOT + 0x10, Q_Y0)
    D.spack(mem, Q_SLOT, Q_SLOT + 0x28, e)
    assert S.u32(mem, Q_SLOT + 0x28) == Q_PACK0
    assert S.u16(mem, Z_DISP + 0x10) == Q_X0
    assert S.u16(mem, Z_DISP + 0x12) == Q_Y0
    print("    /* W0: zero-ground pack */")
    ck("w0 pack", "get32(mem, Q_SLOT + 0x28u) == 0x90002Cul")
    ck("w0 pub", "get16(mem, SIS_DISPBLOCK_ADDR + 0x26u) == 0x24")


def v_w1():
    # W1: wrapped hi word.
    mem = fresh()
    e = pack1778e_env()
    S.put16(mem, Q_SLOT + 0x0C, Q_X1)
    S.put16(mem, Q_SLOT + 0x10, Q_Y1)
    D.spack(mem, Q_SLOT, Q_SLOT + 0x28, e)
    assert S.u32(mem, Q_SLOT + 0x28) == Q_PACK1
    assert S.u16(mem, Z_DISP + 0x10) == Q_X1
    print("    /* W1: wrapped hi pack */")
    ck("w1 pack", "get32(mem, Q_SLOT + 0x28u) == 0xFC90FE54ul")
    ck("w1 pub", "get16(mem, SIS_DISPBLOCK_ADDR + 0x26u) == 0x3FC")


def v_w2():
    # W2: ground and height feed the lo word.
    mem = fresh()
    e = pack1778e_env()
    S.put16(mem, Q_SLOT + 0x0C, Q_X0)
    S.put16(mem, Q_SLOT + 0x10, Q_Y0)
    S.put32(mem, Q_SLOT + 0x14, 0x00010000)
    S.put16(mem, Z_H97E, 0x10)
    D.spack(mem, Q_SLOT, Q_SLOT + 0x28, e)
    assert S.u32(mem, Q_SLOT + 0x28) == Q_PACK2
    print("    /* W2: ground-fed pack */")
    ck("w2 pack", "get32(mem, Q_SLOT + 0x28u) == 0x90003Dul")


def v_1778e():
    v_w0()
    v_w1()
    v_w2()


# $17346 acid transition spawner. Fixture addresses match
# tests/test_respawn.c; the terrain cells reuse the h0c
# ground layout, but the height-table cap word is 0, so
# every rcaba pass takes the zero arm and the rebuild
# needs no ROM table values. The ROM tables below are
# live reads off marblemadness ($23D4A level table,
# $23D66 fixed table, $240E6/$2410A/$23FFE position
# chains). No stubs:
# every helper mirrors one ROM routine ($1730C, $172C2,
# $1BB08 fold, $1CC62 via P.ground, $1D1EC, $1778E via
# D.spack, $1B12A type-0x0E arm, $1A80A, $18E6C, $18F46,
# $17346).
H_ACID = 0x2ED0  # seven stride-$42 acid records
H_GSTRIDE = 0x42
H_LVLTAB = 0x2D00  # level table, 8 longs
H_LV0 = 0x2D20  # fixed-arm entries mirroring L5[0:2]
H_LV2 = 0x2D38  # random-arm entries mirroring L2
H_TERM = 0x2D70  # empty entry list
H_T62 = 0x2D78  # fixed tables, 6 longs each
H_T66 = 0x2D90
H_T6A = 0x2DA8
H_T82 = 0x2DB8
H_C0 = 0x2DD0  # H_LV0 entry chains
H_C1 = 0x2DD8
H_CR = 0x2DE0  # random-arm chain
H_RAND = 0x2DE8  # RNG state word
H_LVIDX = 0x2DEA  # level index word
H_PI = 0x2DEC  # height-table pointer target
H_PUB = 0x2E0C  # publish block, g690 at +0x10
H_M12 = 0x2E30  # hitbox m12 table, 8 longs
H_M12R = 0x2E50  # hitbox record
H_BP = 0x2E90  # hitbox base pointer bytes
H_BOX = 0x2E98  # giant box every scan overlaps
H_BTAB = 0x2EA4  # queue index table, 9 longs
H_KIND5 = 5  # one-copy kind
H_COPIES6 = 6  # six-copy kind
H_BANK = 0x0E  # spawn and unqueue bank
H_ID = 7  # staged record id byte
H_VID0 = 0x41  # sweep victim ids, never a spawn id
H_VID1 = 0x42
H_SEED = 0x1234  # staged RNG seed
H_SEED_RAND = 0x48D1  # seed after the single rand(2) draw


def hitbox0e17346(mem, e, rec):
    """Run the $1B12A type-0x0E arm. Other types fall outside
    the acid fixtures and fail loudly. Width and height
    stay zero in this arm, exactly like the ROM."""
    if S.s8(mem, rec) != H_BANK:
        raise AssertionError("unstaged hitbox type")
    idx = S.s8(mem, rec + 1)
    r = S.u32(mem, e["m12"] + idx * 4)
    bp = S.u32(mem, S.u32(mem, r + 0x3A))
    z = -8
    x = S.s8(mem, bp + 4) + S.s16(mem, r + 0x0C)
    y = S.s8(mem, bp + 5) + S.s16(mem, r + 0x10)
    z = z + S.s16(mem, r + 0x14)
    S.put16(mem, rec + 2, x & 0xFFFF)
    S.put16(mem, rec + 4, y & 0xFFFF)
    S.put16(mem, rec + 6, z & 0xFFFF)
    S.put16(mem, rec + 8, x & 0xFFFF)
    S.put16(mem, rec + 10, y & 0xFFFF)
    S.put16(mem, rec + 12, z & 0xFFFF)


def unqueue17346(mem, e, bank, ident):
    """Run $18F46 over the e queue."""
    q = e["q"]
    p = q
    while True:
        qb = S.s8(mem, p)
        if qb == -1 or p >= q + 0x1F:
            return 0
        entry = S.u32(mem, e["t1"] + qb * 4)
        if bank == S.s8(mem, entry) and ident == S.s8(mem, entry + 1):
            break
        p += 1
    mem[entry] = 0
    p1 = p
    p3 = p + 1
    while True:
        if S.s8(mem, p3) == -1 or p3 >= q + 0x1F:
            break
        p1 = p3
        p3 = p1 + 1
    while p < p1:
        mem[p] = mem[p + 1]
        p += 1
    mem[p] = NQTERM
    return 1


def plant17346(mem, e, el, rec, pj):
    """Plant one acid record: the shared random/fixed
    body ($1BB08, $1CC62, $1D1EC, $1778E, $18E6C)."""
    S.put32(mem, rec + 0x2C, pj)
    S.put32(mem, rec + 0x30, pj)
    mem[rec + 0x1B] = mem[el + 6]
    S.put16(mem, rec + 0x34, S.s8(mem, el) & 0xFFFF)
    S.put16(mem, rec + 0x36, S.s8(mem, el + 1) & 0xFFFF)
    px = S.s8(mem, pj)
    py = S.s8(mem, pj + 1)
    S.put32(mem, rec + 0x0C, ((px << 19) & 0xFFFFFFFF))
    S.put32(mem, rec + 0x10, ((py << 19) & 0xFFFFFFFF))
    S.put16(mem, e["g690"], S.u16(mem, rec + 0x0C))
    S.put16(mem, e["g692"], S.u16(mem, rec + 0x10))
    P.pubsplit(mem, e["pub"])
    S.put32(mem, rec + 0x14, P.ground(mem, 1, e["ground"]))
    S.put32(mem, rec + 0x04, 0)
    S.put32(mem, rec, 0)
    mem[rec + 0x18] = 1
    mem[rec + 0x1A] = 0
    S.put32(mem, rec + 0x28, 0)
    e["move"]["slot"] = rec
    acidmove1d1ec(mem, e["move"])
    D.spack(mem, rec, rec + 0x28, e["pack"])
    spawnrec15a12(mem, e, H_BANK, S.s8(mem, rec + 0x19), hitbox0e17346)


def acidsweep17346(mem, e, c1, c2):
    """Run the $17346 stale-holder sweep. Returns the clear
    count so the vectors prove the sweep arm ran."""
    clears = 0
    for k in range(Y_N):
        r = e["rec"] + k * Y_STRIDE
        if mem[r + 0x18] == 0:
            continue
        w34 = S.s16(mem, r + 0x34)
        w36 = S.s16(mem, r + 0x36)
        if (c1 == w34 and c2 < w34) or (c1 == w36 and w36 < c2):
            mem[r + 0x18] = 0
            unqueue17346(mem, e, H_BANK, S.s8(mem, r + 0x19))
            clears += 1
    return clears


def acidplace17346(mem, e, c1, c2):
    """Run $17346. Entries whose window straddles the class
    pair plant through the random or fixed arm; anything
    the free scan refuses ends planting and runs the
    sweep, exactly like the ROM goto."""
    idx = S.u16(mem, e["lvl_idx"])
    el = S.u32(mem, e["lvl_tab"] + idx * 4)
    while S.s8(mem, el) != -1:
        if (
            acidheld1730c(mem, {"rec": el, "base": e["rec"]}) == 0
            and (c2 == S.s8(mem, el) or c2 == S.s8(mem, el + 1))
            and (c1 < S.s8(mem, el) or S.s8(mem, el + 1) < c1)
        ):
            ptr = S.u32(mem, el + 2)
            if ptr == 0:
                st = S.u16(mem, e["rand"])
                slot, st = R.rand13a98(st, 2)
                S.put16(mem, e["rand"], st)
                if slot == 0:
                    tab = e["t62"] if S.s8(mem, el + 6) == H_KIND5 else e["t6a"]
                else:
                    tab = e["t66"] if S.s8(mem, el + 6) == H_KIND5 else e["t82"]
                n = 1 if S.s8(mem, el + 6) == H_KIND5 else H_COPIES6
                for j in range(n):
                    pj = S.u32(mem, tab + j * 4)
                    rec = acidfree172c2(mem, e["rec"])
                    if rec == JMISS:
                        return acidsweep17346(mem, e, c1, c2)
                    plant17346(mem, e, el, rec, pj)
            else:
                rec = acidfree172c2(mem, e["rec"])
                if rec == JMISS:
                    return acidsweep17346(mem, e, c1, c2)
                plant17346(mem, e, el, rec, ptr)
        el += 8
    return acidsweep17346(mem, e, c1, c2)


def genv17346():
    return {
        "g6a2": 0x1AB0,
        "c38": 0x1510,
        "c42": 0x151A,
        "c36": 0x150E,
        "c2c": 0x1504,
        "g6a4": 0x1AC2,
        "g6a6": 0x1AC4,
        "m69e": 0x1AC6,
        "g696": 0x1356,
        "g698": 0x1358,
        "stp1": 0x16AC,
        "stp0": 0x16A0,
        "extb": 0x1400,
        "pib": 0x16C0,
        "e1c28": 0x1500,
        "win": 0x1700,
        "eb3a": 0x1620,
        "ed0a": 0x1600,
        "t65a": 0x1560,
        "ed62": 0x1660,
        "t76e": 0x1680,
        "ed36": 0x1640,
    }


def env17346():
    mem = fresh()
    e = {
        "rec": H_ACID,
        "lvl_tab": H_LVLTAB,
        "lvl_idx": H_LVIDX,
        "rand": H_RAND,
        "t62": H_T62,
        "t66": H_T66,
        "t6a": H_T6A,
        "t82": H_T82,
        "g690": H_PUB + 0x10,
        "g692": H_PUB + 0x12,
        "pub": H_PUB,
        "pack": {"g690": H_PUB + 0x10, "g692": H_PUB + 0x12, "h97e": 0x135A},
        "ground": genv17346(),
        "move": {"slot": 0, "base": 0x0800, "cnt": 0x1A40},
        "scratch": 0x2600,
        "m12": H_M12,
        "q": 0x2420,
        "qend": 0x243C,
        "spawn": 0x2480,
        "send": 0x2580,
        "btab": H_BTAB,
        "t1": 0x1320,
    }
    return mem, e


def base17346(mem, e):
    for k in range(8):
        S.put32(mem, H_LVLTAB + k * 4, H_TERM)
    mem[H_TERM] = 0xFF
    S.put32(mem, H_LVLTAB + 2 * 4, H_LV2)
    S.put32(mem, H_LVLTAB + 5 * 4, H_LV0)
    S.put16(mem, H_LVIDX, 0)
    S.put16(mem, H_RAND, H_SEED)
    for k in range(7):
        r = H_ACID + k * H_GSTRIDE
        mem[r + 0x19] = H_ID
    for k in range(0x20):
        mem[0x1300 + k] = NQTERM
    for k in range(0x1C):
        mem[0x2420 + k] = NQTERM
    S.put16(mem, 0x1356, 0)
    S.put16(mem, 0x1358, 0)
    S.put16(mem, 0x135A, 0x40)
    S.put16(mem, 0x1620, 0x0020)
    mem[0x1600 + 0x15] = 2
    mem[0x1600 + 0x41] = 0
    S.put32(mem, 0x1700, 0)
    S.put16(mem, 0x1560, 0)
    S.put32(mem, 0x16C0, H_PI)
    S.put16(mem, H_PI + 0x18, 0)
    S.put16(mem, 0x1AB0, 0)
    S.put16(mem, 0x1510, 0x0010)
    S.put16(mem, 0x151A, 0x0004)
    S.put16(mem, 0x150E, 0x0020)
    S.put16(mem, 0x1AC6, 0x0002)
    S.put16(mem, 0x1AC6 + 2, 0x0003)
    for k in range(8):
        S.put32(mem, H_M12 + k * 4, H_M12R)
    S.put16(mem, H_M12R + 0x0C, 0x0010)
    S.put16(mem, H_M12R + 0x10, 0x0020)
    S.put16(mem, H_M12R + 0x14, 0x0030)
    S.put32(mem, H_M12R + 0x3A, H_BP)
    S.put32(mem, H_BP, H_BP)
    mem[H_BP + 4] = 2
    mem[H_BP + 5] = 3
    mem[H_BP + 6] = 4
    mem[H_BP + 7] = 5
    for k in range(9):
        S.put32(mem, H_BTAB + k * 4, H_BOX)
    S.put16(mem, H_BOX, 0xFC18)
    S.put16(mem, H_BOX + 2, 0xFC18)
    S.put16(mem, H_BOX + 4, 0xFC18)
    S.put16(mem, H_BOX + 6, 0x03E8)
    S.put16(mem, H_BOX + 8, 0x03E8)
    S.put16(mem, H_BOX + 10, 0x03E8)
    S.put16(mem, 0x1A40, 0)
    return e


def stage17346fixed(mem, e):
    put_foe_entry(mem, H_LV0, 0, 0x19, H_C0, 3)
    put_foe_entry(mem, H_LV0 + 8, 0, 0x19, H_C1, 3)
    mem[H_C0] = 0x30
    mem[H_C0 + 1] = 0x28
    mem[H_C0 + 2] = 1
    mem[H_C0 + 3] = 0
    mem[H_C0 + 4] = 0x2F
    mem[H_C0 + 5] = 0x27
    mem[H_C0 + 6] = 2
    mem[H_C0 + 7] = 0
    mem[H_C1] = 0x32
    mem[H_C1 + 1] = 0x2B
    mem[H_C1 + 2] = 1
    mem[H_C1 + 3] = 0
    mem[H_C1 + 4] = 0x33
    mem[H_C1 + 5] = 0x2A
    mem[H_C1 + 6] = 2
    mem[H_C1 + 7] = 0
    S.put16(mem, H_LVIDX, 5)
    r0 = H_ACID
    mem[r0 + 0x18] = 1
    S.put16(mem, r0 + 0x34, 0x1A)
    mem[r0 + 0x19] = H_VID0
    S.put32(mem, r0 + 0x30, 0x00FF0000)
    r1 = H_ACID + H_GSTRIDE
    mem[r1 + 0x18] = 1
    S.put16(mem, r1 + 0x34, 0x05)
    S.put16(mem, r1 + 0x36, 0x20)
    mem[r1 + 0x19] = H_VID1
    S.put32(mem, r1 + 0x30, 0x00FF0000)


def stage17346random(mem, e):
    put_foe_entry(mem, H_LV2, 0x0E, 0x24, 0, H_KIND5)
    for j in range(1, 6):
        put_foe_entry(mem, H_LV2 + j * 8, 0x11, 0x2A, 0, H_COPIES6)
    S.put32(mem, H_T66, H_CR)
    S.put32(mem, H_T62, H_CR)
    mem[H_CR] = 0x3D
    mem[H_CR + 1] = 0x3B
    mem[H_CR + 2] = 1
    mem[H_CR + 3] = 0
    mem[H_CR + 4] = 0x3B
    mem[H_CR + 5] = 0x3B
    mem[H_CR + 6] = 2
    mem[H_CR + 7] = 0
    S.put16(mem, H_LVIDX, 2)
    r0 = H_ACID
    mem[r0 + 0x18] = 1
    S.put16(mem, r0 + 0x34, 0x25)
    mem[r0 + 0x19] = H_VID0
    S.put32(mem, r0 + 0x30, 0x00FF0000)
    r1 = H_ACID + H_GSTRIDE
    mem[r1 + 0x18] = 1
    S.put16(mem, r1 + 0x34, 0x20)
    mem[r1 + 0x19] = H_VID1
    S.put32(mem, r1 + 0x30, 0x00FF0000)


def vec17346(tag, mem, e, c1, c2):
    clears = acidplace17346(mem, e, c1, c2)
    assert clears == 1
    print(f"    /* {tag}: {clears} sweep clear */")
    for k in range(7):
        r = H_ACID + k * H_GSTRIDE
        ck(
            f"{tag} live{k}",
            f"mem[H_ACID + {k}u * H_GSTRIDE + 0x18u] == {mem[r + 0x18]}",
        )
        ck(
            f"{tag} kind{k}",
            f"mem[H_ACID + {k}u * H_GSTRIDE + 0x1Bu] == {mem[r + 0x1B]}",
        )
        ck(
            f"{tag} x{k}",
            f"get16(mem, H_ACID + {k}u * H_GSTRIDE + 0x0Cu) == {S.u16(mem, r + 0x0C):#06x}",
        )
        ck(
            f"{tag} y{k}",
            f"get16(mem, H_ACID + {k}u * H_GSTRIDE + 0x10u) == {S.u16(mem, r + 0x10):#06x}",
        )
        ck(
            f"{tag} v0_{k}",
            f"get32(mem, H_ACID + {k}u * H_GSTRIDE) == {S.u32(mem, r):#010x}",
        )
        ck(
            f"{tag} v1_{k}",
            f"get32(mem, H_ACID + {k}u * H_GSTRIDE + 4u) == {S.u32(mem, r + 4):#010x}",
        )
        ck(
            f"{tag} gnd{k}",
            f"get32(mem, H_ACID + {k}u * H_GSTRIDE + 0x14u) == {S.u32(mem, r + 0x14):#010x}",
        )
        ck(
            f"{tag} pk{k}",
            f"get32(mem, H_ACID + {k}u * H_GSTRIDE + 0x28u) == {S.u32(mem, r + 0x28):#010x}",
        )
        ck(
            f"{tag} m{k}",
            f"mem[H_ACID + {k}u * H_GSTRIDE + 0x24u] == {mem[r + 0x24]} && mem[H_ACID + {k}u * H_GSTRIDE + 0x25u] == {mem[r + 0x25]}",
        )
        ck(
            f"{tag} fr{k}",
            f"get32(mem, H_ACID + {k}u * H_GSTRIDE + 0x3Eu) == {S.u32(mem, r + 0x3E):#010x} && get32(mem, H_ACID + {k}u * H_GSTRIDE + 0x3Au) == {S.u32(mem, r + 0x3A):#010x}",
        )
        ck(
            f"{tag} bd{k}",
            f"get16(mem, H_ACID + {k}u * H_GSTRIDE + 0x34u) == {S.u16(mem, r + 0x34):#06x} && get16(mem, H_ACID + {k}u * H_GSTRIDE + 0x36u) == {S.u16(mem, r + 0x36):#06x}",
        )
        ck(
            f"{tag} id{k}",
            f"mem[H_ACID + {k}u * H_GSTRIDE + 0x19u] == {mem[r + 0x19]}",
        )
        ck(
            f"{tag} t{k}",
            f"get32(mem, H_ACID + {k}u * H_GSTRIDE + 0x2Cu) == {S.u32(mem, r + 0x2C):#010x} && get32(mem, H_ACID + {k}u * H_GSTRIDE + 0x30u) == {S.u32(mem, r + 0x30):#010x}",
        )
    ck(
        f"{tag} g690",
        f"get16(mem, H_PUB + 0x10u) == {S.u16(mem, H_PUB + 0x10):#06x} && get16(mem, H_PUB + 0x12u) == {S.u16(mem, H_PUB + 0x12):#06x}",
    )
    ck(
        f"{tag} fold",
        f"get16(mem, H_PUB + 0x16u) == {S.u16(mem, H_PUB + 0x16):#06x} && get16(mem, H_PUB + 0x18u) == {S.u16(mem, H_PUB + 0x18):#06x} && get16(mem, H_PUB + 0x1Eu) == {S.u16(mem, H_PUB + 0x1E):#06x} && get16(mem, H_PUB + 0x20u) == {S.u16(mem, H_PUB + 0x20):#06x} && get16(mem, H_PUB + 0x22u) == {S.u16(mem, H_PUB + 0x22):#06x}",
    )
    return S.u16(mem, e["rand"])


def v_gh0():
    # GH0: two fixed spawns plus one sweep clear.
    mem, e = env17346()
    base17346(mem, e)
    stage17346fixed(mem, e)
    st = vec17346("gh0", mem, e, 0x1A, 0)
    assert st == H_SEED
    ck("gh0 seed", "get16(mem, H_RAND) == 0x1234u")
    ck("gh0 sp0", "mem[A_SPAWN] == 0x0E && mem[A_SPAWN + 1u] == 7")
    ck("gh0 sp1", "mem[A_SPAWN + 0x0Eu] == 0x0E && mem[A_SPAWN + 0x0Eu + 1u] == 7")
    ck(
        "gh0 queue",
        f"mem[A_QTAB] == {mem[0x2420]} && mem[A_QTAB + 1u] == {mem[0x2421]}",
    )
    ck("gh0 out", "get16(mem, E1C28) == 0 && get16(mem, E1C28 + 0x10u) == 0")


def v_gh1():
    # GH1: one random spawn plus one sweep clear.
    mem, e = env17346()
    base17346(mem, e)
    stage17346random(mem, e)
    st = vec17346("gh1", mem, e, 0x25, 0x24)
    assert st == H_SEED_RAND
    ck("gh1 seed", "get16(mem, H_RAND) == 0x48D1u")
    ck("gh1 sp0", "mem[A_SPAWN] == 0x0E && mem[A_SPAWN + 1u] == 7")
    ck("gh1 sp1", "mem[A_SPAWN + 0x0Eu] == 0 && mem[A_SPAWN + 0x0Eu + 1u] == 0")
    ck(
        "gh1 queue",
        f"mem[A_QTAB] == {mem[0x2420]} && mem[A_QTAB + 1u] == {mem[0x2421]}",
    )
    ck("gh1 out", "get16(mem, E1C28) == 0 && get16(mem, E1C28 + 0x10u) == 0")


def v_17346():
    v_gh0()
    v_gh1()


def qpush26b66(mem, e, v):
    """Run $26B66. The cap clamps, never wraps."""
    cur = S.u32(mem, e["qc"])
    mem[cur] = v & 0xFF
    cur = min(cur + 1, e["cap"])
    S.put32(mem, e["qc"], cur)


def qcy_env(c1, c2, level):
    """Build the $144E4 sub-envs for a derived class
    pair and level. Every arm reads the same pair; the
    transplant, acid, and seeder draws share one seed
    cell. Acid tables and $18FFA fixtures live in the
    grown Q_ block; everything else reuses the per-arm
    fixtures above. Transplant's own seed cell stays
    staged but unread."""
    marb = marbplace_env(c1, c2)
    marb["lvl_idx"] = Q_LVL
    foe = foeplace_env(c1, c2)
    foe["lvl_idx"] = Q_LVL
    acid = {
        "rec": Y_BASE,
        "lvl_tab": Q_GTAB,
        "lvl_idx": Q_LVL,
        "rand": Q_GRAND,
        "t62": Q_GTERM,
        "t66": Q_GTERM,
        "t6a": Q_GTERM,
        "t82": Q_GTERM,
        "g690": Z_DISP + 0x10,
        "g692": Z_DISP + 0x12,
        "pub": Z_DISP,
        "ground": foe["rsp"],
        "move": {"slot": Y_BASE, "base": Q_18T0, "cnt": Q_LVL},
        "pack": {"g690": Z_DISP + 0x10, "g692": Z_DISP + 0x12, "h97e": Z_H97E},
        "spawn": dict(foe["spawn"]),
        "q": Q_GQ,
        "t1": Q_GT1,
    }
    drive = transplant_env(level, c1, c2)
    drive["rand"] = Q_GRAND
    seed = {
        "rec": Q_18R,
        "rand": Q_GRAND,
        "t0": Q_18T0,
        "t1": Q_18T1,
        "t2": Q_18T2,
        "g690": Z_DISP + 0x10,
        "g692": Z_DISP + 0x12,
        "h97e": Z_H97E,
        "scratch": Q_SCRATCH,
        "m14": Q_18M,
        "q": Q_Q,
        "qend": Q_QEND,
        "btab": Q_18BT,
        "spawn": Q_SPAWN,
        "send": Q_SEND,
    }
    return {
        "marb": marb,
        "foe": foe,
        "acid": acid,
        "drive": drive,
        "seed": seed,
        "clear": recclr_env(),
        "push": {"qc": Q_QPUSH, "cap": Q_QPUSHQ + 7},
        "ptr474": Q_PTR474,
        "lvl": Q_LVL,
        "flag": Q_FLAG,
    }


def qcy_pair(mem, p1, p2):
    """Derive the $144E4 class bytes from the two shorts
    and the staged $400474 word."""
    w = S.s16(mem, S.u32(mem, Q_PTR474) + 0x10)
    return s8v(((p1 - w) >> 4) & 0xFF), s8v(((p2 - w) >> 4) & 0xFF)


def base144e4(mem):
    """Stage the $144E4 shared cells: pointer holder and
    table, level word, flag byte, qpush queue, acid
    tables, and the full $18FFA fixture block."""
    S.put32(mem, Q_PTR474, Q_PIB)
    S.put16(mem, Q_PIB + 0x18, 0)
    S.put16(mem, Q_LVL, 0)
    S.put16(mem, Q_PIB + 0x10, 0)
    mem[Q_FLAG] = 0
    mem[Q_GQ] = 0xFF
    S.put32(mem, Q_GT1, 0)
    S.put32(mem, Q_QPUSH, Q_QPUSHQ)
    for k in range(8):
        mem[Q_QPUSHQ + k] = 0xFF
    for k in range(8):
        S.put32(mem, Q_GTAB + k * 4, Q_GTERM)
    mem[Q_GTERM] = 0xFF
    S.put16(mem, Q_GRAND, Q_SEED)
    for k in range(Q_18N):
        r = Q_18R + k * Q_18STRIDE
        mem[r + 0x19] = Q_ID
    for k, w in enumerate(D.GRID18):
        S.put16(mem, Q_18T0 + k * 2, w)
    for k, w in enumerate(D.T118):
        S.put16(mem, Q_18T1 + k * 2, w)
    for k, w in enumerate(D.T218):
        S.put16(mem, Q_18T2 + k * 2, w)
    for k in range(9):
        S.put32(mem, Q_18M + k * 4, Q_18H)
    S.put16(mem, Q_18H + 0x0C, 0x0010)
    S.put16(mem, Q_18H + 0x10, 0x0020)
    S.put16(mem, Q_18H + 0x14, 0x0030)
    S.put32(mem, Q_18H + 0x3A, Q_18BP)
    S.put32(mem, Q_18BP, Q_18BP)
    mem[Q_18BP + 4] = 2
    mem[Q_18BP + 5] = 3
    mem[Q_18BP + 6] = 4
    mem[Q_18BP + 7] = 5
    for k in range(9):
        S.put32(mem, Q_18BT + k * 4, Q_18BOX)
    S.put16(mem, Q_18BOX, 0xFC18)
    S.put16(mem, Q_18BOX + 2, 0xFC18)
    S.put16(mem, Q_18BOX + 4, 0xFC18)
    S.put16(mem, Q_18BOX + 6, 0x03E8)
    S.put16(mem, Q_18BOX + 8, 0x03E8)
    S.put16(mem, Q_18BOX + 10, 0x03E8)
    for k in range(0x10):
        mem[Q_Q + k] = 0xFF
    for k in range(0xE0):
        mem[Q_SPAWN + k] = 0


def qcy144e4(mem, e, p1, p2):
    """Run $144E4. Returns the class pair so the vectors
    can assert the derivation."""
    c1, c2 = qcy_pair(mem, p1, p2)
    if c1 == c2:
        return c1, c2
    marbplace15a12(mem, e["marb"])
    foeplace14c46(mem, e["foe"])
    acidplace17346(mem, e["acid"], c1, c2)
    transplant12dfa(mem, e["drive"])
    lvl = S.u16(mem, e["lvl"])
    if lvl == QC_LVL3:
        if c1 < QPUSH_HI and QPUSH_LO < c2:
            qpush26b66(mem, e["push"], QPUSH9)
        if QPUSH_LO < c1 and c2 < QPUSH_HI:
            qpush26b66(mem, e["push"], QPUSH8)
    if lvl == QC_LVL4:
        if (c1 < QSEED_LO or QSEED_HI < c1) and QSEED_LO2 < c2 < QSEED_HI2:
            D.seed18ffa(mem, e["seed"])
        if (QSEED_LO2 < c1 < QSEED_HI2) and (c2 < QSEED_LO or QSEED_HI < c2):
            recclr190ee(mem, e["clear"])
        if (c1 < QFLAG_LO or QFLAG_HI < c1) and QFLAG_LO2 < c2 < QFLAG_HI2:
            mem[e["flag"]] = 1
        if (QFLAG_LO2 < c1 < QFLAG_HI2) and (c2 < QFLAG_LO or QFLAG_HI < c2):
            mem[e["flag"]] = 0
    return c1, c2


def put_drive_entry(mem, e, b0, b1, ptr):
    mem[e] = b0 & 0xFF
    mem[e + 1] = b1 & 0xFF
    S.put32(mem, e + 2, ptr)
    mem[e + 6] = 0xFF


def stage_drive_ctl(mem):
    S.put32(mem, Q_REQ, 0x999)
    mem[Q_CNT] = 5
    mem[NQ] = 0
    mem[NQ + 1] = 0xFF
    S.put32(mem, NT1, NENTRY)
    mem[NENTRY] = 6
    mem[NENTRY + 1] = 0


def live_drive_victim(mem, w52, w54):
    mem[HBASE + 3 * HSTRIDE + 0x18] = 1
    S.put16(mem, HBASE + 3 * HSTRIDE + 0x52, w52)
    S.put16(mem, HBASE + 3 * HSTRIDE + 0x54, w54)
    mem[HBASE + 3 * HSTRIDE + 0x1E] = 0
    mem[HBASE + 3 * HSTRIDE + 0x19] = 0
    mem[HBASE + 3 * HSTRIDE + 0x1F] = 6


def stage_qc0(mem):
    # Q0 staging: level 3 with a straddling marble entry,
    # sweep victims in every record file, and a drive
    # entry with a sweep victim.
    S.put16(mem, Q_LVL, QC_LVL3)
    stage_place_common(mem)
    S.put32(mem, P_LVL + QC_LVL3 * 4, Q_MLV)
    put_place_entry(mem, Q_MLV, QE_B0A, QE_B1A, P_PTR, P_B6)
    mem[P_PTR] = P_PX
    mem[P_PTR + 1] = P_PY
    stage_marb(mem, (1, 0))
    S.put16(mem, V_BASE + 0x76, QC_P0[0])
    S.put16(mem, V_BASE + 0x78, QC_P0[0])
    mem[V_BASE + 0x19] = 5
    mem[V_BASE + V_STRIDE + 0x19] = 1
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0
    mem[P_KQ + 1] = 0xFF
    S.put32(mem, P_KT1, P_KE)
    mem[P_KE] = 2
    mem[P_KE + 1] = 5
    stage_foeplace_common(mem)
    S.put32(mem, Z_LVL + QC_LVL3 * 4, Q_GTERM)
    stage_foe(mem, (1, 0, 0, 0))
    S.put16(mem, J_BASE + 0x52, QC_P0[0])
    S.put16(mem, J_BASE + 0x54, QC_P0[0])
    mem[J_BASE + 0x19] = 6
    mem[Z_KQ] = 0
    mem[Z_KQ + 1] = 0xFF
    S.put32(mem, Z_KT1, Z_KE)
    mem[Z_KE] = 4
    mem[Z_KE + 1] = 6
    mem[Y_BASE + 0x18] = 1
    S.put16(mem, Y_BASE + 0x34, QC_P0[0])
    S.put16(mem, Y_BASE + 0x36, QC_P0[0])
    mem[Y_BASE + 0x19] = Q_ID
    mem[Q_GQ] = 0
    mem[Q_GQ + 1] = 0xFF
    S.put32(mem, Q_GT1, Q_GE)
    mem[Q_GE] = Q_BANK
    mem[Q_GE + 1] = Q_ID
    stage_transplant(mem)
    S.put32(mem, D_LVL + QC_LVL3 * 4, Q_DLV)
    put_drive_entry(mem, Q_DLV, QE_B0A, QE_B1A, QE_DRV)
    stage_drive_ctl(mem)
    live_drive_victim(mem, QC_P0[0], QC_P0[0])


def check_qc0(mem):
    # Q0 checks: marble plants slot 1 and sweeps slot 0,
    # foe and acid sweeps hit, drive plants and sweeps,
    # push 8 lands.
    s = V_BASE + V_STRIDE
    assert S.u32(mem, s + 0x6E) == P_PTR
    assert S.u32(mem, s + 0x72) == P_PTR
    assert mem[s + 0x1B] == P_B6
    assert S.u16(mem, s + 0x76) == QE_B0A
    assert S.u16(mem, s + 0x78) == QE_B1A
    assert S.u32(mem, s + 0x0C) == P_X0
    assert S.u32(mem, s + 0x10) == P_Y0
    assert mem[s + 0x18] == 1
    assert mem[s + 0x1A] == P_MODE
    assert mem[V_BASE + 0x18] == 0
    assert mem[P_KE] == 0
    assert mem[P_KQ] == NQTERM
    assert mem[P_SSP] == P_SPAWN_A
    assert mem[P_SSP + 1] == 1
    assert mem[P_SQ] == 0
    assert mem[J_BASE + 0x18] == 0
    assert mem[Z_KE] == 0
    assert mem[Z_KQ] == NQTERM
    assert mem[Y_BASE + 0x18] == 0
    assert mem[Q_GE] == 0
    assert mem[Q_GQ] == NQTERM
    assert S.u32(mem, D_REC + 0x3A) == QE_DRV
    assert S.u16(mem, D_REC + 0x52) == QE_B0A
    assert S.u16(mem, D_REC + 0x54) == QE_B1A
    assert mem[D_REC + 0x1A] == QMODE
    assert mem[D_REC + 0x18] == 1
    assert mem[HBASE + 3 * HSTRIDE + 0x18] == 0
    assert mem[Q_CNT] == QTICKED
    assert mem[NQ] == NQTERM
    assert mem[Q_QPUSHQ] == QPUSH8
    assert S.u32(mem, Q_QPUSH) == Q_QPUSHQ + 1
    assert mem[Q_QPUSHQ + 1] == NQTERM
    assert mem[Q_FLAG] == 0
    assert mem[Q_18R + 0x18] == 0
    assert S.u16(mem, Q_GRAND) == Q_SEED
    emit_qc0()


def emit_qc0():
    # Q0 check lines for the host test.
    print("    /* Q0: plant, four sweeps, push 8 */")
    ck("q0 hold", "get32(mem, V_BASE + V_STRIDE + 0x6Eu) == P_PTR")
    ck("q0 class", "get16(mem, V_BASE + V_STRIDE + 0x76u) == 0x23")
    ck("q0 pos", "get32(mem, V_BASE + V_STRIDE + 0x0Cu) == 0x240000ul")
    ck("q0 live", "mem[V_BASE + V_STRIDE + 0x18u] == 1")
    ck("q0 swept", "mem[V_BASE + 0x18] == 0")
    ck("q0 kentry", "mem[P_KE] == 0")
    ck("q0 kqueue", "mem[P_KQ] == 0xFF")
    ck("q0 spawn", "mem[P_SSP] == 2")
    ck("q0 slot", "mem[P_SSP + 1u] == 1")
    ck("q0 foe", "mem[J_BASE + 0x18] == 0")
    ck("q0 fentry", "mem[Z_KE] == 0")
    ck("q0 acid", "mem[Y_BASE + 0x18] == 0")
    ck("q0 gentry", "mem[Q_GE] == 0")
    ck("q0 drive", "get32(mem, D_REC + 0x3Au) == 0x1E000u")
    ck("q0 dswept", "mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0")
    ck("q0 push", "mem[Q_QPUSHQ] == 8")
    ck("q0 cursor", "get32(mem, Q_QPUSH) == Q_QPUSHQ + 1u")
    ck("q0 flag", "mem[Q_FLAG] == 0")
    ck("q0 seed", "get16(mem, Q_GRAND) == 0x1234u")


def v_qc0():
    # Q0: level 3, pair (0x29, 0x23).
    mem = fresh()
    e = qcy_env(*QC_P0, QC_LVL3)
    base144e4(mem)
    stage_qc0(mem)
    c1, c2 = qcy144e4(mem, e, 0x290, 0x230)
    assert (c1, c2) == QC_P0
    check_qc0(mem)


def stage_qc1(mem):
    # Q1 staging: level 3 with a straddling marble entry
    # past a sweep miss, a hitting foe sweep, a missing
    # acid sweep, and a missing drive sweep.
    S.put16(mem, Q_LVL, QC_LVL3)
    stage_place_common(mem)
    S.put32(mem, P_LVL + QC_LVL3 * 4, Q_MLV)
    put_place_entry(mem, Q_MLV, QE_B29, QE_B1A, P_PTR, P_B6)
    mem[P_PTR] = P_PX
    mem[P_PTR + 1] = P_PY
    stage_marb(mem, (1, 0))
    S.put16(mem, V_BASE + 0x76, QC_W10)
    S.put16(mem, V_BASE + 0x78, QC_W10)
    mem[V_BASE + 0x19] = 5
    mem[V_BASE + V_STRIDE + 0x19] = 1
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    stage_foeplace_common(mem)
    S.put32(mem, Z_LVL + QC_LVL3 * 4, Q_GTERM)
    stage_foe(mem, (1, 0, 0, 0))
    S.put16(mem, J_BASE + 0x52, QC_W77)
    S.put16(mem, J_BASE + 0x54, 0)
    mem[J_BASE + 0x19] = 6
    mem[Z_KQ] = 0
    mem[Z_KQ + 1] = 0xFF
    S.put32(mem, Z_KT1, Z_KE)
    mem[Z_KE] = 4
    mem[Z_KE + 1] = 6
    mem[Y_BASE + 0x18] = 1
    S.put16(mem, Y_BASE + 0x34, QE_B29)
    S.put16(mem, Y_BASE + 0x36, QE_B29)
    mem[Y_BASE + 0x19] = Q_ID
    stage_transplant(mem)
    S.put32(mem, D_LVL + QC_LVL3 * 4, Q_DLV)
    put_drive_entry(mem, Q_DLV, QE_B29, QE_B05, QE_DRV)
    stage_drive_ctl(mem)
    live_drive_victim(mem, QC_W77, QC_W78)


def check_qc1(mem):
    # Q1 checks: marble plants slot 1 past a sweep miss,
    # the foe sweep hits around acid and drive misses,
    # push 9 lands.
    s = V_BASE + V_STRIDE
    assert S.u32(mem, s + 0x6E) == P_PTR
    assert S.u16(mem, s + 0x76) == QE_B29
    assert S.u16(mem, s + 0x78) == QE_B1A
    assert mem[s + 0x18] == 1
    assert mem[V_BASE + 0x18] == 1
    assert mem[P_SSP] == P_SPAWN_A
    assert mem[P_SSP + 1] == 1
    assert mem[P_SQ] == 0
    assert mem[J_BASE + 0x18] == 0
    assert mem[Z_KE] == 0
    assert mem[Z_KQ] == NQTERM
    assert mem[Y_BASE + 0x18] == 1
    assert mem[Q_GQ] == NQTERM
    assert S.u32(mem, D_REC + 0x3A) == QE_DRV
    assert S.u16(mem, D_REC + 0x52) == QE_B29
    assert S.u16(mem, D_REC + 0x54) == QE_B05
    assert mem[D_REC + 0x18] == 1
    assert mem[HBASE + 3 * HSTRIDE + 0x18] == 1
    assert mem[Q_CNT] == QC_CNT5
    assert mem[NQ] == 0
    assert mem[NQ + 1] == NQTERM
    assert mem[Q_QPUSHQ] == QPUSH9
    assert S.u32(mem, Q_QPUSH) == Q_QPUSHQ + 1
    assert mem[Q_QPUSHQ + 1] == NQTERM
    assert mem[Q_FLAG] == 0
    assert S.u16(mem, Q_GRAND) == Q_SEED
    print("    /* Q1: plant, mixed sweeps, push 9 */")
    ck("q1 class", "get16(mem, V_BASE + V_STRIDE + 0x76u) == 0x29")
    ck("q1 live", "mem[V_BASE + V_STRIDE + 0x18u] == 1")
    ck("q1 miss", "mem[V_BASE + 0x18] == 1")
    ck("q1 spawn", "mem[P_SSP] == 2")
    ck("q1 slot", "mem[P_SSP + 1u] == 1")
    ck("q1 foe", "mem[J_BASE + 0x18] == 0")
    ck("q1 fentry", "mem[Z_KE] == 0")
    ck("q1 acid", "mem[Y_BASE + 0x18] == 1")
    ck("q1 gqueue", "mem[Q_GQ] == 0xFF")
    ck("q1 drive", "get32(mem, D_REC + 0x3Au) == 0x1E000u")
    ck("q1 dmiss", "mem[H_BASE + 3u * H_STRIDE + 0x18u] == 1")
    ck("q1 push", "mem[Q_QPUSHQ] == 9")
    ck("q1 cursor", "get32(mem, Q_QPUSH) == Q_QPUSHQ + 1u")


def v_qc1():
    # Q1: level 3, pair (0, 0x29).
    mem = fresh()
    e = qcy_env(*QC_P1, QC_LVL3)
    base144e4(mem)
    stage_qc1(mem)
    c1, c2 = qcy144e4(mem, e, 0, 0x290)
    assert (c1, c2) == QC_P1
    check_qc1(mem)


def stage_qc2(mem):
    # Q2 staging: level 4 with a straddling drive entry
    # and sweep victim, the flag staged set, everything
    # else dead and empty.
    S.put16(mem, Q_LVL, QC_LVL4)
    mem[Q_FLAG] = 1
    stage_place_common(mem)
    S.put32(mem, P_LVL + QC_LVL4 * 4, Q_GTERM)
    stage_marb(mem, (0, 0))
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    stage_foeplace_common(mem)
    S.put32(mem, Z_LVL + QC_LVL4 * 4, Q_GTERM)
    stage_foe(mem, (0, 0, 0, 0))
    stage_transplant(mem)
    S.put32(mem, D_LVL + QC_LVL4 * 4, Q_DLV)
    put_drive_entry(mem, Q_DLV, QE_B33, QE_B05, QE_DRV)
    stage_drive_ctl(mem)
    live_drive_victim(mem, QC_P2[0], QC_P2[0])


def check_qc2(mem):
    # Q2 checks: drive plants and sweeps, the seeder
    # seeds all nine records, the staged flag clears.
    assert S.u32(mem, D_REC + 0x3A) == QE_DRV
    assert S.u16(mem, D_REC + 0x52) == QE_B33
    assert S.u16(mem, D_REC + 0x54) == QE_B05
    assert mem[D_REC + 0x18] == 1
    assert mem[HBASE + 3 * HSTRIDE + 0x18] == 0
    assert mem[Q_CNT] == QTICKED
    for k in range(9):
        r = Q_18R + k * Q_18STRIDE
        assert mem[r + 0x18] == 1
        assert mem[r + 0x25] == D.KINDS18[k]
        assert mem[r + 0x1A] == 0
        assert mem[r + 0x1B] == 0
        assert S.u32(mem, r + 0x14) == QE_FIXED
        assert mem[r + 0x19] == Q_ID
        assert S.u32(mem, r + 0x08) == 0
    assert S.u16(mem, Q_GRAND) != Q_SEED
    xs = [S.u16(mem, Q_18R + k * Q_18STRIDE + 0x0C) for k in range(Q_18N)]
    assert len(set(xs)) == Q_18N
    assert mem[Q_FLAG] == 0
    assert S.u32(mem, Q_QPUSH) == Q_QPUSHQ
    assert mem[Q_QPUSHQ] == NQTERM
    print("    /* Q2: seed, drive plant, flag clear */")
    ck("q2 drive", "get32(mem, D_REC + 0x3Au) == 0x1E000u")
    ck("q2 dswept", "mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0")
    ck("q2 kind0", "mem[Q_18R + 0x25u] == 7")
    ck("q2 kind3", "mem[Q_18R + 3u * Q_18STRIDE + 0x25u] == 8")
    ck("q2 kind6", "mem[Q_18R + 6u * Q_18STRIDE + 0x25u] == 9")
    ck("q2 live", "mem[Q_18R + 0x18u] == 1")
    ck("q2 mode", "mem[Q_18R + 0x1Au] == 0")
    ck("q2 fixed", "get32(mem, Q_18R + 0x14u) == 0x3F6E0000ul")
    ck("q2 id", "mem[Q_18R + 0x19u] == 7")
    ck("q2 rand", "get16(mem, Q_GRAND) != 0x1234u")
    ck("q2 flag", "mem[Q_FLAG] == 0")
    ck("q2 push", "mem[Q_QPUSHQ] == 0xFF")
    print("    /* Q2 seed values, hardcode into the test */")
    print("    rand", hex(S.u16(mem, Q_GRAND)))
    for k in range(9):
        r = Q_18R + k * Q_18STRIDE
        print(
            "   ",
            k,
            hex(S.u16(mem, r + 0x0C)),
            hex(S.u16(mem, r + 0x10)),
            hex(S.u32(mem, r)),
            hex(S.u32(mem, r + 4)),
            hex(S.u32(mem, r + 0x1C)),
            hex(S.u32(mem, r + 0x20)),
            hex(mem[r + 0x26]),
            hex(mem[Q_SPAWN + k * 0x0E]),
            hex(mem[Q_SPAWN + k * 0x0E + 1]),
        )
    print("    queue", hex(mem[Q_Q]), hex(mem[Q_Q + 1]))


def v_qc2():
    # Q2: level 4, pair (0x10, 0x33).
    mem = fresh()
    e = qcy_env(*QC_P2, QC_LVL4)
    base144e4(mem)
    stage_qc2(mem)
    c1, c2 = qcy144e4(mem, e, 0x100, 0x330)
    assert (c1, c2) == QC_P2
    check_qc2(mem)


def stage_qc3(mem):
    # Q3 staging: level 4 with a straddling drive entry
    # and sweep victim plus nine live records for the
    # clearer, everything else dead and empty.
    S.put16(mem, Q_LVL, QC_LVL4)
    stage_place_common(mem)
    S.put32(mem, P_LVL + QC_LVL4 * 4, Q_GTERM)
    stage_marb(mem, (0, 0))
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    stage_foeplace_common(mem)
    S.put32(mem, Z_LVL + QC_LVL4 * 4, Q_GTERM)
    stage_foe(mem, (0, 0, 0, 0))
    stage_transplant(mem)
    S.put32(mem, D_LVL + QC_LVL4 * 4, Q_DLV)
    put_drive_entry(mem, Q_DLV, QE_B14, QE_B30, QE_DRV)
    stage_drive_ctl(mem)
    live_drive_victim(mem, QC_P3[0], QC_P3[0])
    stage_recclr(mem, True)


def check_qc3(mem):
    # Q3 checks: drive plants and sweeps, the clearer
    # clears all nine records, the staged flag sets.
    assert S.u32(mem, D_REC + 0x3A) == QE_DRV
    assert S.u16(mem, D_REC + 0x52) == QE_B14
    assert S.u16(mem, D_REC + 0x54) == QE_B30
    assert mem[D_REC + 0x18] == 1
    assert mem[HBASE + 3 * HSTRIDE + 0x18] == 0
    assert mem[Q_CNT] == QTICKED
    for k in range(9):
        assert mem[NREC + k * NSTRIDE + 0x18] == 0
    assert mem[NENTRY] == 0
    assert mem[NQ] == NQTERM
    assert mem[Q_FLAG] == 1
    assert mem[Q_18R + 0x18] == 0
    assert S.u16(mem, Q_GRAND) == Q_SEED
    print("    /* Q3: clear, drive plant, flag set */")
    ck("q3 drive", "get32(mem, D_REC + 0x3Au) == 0x1E000u")
    ck("q3 dswept", "mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0")
    ck("q3 count", "mem[Q_CNT] == 4")
    ck("q3 entry", "mem[N_ENTRY] == 0")
    ck("q3 queue", "mem[N_Q] == 0xFF")
    ck("q3 status", "mem[N_REC + 0x18] == 0")
    ck("q3 flag", "mem[Q_FLAG] == 1")
    ck("q3 seed", "get16(mem, Q_GRAND) == 0x1234u")


def v_qc3():
    # Q3: level 4, pair (0x35, 0x14).
    mem = fresh()
    e = qcy_env(*QC_P3, QC_LVL4)
    base144e4(mem)
    stage_qc3(mem)
    c1, c2 = qcy144e4(mem, e, 0x350, 0x140)
    assert (c1, c2) == QC_P3
    check_qc3(mem)


def stage_qc4(mem):
    # Q4 staging: level 3 with a plant entry, live sweep
    # victims, and live records, all of which the equal
    # pair must leave alone.
    S.put16(mem, Q_LVL, QC_LVL3)
    mem[Q_FLAG] = 1
    stage_place_common(mem)
    S.put32(mem, P_LVL + QC_LVL3 * 4, Q_MLV)
    put_place_entry(mem, Q_MLV, QE_B0A, QE_B1A, P_PTR, P_B6)
    stage_marb(mem, (1, 0))
    mem[P_SQ] = 0xFF
    mem[P_KQ] = 0xFF
    stage_foeplace_common(mem)
    S.put32(mem, Z_LVL + QC_LVL3 * 4, Q_GTERM)
    stage_foe(mem, (1, 0, 0, 0))
    mem[Y_BASE + 0x18] = 1
    mem[HBASE + 3 * HSTRIDE + 0x18] = 1
    stage_transplant(mem)
    S.put32(mem, D_LVL + QC_LVL3 * 4, Q_DLV)
    put_drive_entry(mem, Q_DLV, QE_B0A, QE_B1A, QE_DRV)
    stage_drive_ctl(mem)
    for k in range(9):
        mem[NREC + k * NSTRIDE + 0x18] = 1


def check_qc4(mem):
    # Q4 checks: the equal pair runs nothing, so every
    # staged live record, queue, flag, and seed keeps
    # its staged value.
    assert mem[V_BASE + 0x18] == 1
    assert mem[V_BASE + V_STRIDE + 0x18] == 0
    assert mem[P_SSP] == 0
    assert mem[J_BASE + 0x18] == 1
    assert mem[Y_BASE + 0x18] == 1
    assert mem[HBASE + 3 * HSTRIDE + 0x18] == 1
    assert mem[D_REC + 0x18] == 0
    assert mem[NREC + 0x18] == 1
    assert mem[NREC + 8 * NSTRIDE + 0x18] == 1
    assert mem[P_KQ] == NQTERM
    assert mem[Z_KQ] == NQTERM
    assert mem[NQ] == 0
    assert S.u32(mem, Q_QPUSH) == Q_QPUSHQ
    assert mem[Q_QPUSHQ] == NQTERM
    assert mem[Q_FLAG] == 1
    assert S.u16(mem, Q_GRAND) == Q_SEED
    print("    /* Q4: equal pair, total no-op */")
    ck("q4 marble", "mem[V_BASE + 0x18] == 1")
    ck("q4 foe", "mem[J_BASE + 0x18] == 1")
    ck("q4 acid", "mem[Y_BASE + 0x18] == 1")
    ck("q4 drive", "mem[H_BASE + 3u * H_STRIDE + 0x18u] == 1")
    ck("q4 record", "mem[N_REC + 0x18] == 1")
    ck("q4 queue", "mem[N_Q] == 0")
    ck("q4 cursor", "get32(mem, Q_QPUSH) == Q_QPUSHQ")
    ck("q4 flag", "mem[Q_FLAG] == 1")
    ck("q4 seed", "get16(mem, Q_GRAND) == 0x1234u")


def v_qc4():
    # Q4: level 3, equal pair (0x10, 0x10).
    mem = fresh()
    e = qcy_env(*QC_P4, QC_LVL3)
    base144e4(mem)
    stage_qc4(mem)
    c1, c2 = qcy144e4(mem, e, 0x100, 0x100)
    assert (c1, c2) == QC_P4
    check_qc4(mem)


def v_qcy():
    v_qc0()
    v_qc1()
    v_qc2()
    v_qc3()
    v_qc4()


# $144E4 transition dispatcher. Fixture addresses match
# tests/test_setup.c: the per-arm tables reuse that
# file's fixtures, while the acid tables, the $18FFA
# records, the shared queue and spawn table, the $26B66
# cells, and the level/pointer/flag cells live in the
# grown Q_ block. No stubs: every arm reuses its own
# verified mirror, and the level gates transcribe $144E4.
Q_GTAB = 0x3E00  # acid level table, 8 empty lists
Q_GTERM = 0x3E20  # empty entry terminator
Q_GRAND = 0x3E22  # shared RNG seed word
Q_18R = 0x3E24  # $18FFA nine stride-$28 records
Q_18N = 9
Q_18STRIDE = 0x28
Q_18T0 = 0x3F8C  # $18FFA grid copy (ROM $24496)
Q_18T1 = 0x3FAC  # $18FFA step copy (ROM $244B6)
Q_18T2 = 0x3FCC  # $18FFA step copy (ROM $244D6)
Q_18M = 0x3FEC  # $18FFA hitbox m14 table, 9 longs
Q_18H = 0x4010  # $18FFA hitbox record
Q_18BP = 0x4050  # $18FFA base pointer bytes
Q_18BOX = 0x4058  # giant box every scan overlaps
Q_18BT = 0x4064  # $18FFA queue index table, 9 longs
Q_SPAWN = 0x4088  # shared spawn table, 16 slots
Q_SEND = 0x4168
Q_SCRATCH = 0x4168  # shared spawn scratch box
Q_Q = 0x4176  # shared spawn queue, -1 filled
Q_QEND = 0x4186
Q_QPUSH = 0x4186  # $26B66 queue cursor cell
Q_QPUSHQ = 0x418A  # $26B66 queue bytes, cap at +7
Q_PTR474 = 0x4192  # $400474 holder cell
Q_PIB = 0x4196  # height-table pointer target
Q_LVL = 0x41B6  # $400394 level word
Q_FLAG = 0x41B8  # $400762 flag byte
Q_GQ = 0x41B9  # acid sweep queue: index plus terminator
Q_GT1 = 0x41BC  # acid queue order table, one long
Q_GE = 0x41C0  # acid queue entry cell: bank plus id
Q_MLV = 0x41C2  # vector marble entry block, clear of P_LVL
Q_DLV = 0x41CC  # vector drive entry block, clear of D_LVL
Q_SEED = 0x1234  # shared RNG seed
Q_BANK = 0x0E  # spawn and unqueue bank
Q_ID = 7  # staged record id byte
QC_LVL3 = 3  # level gating the push arms
QC_LVL4 = 4  # level gating the seed, clear, and flag arms
QPUSH_HI = 0x29  # push window top, exclusive
QPUSH_LO = 0x28  # push window bottom, exclusive
QPUSH9 = 9  # push byte for a rising class
QPUSH8 = 8  # push byte for a falling class
QSEED_LO = 0x1D  # tight pair: seed c1, clear c2
QSEED_HI = 0x38  # tight pair: seed c1, clear c2
QSEED_LO2 = 0x1C  # wide pair: seed c2, clear c1
QSEED_HI2 = 0x39  # wide pair: seed c2, clear c1
QFLAG_LO = 0x03  # tight pair: flag-set c1, flag-clear c2
QFLAG_HI = 0x1B  # tight pair: flag-set c1, flag-clear c2
QFLAG_LO2 = 0x02  # wide pair: flag-set c2, flag-clear c1
QFLAG_HI2 = 0x1C  # wide pair: flag-set c2, flag-clear c1
QC_P0 = (0x29, 0x23)  # Q0 class pair
QC_P1 = (0, 0x29)  # Q1 class pair
QC_P2 = (0x10, 0x33)  # Q2 class pair
QC_P3 = (0x35, 0x14)  # Q3 class pair
QC_P4 = (0x10, 0x10)  # Q4 class pair
QE_B0A = 0x23  # Q0 and Q4 plant entry low class
QE_B1A = 0x10  # Q0, Q1, and Q4 plant entry high class
QE_B29 = 0x29  # Q1 plant entry low class
QE_B05 = 0x05  # Q1 and Q2 drive entry high class
QE_B33 = 0x33  # Q2 drive entry low class
QE_B14 = 0x14  # Q3 drive entry low class
QE_B30 = 0x30  # Q3 drive entry high class
QE_DRV = 0x1E000  # vector drive entry pointer
QE_FIXED = 0x3F6E0000  # seeded record fixed long
QC_CNT5 = 5  # staged counter with no sweep tick
QC_W77 = 0x77  # sweep-miss victim word
QC_W78 = 0x78  # sweep-miss victim word
QC_W10 = 0x10  # marble sweep-miss victim word


def put_foe_entry(mem, e, *spec):
    b0, b1, ptr, b6 = spec
    mem[e] = b0 & 0xFF
    mem[e + 1] = b1 & 0xFF
    S.put32(mem, e + 2, ptr)
    mem[e + 6] = b6 & 0xFF
    mem[e + 8] = 0xFF


def stage_foeplace_common(mem):
    S.put32(mem, Z_LVL, Z_LV0)
    mem[Z_PTR] = Z_PX
    mem[Z_PTR + 1] = Z_PY
    S.put32(mem, Z_PIB, Z_PI)
    S.put32(mem, Z_SEQ, Z_SEQREC)
    mem[Z_SEQREC] = 0xFF
    mem[Z_SEQREC + 1] = 0
    mem[Z_SEQREC + 2] = 0
    mem[Z_SEQREC + 3] = 0
    S.put32(mem, Z_M10, Z_M10R)
    S.put32(mem, Z_M10 + 4, Z_M10R)
    S.put16(mem, Z_M10R + 0x0C, 0x20)
    S.put16(mem, Z_M10R + 0x10, 0x30)
    S.put16(mem, Z_M10R + 0x14, 0x40)
    S.put32(mem, Z_M10R + 0x58, Z_M10C)
    S.put32(mem, Z_M10C, 0xFFFFFFFF)
    mem[Z_SQ] = NQTERM
    mem[Z_KQ] = NQTERM


def v_z0():
    # Z0: straddling entry plants the free foe slot.
    mem = fresh()
    e = foeplace_env(Z_C1, Z_C2)
    stage_foeplace_common(mem)
    S.put16(mem, Z_LIDX, 0)
    put_foe_entry(mem, Z_LV0, Z_B0, Z_B1, Z_PTR, Z_B6)
    stage_foe(mem, (0, 0, 0, 0))
    mem[J_BASE + 3 * J_STRIDE + 0x19] = 1
    foeplace14c46(mem, e)
    s = J_BASE + 3 * J_STRIDE
    assert S.u32(mem, s + 0x4A) == Z_PTR
    assert S.u32(mem, s + 0x4E) == Z_PTR
    assert mem[s + 0x1B] == Z_B6
    assert S.u16(mem, s + 0x52) == Z_B0
    assert S.u16(mem, s + 0x54) == Z_B1
    assert S.u32(mem, s + 0x0C) == Z_X0
    assert S.u32(mem, s + 0x10) == Z_Y0
    assert mem[s + 0x18] == 1
    assert mem[s + 0x1A] == Z_MODE
    assert mem[s + 0x26] == 1
    assert mem[s + 0x24] == 0
    assert mem[s + 0x25] == Z_SET2
    assert S.u32(mem, s + 0x58) == Z_SEQ
    assert S.u32(mem, s + 0x5C) == Z_SEQ
    assert S.u32(mem, s + 0x04) == 0
    assert S.u32(mem, s + 0x00) == 0
    assert S.u32(mem, s + 0x14) == 0
    assert S.u16(mem, Z_DISP + 0x16) == Z_TILEX
    assert S.u16(mem, Z_DISP + 0x18) == Z_TILEY
    assert S.u32(mem, s + 0x28) == Z_PACK
    assert S.u16(mem, Z_SPX + 2) == Z_BOXX
    assert S.u16(mem, Z_SPX + 4) == Z_BOXY
    assert S.u16(mem, Z_SPX + 6) == Z_BOXZ
    assert mem[Z_SSP] == Z_SPAWN_A
    assert mem[Z_SSP + 1] == 1
    assert mem[Z_SQ] == 0
    assert mem[J_BASE + 0x18] == 0
    print("    /* Z0: plant and insert */")
    ck("z0 hold", "get32(mem, J_BASE + 3u * J_STRIDE + 0x4Eu) == Z_PTR")
    ck("z0 class", "get16(mem, J_BASE + 3u * J_STRIDE + 0x52u) == 0x10")
    ck("z0 pos", "get32(mem, J_BASE + 3u * J_STRIDE + 0x0Cu) == 0x8C0000ul")
    ck("z0 bound", "get16(mem, J_BASE + 3u * J_STRIDE + 0x54u) == 0x15")
    ck("z0 live", "mem[J_BASE + 3u * J_STRIDE + 0x18u] == 1")
    ck("z0 cell", "mem[J_BASE + 3u * J_STRIDE + 0x26u] == 1")
    ck("z0 seq", "get32(mem, J_BASE + 3u * J_STRIDE + 0x58u) == Z_SEQ")
    ck("z0 pack", "get32(mem, J_BASE + 3u * J_STRIDE + 0x28u) == 0xCul")
    ck("z0 box", "get16(mem, Z_SPX + 2u) == 0x1C")
    ck("z0 spawn", "mem[Z_SSP] == 4")
    ck("z0 queue", "mem[Z_SQ] == 0")
    ck("z0 kept", "mem[J_BASE + 0x18] == 0")
    ck("z0 tiles", "get16(mem, Z_DISP + 0x16u) == 17")


def v_z1():
    # Z1: empty list plants nothing.
    mem = fresh()
    e = foeplace_env(Z_C1, Z_C2)
    stage_foeplace_common(mem)
    S.put16(mem, Z_LIDX, 0)
    mem[Z_LV0] = 0xFF
    stage_foe(mem, (0, 0, 0, 0))
    foeplace14c46(mem, e)
    assert mem[J_BASE + 0x18] == 0
    assert mem[J_BASE + 3 * J_STRIDE + 0x18] == 0
    assert mem[Z_SSP] == 0
    assert mem[Z_SQ] == NQTERM
    print("    /* Z1: empty list, nothing planted */")
    ck("z1 dead0", "mem[J_BASE + 0x18] == 0")
    ck("z1 dead1", "mem[J_BASE + 3u * J_STRIDE + 0x18u] == 0")
    ck("z1 spawn", "mem[Z_SSP] == 0")
    ck("z1 queue", "mem[Z_SQ] == NQTERM")


def v_z2():
    # Z2: full table breaks to a sweep kill.
    mem = fresh()
    e = foeplace_env(Z_C1, Z_C2)
    stage_foeplace_common(mem)
    S.put16(mem, Z_LIDX, 0)
    put_foe_entry(mem, Z_LV0, Z_B0, Z_B1, Z_PTR, Z_B6)
    stage_foe(mem, (1, 1, 1, 1))
    S.put16(mem, J_BASE + 0x52, Z_C1)
    mem[J_BASE + 0x19] = 5
    S.put16(mem, J_BASE + 3 * J_STRIDE + 0x52, 0x77)
    mem[Z_KQ] = 0
    mem[Z_KQ + 1] = NQTERM
    S.put32(mem, Z_KT1, Z_KE)
    mem[Z_KE] = 4
    mem[Z_KE + 1] = 5
    foeplace14c46(mem, e)
    assert mem[J_BASE + 0x18] == 0
    assert mem[Z_KE] == 0
    assert mem[Z_KQ] == NQTERM
    assert mem[J_BASE + 3 * J_STRIDE + 0x18] == 1
    assert mem[Z_SSP] == 0
    print("    /* Z2: full table, sweep kills */")
    ck("z2 cleared", "mem[J_BASE + 0x18] == 0")
    ck("z2 entry", "mem[Z_KE] == 0")
    ck("z2 queue", "mem[Z_KQ] == NQTERM")
    ck("z2 kept", "mem[J_BASE + 3u * J_STRIDE + 0x18u] == 1")
    ck("z2 noplant", "mem[Z_SSP] == 0")


def v_z3():
    # Z3: held pointer skips planting.
    mem = fresh()
    e = foeplace_env(Z_C1, Z_C2)
    stage_foeplace_common(mem)
    S.put16(mem, Z_LIDX, 0)
    put_foe_entry(mem, Z_LV0, Z_B0, Z_B1, Z_PTR, Z_B6)
    stage_foe(mem, (1, 0, 0, 0))
    S.put32(mem, J_BASE + 0x4E, Z_PTR)
    S.put16(mem, J_BASE + 0x52, 0x77)
    foeplace14c46(mem, e)
    assert mem[J_BASE + 0x18] == 1
    assert mem[J_BASE + 3 * J_STRIDE + 0x18] == 0
    assert mem[Z_SSP] == 0
    print("    /* Z3: held pointer, no plant */")
    ck("z3 kept", "mem[J_BASE + 0x18] == 1")
    ck("z3 free", "mem[J_BASE + 3u * J_STRIDE + 0x18u] == 0")
    ck("z3 noplant", "mem[Z_SSP] == 0")


def v_z4():
    # Z4: missing classes plant nothing.
    mem = fresh()
    e = foeplace_env(0x7F, 0x7E)
    stage_foeplace_common(mem)
    S.put16(mem, Z_LIDX, 0)
    put_foe_entry(mem, Z_LV0, Z_B0, Z_B1, Z_PTR, Z_B6)
    stage_foe(mem, (0, 0, 0, 0))
    foeplace14c46(mem, e)
    assert mem[J_BASE + 0x18] == 0
    assert mem[J_BASE + 3 * J_STRIDE + 0x18] == 0
    assert mem[Z_SSP] == 0
    print("    /* Z4: class miss, no plant */")
    ck("z4 dead0", "mem[J_BASE + 0x18] == 0")
    ck("z4 dead1", "mem[J_BASE + 3u * J_STRIDE + 0x18u] == 0")
    ck("z4 noplant", "mem[Z_SSP] == 0")


def v_z5():
    # Z5: held entry skipped, later entry plants.
    mem = fresh()
    e = foeplace_env(Z_C1, Z_C2)
    stage_foeplace_common(mem)
    S.put16(mem, Z_LIDX, 0)
    put_foe_entry(mem, Z_LV0, 0x30, 0x31, Z_PTR, Z_B6)
    put_foe_entry(mem, Z_LV0 + 8, Z_B0, Z_B1, Z_PTR2, Z_B6)
    mem[Z_PTR2] = Z_PX
    mem[Z_PTR2 + 1] = Z_PY
    stage_foe(mem, (1, 0, 0, 0))
    S.put32(mem, J_BASE + 0x4E, Z_PTR)
    S.put16(mem, J_BASE + 0x52, 0x77)
    mem[J_BASE + 3 * J_STRIDE + 0x19] = 1
    foeplace14c46(mem, e)
    s = J_BASE + 3 * J_STRIDE
    assert S.u32(mem, s + 0x4A) == Z_PTR2
    assert S.u32(mem, s + 0x4E) == Z_PTR2
    assert S.u16(mem, s + 0x52) == Z_B0
    assert S.u16(mem, s + 0x54) == Z_B1
    assert S.u32(mem, s + 0x0C) == Z_X0
    assert S.u32(mem, s + 0x10) == Z_Y0
    assert mem[s + 0x18] == 1
    assert mem[J_BASE + 0x18] == 1
    assert S.u32(mem, J_BASE + 0x4A) == 0
    print("    /* Z5: held entry skipped, later plants */")
    ck("z5 hold", "get32(mem, J_BASE + 3u * J_STRIDE + 0x4Eu) == Z_PTR2")
    ck("z5 pos", "get32(mem, J_BASE + 3u * J_STRIDE + 0x0Cu) == 0x8C0000ul")
    ck("z5 low", "get16(mem, J_BASE + 3u * J_STRIDE + 0x52u) == 0x10")
    ck("z5 bound", "get16(mem, J_BASE + 3u * J_STRIDE + 0x54u) == 0x15")
    ck("z5 live", "mem[J_BASE + 3u * J_STRIDE + 0x18u] == 1")
    ck("z5 kept", "mem[J_BASE + 0x18] == 1")
    ck("z5 noplant", "get32(mem, J_BASE + 0x4Au) == 0")


def v_foeplace():
    v_z0()
    v_z1()
    v_z2()
    v_z3()
    v_z4()
    v_z5()


def v_marbfree():
    # V0: both clear, the later entry wins.
    mem = fresh()
    stage_marb(mem, (0, 0))
    assert marbfree1599a(mem, V_TAB) == V_BASE + V_STRIDE
    print("    /* V0: both clear, later wins */")
    ck("v0 second", "run_marb() == V_BASE + V_STRIDE")
    # V1: first clear only.
    mem = fresh()
    stage_marb(mem, (0, 1))
    assert marbfree1599a(mem, V_TAB) == V_BASE
    print("    /* V1: first clear only */")
    ck("v1 first", "run_marb() == V_BASE")
    # V2: second clear only.
    mem = fresh()
    stage_marb(mem, (1, 0))
    assert marbfree1599a(mem, V_TAB) == V_BASE + V_STRIDE
    print("    /* V2: second clear only */")
    ck("v2 second", "run_marb() == V_BASE + V_STRIDE")
    # V3: none clear returns -1.
    mem = fresh()
    stage_marb(mem, (1, 2))
    assert marbfree1599a(mem, V_TAB) == VMISS
    print("    /* V3: none clear */")
    ck("v3 miss", "run_marb() == -1")


# $10392's six arm-record arrays, AT THEIR OWN ADDRESSES. Every base
# is a `movea.l #literal,A1` in the routine - $10392, $103B0, $103CE,
# $103EC, $1040A and $10436 - so there is nothing for a caller to
# choose and nothing for a fixture to place. The names are the record
# TYPE each array holds, which records.h establishes; they used to be
# f0ba/f096/f07a/f006/effe/f016, the ROM addresses of the extent
# POINTER tables, which is not what these are.
#
# THE ARRAYS ARE MOSTLY CONTIGUOUS, which the old fixture bases hid by
# leaving a stride of slack after each: $4009A4 + 2 * $7C is $400A9C,
# $400A9C + 25 * $56 is $401302, $401302 + 4 * $60 is $401482, and
# $401890 + 9 * $28 is $4019F8. Only type $0E's end ($401650) and type
# $0F's ($401C28) land in real slack. So "the record just past the
# end" IS the next array's first record for four of the six, and the
# past-the-end check below reads the simulation instead of asserting
# the garbage byte.
ARM_PASSES = [
    ("t0f", 0x4019F8, 0x38, 10),
    ("t789", 0x401890, 0x28, 9),
    ("t0e", 0x401482, 0x42, 7),
    ("t4", 0x401302, 0x60, 4),
    ("marb", 0x4009A4, 0x7C, 2),
    ("drive", 0x400A9C, 0x56, 25),
]


def reset10392(mem):
    """Run $10392."""
    for name, base, stride, n in ARM_PASSES:
        r = base
        for i in range(n):
            mem[r + 0x18] = 0
            if name == "drive":
                # $10436, $1043A and $1043E, on the same record
                # and before the index stamp.
                S.put32(mem, r + 0x10, 0)
                S.put32(mem, r + 0x0C, 0)
                mem[r + 0x1F] = 0
            mem[r + 0x19] = i & 0xFF
            r += stride


def dirty_arms(mem):
    """Stage garbage in every cell $10392 writes, and in the
    record just past each array so an overrun is visible."""
    for name, base, stride, n in ARM_PASSES:
        for i in range(n + 1):
            r = base + i * stride
            mem[r + 0x18] = 0x5A
            mem[r + 0x19] = 0x5A
            mem[r + 0x1F] = 0x5A
            S.put32(mem, r + 0x0C, 0xA5A5A5A5)
            S.put32(mem, r + 0x10, 0xA5A5A5A5)


def v_armreset():
    mem = fresh()
    dirty_arms(mem)
    reset10392(mem)
    print("    /* AR: all six arm-record arrays reset */")
    for name, base, stride, n in ARM_PASSES:
        for i in range(n):
            r = base + i * stride
            ck(f"ar {name}{i} st", f"mem[0x{r + 0x18:X}] == 0")
            ck(f"ar {name}{i} idx", f"mem[0x{r + 0x19:X}] == {i}")
            if name == "drive":
                ck(f"ar {name}{i} c", f"get32(mem, 0x{r + 0x0C:X}) == 0")
                ck(f"ar {name}{i} 10", f"get32(mem, 0x{r + 0x10:X}) == 0")
                ck(f"ar {name}{i} 1f", f"mem[0x{r + 0x1F:X}] == 0")
        # One stride past the last record: the counts are cmpi.b
        # bounds, not table lengths, so this keeps its garbage.
        r = base + n * stride
        # READ, NOT ASSUMED: for four of the six this record is the
        # next array's first and its own pass has already reset it.
        ck(f"ar {name} past st", f"mem[0x{r + 0x18:X}] == 0x{mem[r + 0x18]:02X}")
        ck(f"ar {name} past idx", f"mem[0x{r + 0x19:X}] == 0x{mem[r + 0x19]:02X}")
        # Only +$18, +$19 and the drive extras are written.
        if name != "drive":
            ck(f"ar {name}0 1f kept", f"mem[0x{base + 0x1F:X}] == 0x5A")
            ck(
                f"ar {name}0 c kept",
                f"get32(mem, 0x{base + 0x0C:X}) == 0xA5A5A5A5u",
            )


# $3F3E/$4008/$43D6 fixture map: the BIOS-owned cells, placed
# above every other fixture. The C fixtures mirror these one to
# one. On the board they are $401FFC, $401FF7, $401FF5, $401FF8,
# $401F82 and $401F81.
BS_CTL = 0x6800
BS_REC = 0x6810
BS_CRED = 0x6820
BS_SPARE = 0x6821
BS_TICKS = 0x6824
BS_STAMP = 0x6830
BS_FLAGS = 0x6840

# $3F5E: the classifier's lower bound, tested unsigned.
CLASSIFY_MIN = 0xE0


def classify3f3e(mem):
    """Run $3F3E."""
    rec = S.u32(mem, BS_CTL)
    v = mem[rec + 0x0A]
    # $3F56 complements the second byte before $3F58 compares.
    if v != (~mem[rec + 0x0B]) & 0xFF:
        v = 0
    # $3F5E/$3F62 is cmpi.b plus bcs: unsigned, and taken BELOW
    # the bound, so $E0 and over answer 0. A mismatched pair was
    # forced to 0 above and so answers 1.
    if v >= CLASSIFY_MIN:
        return 0
    return (v & 3) + 1


def spend4008(mem, n):
    """Run $4008."""
    if classify3f3e(mem) == 0:
        return 1
    total = mem[BS_CRED] + mem[BS_SPARE]
    # $4032/$4034 compares longs with bcc: unsigned.
    if total < (n & 0xFFFFFFFF):
        return 0
    # $403E is tst.b then bls, and tst.b clears the carry, so the
    # branch reduces to beq: the loop runs while the byte is
    # non-zero, $80 and over included.
    while n > 0 and mem[BS_CRED] != 0:
        n -= 1
        mem[BS_CRED] = (mem[BS_CRED] - 1) & 0xFF
    mem[BS_SPARE] = (mem[BS_SPARE] - (n & 0xFF)) & 0xFF
    return 1


def account43d6(mem, newflags):
    """Run $43D6."""
    now = S.u32(mem, BS_TICKS)
    prev = S.u32(mem, BS_STAMP)
    gap = (now - prev) & 0xFFFFFFFF
    # $43F6 and $4402 test the OLD flags; $4414 replaces them.
    old = mem[BS_FLAGS]
    S.put32(mem, BS_STAMP, now)
    if old & 1:
        S.put32(mem, BS_STAMP + 4, (S.u32(mem, BS_STAMP + 4) + gap) & 0xFFFFFFFF)
    if old & 2:
        S.put32(mem, BS_STAMP + 8, (S.u32(mem, BS_STAMP + 8) + gap) & 0xFFFFFFFF)
    S.put32(mem, BS_STAMP + 12, (S.u32(mem, BS_STAMP + 12) + gap) & 0xFFFFFFFF)
    mem[BS_FLAGS] = newflags
    return BS_STAMP + 4


def bs_case(tag, pair):
    v, chk = pair
    mem = fresh()
    S.put32(mem, BS_CTL, BS_REC)
    mem[BS_REC + 0x0A] = v
    mem[BS_REC + 0x0B] = chk
    want = classify3f3e(mem)
    print(f"    /* {tag.upper()}: $3F3E with +$0A {v:#04x}, +$0B {chk:#04x} */")
    print("    {")
    print(f"        base_bs({v:#04x}u, {chk:#04x}u);")
    print("        run_3f3e();")
    ck8(f"{tag} ret", f"bs_ret == {want}")
    print("    }")


def sp_case(tag, pair, bytes_, n):
    v, chk = pair
    cred, spare = bytes_
    mem = fresh()
    S.put32(mem, BS_CTL, BS_REC)
    mem[BS_REC + 0x0A] = v
    mem[BS_REC + 0x0B] = chk
    mem[BS_CRED] = cred
    mem[BS_SPARE] = spare
    want = spend4008(mem, n)
    print(f"    /* {tag.upper()}: $4008 spend {n} from {cred:#04x}/{spare:#04x} */")
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print(f"        base_bs({v:#04x}u, {chk:#04x}u);")
    print(f"        mem_image[BS_CRED] = {cred:#04x}u;")
    print(f"        mem_image[BS_SPARE] = {spare:#04x}u;")
    print(f"        run_4008({n});")
    ck8(f"{tag} ret", f"bs_ret == {want}")
    ck8(f"{tag} cred", f"mem[BS_CRED] == {mem[BS_CRED]:#04x}u")
    ck8(f"{tag} spare", f"mem[BS_SPARE] == {mem[BS_SPARE]:#04x}u")
    print("    }")


def ac_case(tag, clock, flags, counters):
    now, prev = clock
    old, newflags = flags
    c1, c2, c3 = counters
    mem = fresh()
    S.put32(mem, BS_TICKS, now)
    S.put32(mem, BS_STAMP, prev)
    S.put32(mem, BS_STAMP + 4, c1)
    S.put32(mem, BS_STAMP + 8, c2)
    S.put32(mem, BS_STAMP + 12, c3)
    mem[BS_FLAGS] = old
    want = account43d6(mem, newflags)
    print(
        f"    /* {tag.upper()}: $43D6 ticks {now:#x} stamp {prev:#x}"
        f" flags {old:#04x} -> {newflags:#04x} */"
    )
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print(
        f"        base_ac({now:#x}u, {prev:#x}u, {old:#04x}u,"
        f" {c1:#x}u, {c2:#x}u, {c3:#x}u);"
    )
    print(f"        run_43d6({newflags:#04x}u);")
    ck8(f"{tag} ret", f"bs_addr == {want:#x}u")
    ck8(f"{tag} stamp", f"get32(mem, BS_STAMP) == {S.u32(mem, BS_STAMP):#x}u")
    ck8(f"{tag} c1", f"get32(mem, BS_STAMP + 4u) == {S.u32(mem, BS_STAMP + 4):#x}u")
    ck8(f"{tag} c2", f"get32(mem, BS_STAMP + 8u) == {S.u32(mem, BS_STAMP + 8):#x}u")
    ck8(f"{tag} c3", f"get32(mem, BS_STAMP + 12u) == {S.u32(mem, BS_STAMP + 12):#x}u")
    ck8(f"{tag} flags", f"mem[BS_FLAGS] == {newflags:#04x}u")
    print("    }")


# A valid pair UNDER the classifier bound, so $4008 charges, and
# one at the bound, where it answers 1 without charging.
PAIR_CHARGE = (0x00, 0xFF)
PAIR_FREE = (0xE0, 0x1F)


def v_bios401f():
    # BC0-BC7: the classifier. Below CLASSIFY_MIN the low two
    # bits pick 1 to 4; at it and above the answer is 0. A pair
    # that is not a one's complement is forced to 0 first, so it
    # answers 1 - the same as a genuine 0.
    bs_case("bc0", PAIR_CHARGE)
    bs_case("bc1", (0x01, 0xFE))
    bs_case("bc2", (0x02, 0xFD))
    bs_case("bc3", (0x03, 0xFC))
    bs_case("bc4", (0xDF, 0x20))
    bs_case("bc5", PAIR_FREE)
    bs_case("bc6", (0xFF, 0x00))
    bs_case("bc7", (0xE3, 0x00))
    # BS0: no descriptor, so nothing is charged and it still says
    # yes. BS1-BS2: the split between the two bytes. BS3: short.
    # BS4: a credit byte of $80 is spent like any other non-zero
    # one, because the loop's test is against zero and not a sign.
    # BS5: a negative count compares unsigned and is refused.
    sp_case("bs0", PAIR_FREE, (5, 5), 3)
    sp_case("bs1", PAIR_CHARGE, (5, 0), 3)
    sp_case("bs2", PAIR_CHARGE, (2, 5), 4)
    sp_case("bs3", PAIR_CHARGE, (1, 1), 5)
    sp_case("bs4", PAIR_CHARGE, (0x80, 0x7F), 3)
    sp_case("bs5", PAIR_CHARGE, (5, 5), -1)
    # BA0-BA3: each flag combination, testing the OLD byte.
    # BA4: the tick count wrapping below the stamp.
    ac_case("ba0", (0x100, 0x40), (0x00, 0x03), (7, 8, 9))
    ac_case("ba1", (0x100, 0x40), (0x01, 0x00), (7, 8, 9))
    ac_case("ba2", (0x100, 0x40), (0x02, 0x00), (7, 8, 9))
    ac_case("ba3", (0x100, 0x40), (0x03, 0x00), (7, 8, 9))
    ac_case("ba4", (0x10, 0xFFFFFFF0), (0x03, 0x00), (7, 8, 9))


# $2ABC/$2678 fixture map. The two BIOS tables are staged with the
# ROM's own values: the advance words at $72A0 are $0001 row-major
# and $0040 rotated, and the shift bytes at $72A5 are $00 and $06.
BE_MODE = 0x6880
BE_SHTAB = 0x6884
BE_ADV = 0x6888
BE_LIMIT = 0x6890
BE_D0 = 0x6894
BE_D1 = 0x68A4
BE_STR0 = 0x68B4
BE_STR1 = 0x68C4
BE_TAB = 0x68D0
BE_FLAGS = 0x68E0
BE_VID = 0x6900
BE_SENT = 0x3333
SHIFT_WIDE = 32


def vaddr_bios(mem, col, row):
    """The $37E4 address computation $2ABC repeats."""
    mode = S.u16(mem, BE_MODE)
    rterm = 0x29 - row if mode != 0 else row << 6
    sh = mem[BE_SHTAB + mode * 2]
    cterm = (col << sh) if sh < SHIFT_WIDE else 0
    return BE_VID + (rterm + cterm) * 2


def erase2abc(mem, desc):
    """Run $2ABC."""
    while True:
        s = S.u32(mem, desc + 2)
        at = vaddr_bios(mem, s8v(mem[desc]), s8v(mem[desc + 1]))
        mode = S.u16(mem, BE_MODE)
        step = S.u16(mem, BE_ADV + mode * 2) * 2
        # $2B0E tests and post-increments before $2B12 clears, so
        # one word goes per non-NUL character.
        while mem[s] != 0:
            s += 1
            S.put16(mem, at, 0)
            at += step
        # $2B40/$2B42 compares 1 against the sum and continues only
        # while the sum exceeds it.
        more = s8v(mem[desc + 6]) + s16v(S.u16(mem, BE_LIMIT))
        if more <= 1:
            return
        desc = S.u32(mem, desc + 8)


def dereg2678(mem, desc):
    """Run $2678."""
    # $26AA runs all four slots: no early exit.
    for i in range(4):
        if S.u32(mem, BE_TAB + i * 4) == desc:
            mem[BE_FLAGS + i] = 0
            S.put32(mem, BE_TAB + i * 4, 0)
    erase2abc(mem, desc)
    return 1


def stage_erase(mem, layout, nchar, chain):
    mode, col, row = layout
    tail, limit = chain
    # 0x200 words reaches 0x6CFF, past the furthest cell any
    # case below touches (0x6C4E, rotated with five chars).
    for k in range(0x200):
        S.put16(mem, BE_VID + k * 2, BE_SENT)
    S.put16(mem, BE_MODE, mode)
    S.put16(mem, BE_SHTAB, 0x0000)
    S.put16(mem, BE_SHTAB + 2, 0x0600)
    S.put16(mem, BE_ADV, 0x0001)
    S.put16(mem, BE_ADV + 2, 0x0040)
    S.put16(mem, BE_LIMIT, limit)
    for k in range(0x20):
        mem[BE_D0 + k] = 0
        mem[BE_STR0 + k] = 0
    mem[BE_D0] = col
    mem[BE_D0 + 1] = row
    S.put32(mem, BE_D0 + 2, BE_STR0)
    mem[BE_D0 + 6] = tail
    S.put32(mem, BE_D0 + 8, BE_D1)
    for k in range(nchar):
        mem[BE_STR0 + k] = 0x41 + k
    # The limit word is global, so the second link gets a tail of
    # 1 - limit: the sum is then exactly 1 and the walk stops here
    # however the first link was staged.
    mem[BE_D1] = col
    mem[BE_D1 + 1] = row + 3
    S.put32(mem, BE_D1 + 2, BE_STR1)
    mem[BE_D1 + 6] = (1 - limit) & 0xFF
    S.put32(mem, BE_D1 + 8, BE_D1)
    mem[BE_STR1] = 0x5A


def be_case(tag, layout, nchar, chain):
    mode, col, row = layout
    mem = fresh()
    stage_erase(mem, layout, nchar, chain)
    at = vaddr_bios(mem, col, row)
    step = S.u16(mem, BE_ADV + mode * 2) * 2
    erase2abc(mem, BE_D0)
    walked = S.u16(mem, vaddr_bios(mem, col, row + 3)) == 0
    print(
        f"    /* {tag.upper()}: $2ABC mode {mode} at {col},{row},"
        f" {nchar} chars, tail {chain[0]:#04x} limit {chain[1]} */"
    )
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print(f"        base_be({mode}, {col}, {row});")
    print(f"        stage_be({nchar}, {chain[0]:#04x}u, {chain[1]}u);")
    print("        run_2abc();")
    for k in range(nchar):
        ck8(f"{tag} w{k}", f"get16(mem, {at + k * step:#x}u) == 0")
    ck8(f"{tag} past", f"get16(mem, {at + nchar * step:#x}u) == BE_SENT")
    ck8(
        f"{tag} chain",
        f"({'1' if walked else '0'}) == "
        f"(get16(mem, {vaddr_bios(mem, col, row + 3):#x}u) == 0)",
    )
    print("    }")


def dg_case(tag, slots):
    mem = fresh()
    stage_erase(mem, (0, 4, 2), 3, (0, 0))
    for i in range(4):
        S.put32(mem, BE_TAB + i * 4, BE_D0 + 0x200 + i)
        mem[BE_FLAGS + i] = 0x77
    for i in slots:
        S.put32(mem, BE_TAB + i * 4, BE_D0)
    want = dereg2678(mem, BE_D0)
    print(f"    /* {tag.upper()}: $2678 with the descriptor in slots {slots} */")
    print("    {")
    print("        const uint8_t *mem = mem_image;")
    print()
    print("        base_be(0, 4, 2);")
    print("        stage_be(3, 0x00u, 0u);")
    print(
        f"        stage_tab({', '.join(str(1 if i in slots else 0) for i in range(4))});"
    )
    print("        run_2678();")
    ck8(f"{tag} ret", f"bs_ret == {want}")
    for i in range(4):
        ck8(
            f"{tag} slot{i}",
            f"get32(mem, BE_TAB + {i * 4}u) == {S.u32(mem, BE_TAB + i * 4):#x}u",
        )
        ck8(f"{tag} flag{i}", f"mem[BE_FLAGS + {i}u] == {mem[BE_FLAGS + i]:#04x}u")
    print("    }")


def v_bios2abc():
    # BE0-BE7: both layouts and several string lengths. The tail
    # and limit are 0, so the walk stops at the first link.
    for n in [1, 2, 3, 5]:
        be_case(f"be{n}", (0, 4, 2), n, (0, 0))
        be_case(f"bf{n}", (1, 1, 2), n, (0, 0))
    # BG0-BG7: the chain condition. The sum must EXCEED 1, so 1
    # stops it, and a negative tail byte cancels a positive limit.
    for i, ch in enumerate(
        [(0, 0), (1, 0), (2, 0), (0, 1), (0, 2), (0xFF, 3), (0xFF, 2), (0xFE, 3)]
    ):
        be_case(f"bg{i}", (0, 4, 2), 2, ch)
    # BH0-BH3: the slot scan, including a descriptor in two slots
    # and in none.
    dg_case("bh0", [2])
    dg_case("bh1", [1, 3])
    dg_case("bh2", [0, 1, 2, 3])
    dg_case("bh3", [])


def run_vectors():
    v_clear()
    v_full()
    v_split()
    v_negative()
    v_wordcopy()
    v_palclear()
    v_curseed()
    v_freescan()
    v_marbfree()
    v_marbmatch()
    v_marbplace()
    v_foefree()
    v_foeheld()
    v_foeplace()
    v_acidheld()
    v_acidfree()
    v_17346()
    v_1778e()
    v_acidstep()
    v_acidmove()
    v_plantrec()
    v_helper()
    v_tabcopy()
    v_lvltable()
    v_spcterm()
    v_biosfmt()
    v_textblit()
    v_textfield()
    v_stager()
    v_slotword()
    v_scoreup()
    v_peninit()
    v_mtable()
    v_recclr()
    v_qcy()
    v_ptrmatch()
    v_recctl()
    v_nearscan()
    v_transplant()
    v_armreset()
    v_bios401f()
    v_bios2abc()


if __name__ == "__main__":
    print("    /* generated by tests/models/setup_model.py */")
    run_vectors()
