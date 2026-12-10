#!/usr/bin/env python3
"""Cross-model for the $13A98 bounded RNG.

Transcribed from the $13A98 disassembly, not from
src/rand.c: a second transcription by the same author
that catches slips, not shared misreadings. The LFSR
steps once per bound bit through the XOR feedback,
the 0xFFFF0000 mask rotates alongside, and the masked
state reduces by repeated subtraction.

Two unreachable corners diverge from the C port and
stay documented, not fixed. A zero bound returns the
stepped state here while sis_rand returns 0 (pinned by
the chain-0 host test), and the reduction compares
signed, hanging at n == 0x8000 where the port returns.
No caller in the ROM or the port reaches either corner.

Usage: python3 rand_model.py (asserts and prints vectors)
"""

S16NEG = 0x8000  # sign bit for the signed reduction
S16WRAP = 0x10000  # word width for the sign split
MASK0 = 0xFFFF0000  # rotate pattern alongside the steps
FEED = 0x40  # forced feedback keeping a zero state live

# Chain from tests/test_rand.c: (bound, seed, want_r, want_s).
CHAIN = [
    (0x64, 0x1234, 0x26, 0x1A26),
    (0x64, 0x1A26, 0x3C, 0x133C),
    (0x06, 0x133C, 0x02, 0x99E2),
    (0x100, 0x99E2, 0xEC, 0xC5EC),
    (0x07, 0xC5EC, 0x02, 0x2F62),
    (0x01, 0x2F62, 0x00, 0x5EC5),
    (0x7FFF, 0xBD8A, 0x37E5, 0x37E5),
]


def s16(v):
    return v - S16WRAP if v >= S16NEG else v


def rand13a98(state, n):
    """Run $13A98. Returns (result, stepped state)."""
    n = n & 0xFFFF
    mask = MASK0
    work = n
    while True:
        mixed = (state & 0xFF) ^ ((state >> 8) & 0xFF)
        if mixed == 0:
            mixed = FEED
        # ASL.B #2 leaves the pre-shift bit 6 in X, which
        # ROXL.W feeds into the state low bit.
        state = ((state << 1) & 0xFFFF) | ((mixed >> 6) & 1)
        mask = ((mask << 1) & 0xFFFFFFFF) | (mask >> 31)
        work = (work >> 1) & 0xFFFF
        if work == 0:
            break
    if n == 0:
        return state, state
    result = (mask & 0xFFFF) & state
    while not s16(n) > s16(result):
        result = (result - n) & 0xFFFF
    return result, state


def run_vectors():
    for n, seed, want_r, want_s in CHAIN:
        got_r, got_s = rand13a98(seed, n)
        assert (got_r, got_s) == (want_r, want_s), (n, seed)
    print("chain matches test_rand")
    # Zero bound: the ROM returns the stepped state while
    # the port returns 0; the stepping itself agrees.
    got_r, got_s = rand13a98(0x5EC5, 0)
    assert (got_r, got_s) == (0xBD8A, 0xBD8A)
    print("zero bound steps to 0xBD8A")
    for bound in (2, 4, 0x20, 0):
        _, stepped = rand13a98(0x1234, bound)
        print(f"bound {bound:#04x} steps 0x1234 to {stepped:#06x}")


if __name__ == "__main__":
    run_vectors()
