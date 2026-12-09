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
