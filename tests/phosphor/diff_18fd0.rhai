// diff_18fd0.rhai - ROM-vs-C differential for the $18FD0
// reference-word expander, ported as sis_refs_expand. Stages a
// level record, a run-length stream behind it and a stain across
// sis_refs, calls the entry, then asserts the expansion word for
// word and the stain beyond it. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18fd0.rhai \
//     --machine marblemadness <roms>
//
// $18FD0 takes no arguments: everything it reads it reaches
// through sis_lvlrec at $400474, whose long is the level
// record's address, and the stream is the long at that record's
// +$0C. Both are staged here, so the record and the stream are
// SCRATCH and their addresses were picked for this script rather
// than read off the game. $401D00 and $401D20 are above
// sis_snd_latch, which the map's note places at the first byte
// over the block the terrain builder clears.
//
// THE STAIN IS WHAT MAKES THE EXTENT VISIBLE. sis_refs is 160
// words and the stream says how far the walk writes, so a port
// that writes one word too many or stops one short leaves the
// stain standing in the wrong place. Without it every group
// would only prove the words it did write.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $18FD0 is substituted, so the
// entry patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

// pairs: a list of [count, value] word pairs, written in order
// and closed with a count of zero.
fn stage(m, pairs) {
    m.reset();
    h::poke32(m, 0x400474, 0x401D00);
    h::poke32(m, 0x401D0C, 0x401D20);
    let at = 0x401D20;
    for p in pairs {
        h::poke16(m, at, p[0]);
        h::poke16(m, at + 2, p[1]);
        at += 4;
    }
    h::poke16(m, at, 0);
    for i in 0..160 {
        h::poke16(m, 0x400478 + i * 2, 0xEEEE);
    }
    h::arm_trap(m);
}

// The words the stream should expand to: count copies of value
// per pair, a count of zero ending it and a negative count
// consuming its pair without writing. $18FE4's `beq` is the only
// terminator and $18FF0's `bge` against a counter starting at 0
// is what makes a negative count write nothing.
fn expand(pairs) {
    let out = [];
    for p in pairs {
        let n = s16(p[0]);
        if n == 0 { break; }
        for k in 0..n {
            out.push(p[1] & 0xFFFF);
        }
    }
    out
}

fn check(m, label, pairs) {
    let want = expand(pairs);
    stage(m, pairs);
    h::plant(m, 0x401280, 0x18FD0, label, 30, []);

    if want.len() > 160 {
        throw label + ": the fixture asks for " + want.len() +
            " words, past the 160 sis_refs holds";
    }
    for i in 0..want.len() {
        let got = h::rd16(m, 0x400478 + i * 2);
        if got != want[i] {
            throw label + ": word " + i + " want " + want[i] +
                " got " + got;
        }
    }
    // And the stain, which says the walk stopped where the stream
    // told it to.
    for i in want.len()..160 {
        if h::rd16(m, 0x400478 + i * 2) != 0xEEEE {
            throw label + ": word " + i + " was written past the " +
                "end of the stream, now " +
                h::rd16(m, 0x400478 + i * 2);
        }
    }
    want.len()
}

h::arm_trap(m);

let vectors = 0;

// G0: an empty stream. The first word is the terminator, so not
// one word of sis_refs may move.
if check(m, "18fd0-empty", []) != 0 {
    throw "an empty stream expanded to something";
}
vectors += 1;

// G1: one pair, at each count that distinguishes an off-by-one.
for n in [1, 2, 3, 160] {
    let got = check(m, "18fd0-n" + n, [[n, 0x1234]]);
    if got != n {
        throw "a count of " + n + " wrote " + got + " words";
    }
    vectors += 1;
}

// G2: several pairs, so the stream's cursor is pinned as well as
// the destination's. Distinct values, and one of them repeated,
// so a pair read twice or skipped shows up.
let got = check(m, "18fd0-many",
                [[3, 0x1111], [1, 0x2222], [5, 0x3333],
                 [2, 0x1111], [4, 0x4444]]);
if got != 15 {
    throw "five pairs expanded to " + got + " words, not 15";
}
vectors += 1;

// G3: THE PAIR ORDER. A count of 1 and a value of 7 against a
// count of 7 and a value of 1: reading the pair the other way
// round swaps these two expansions exactly.
check(m, "18fd0-order17", [[1, 7]]);
check(m, "18fd0-order71", [[7, 1]]);
vectors += 2;

// G4: A NEGATIVE COUNT CONSUMES ITS PAIR AND WRITES NOTHING, and
// is not a terminator. The pair after it must still expand, which
// is what tells "skip" from "stop".
check(m, "18fd0-neg", [[0xFFFF, 0xAAAA], [3, 0x5555]]);
check(m, "18fd0-negmid", [[2, 0x1111], [0x8000, 0xAAAA],
                          [2, 0x2222]]);
vectors += 2;

// G5: A VALUE OF ZERO IS A VALUE, not a terminator. Only the
// COUNT ends the stream, so a pair of [4, 0] writes four zeros
// over the stain and the pair after it still runs.
check(m, "18fd0-zeroval", [[4, 0], [2, 0x6666]]);
vectors += 1;

// G6: A HIGH-BIT VALUE, since the words are copied rather than
// widened. $8001 must arrive as $8001.
check(m, "18fd0-hival", [[3, 0x8001]]);
vectors += 1;

print("18fd0 ok: " + vectors + " streams expanded, stain intact");
