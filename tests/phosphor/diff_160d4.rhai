// diff_160d4.rhai - ROM-vs-C differential for the $160D4
// re-target, ported as sis_retarget. Stages a slot and its
// record table, calls the entry, then asserts the mode byte, the
// refreshed record pointer and the stamped long. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_160d4.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips, which would put the ROM's $160D4
// and the ROM's $15D10 on both sides of every case below. NAME
// THE EDIT: drop the open and the file passes with both ports
// deleted.
//
// Three statements: the mode byte at +$1A becomes $23, $15D10
// refreshes the node pointer at +$6E, then the long at +$68
// becomes $70000.
//
// THE ORDER IS NOT ASSERTABLE AND THIS FILE USED TO CLAIM IT WAS,
// saying the search overwrites +$6E while the stamp lands after
// it. The three writes go to three different fields and $15D10
// reads none of them, so no final state can tell this order from
// any other; only a write log could, and the instruments here
// compare state. The port keeps the ROM's order because $160DA,
// $160E2 and $160E8 are in it, not because anything checks.
//
// The search itself is diff_15d10.rhai's subject, so these cases
// keep one obvious winner and assert which node was chosen rather
// than re-deriving the score. T3 is the exception: it has no
// winner, to show the two stores still happen when the search
// comes back empty-handed.

import "mach" as h;

const SLOT = 0x400900;
const TAB = 0x400B00;

fn check(m, label, posx, posy, recs, want_idx) {
    for i in 0..0x100 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..0x80 {
        h::poke8(m, 0x400B00 + i, 0);
    }
    h::poke32(m, 0x400900 + 0x72, 0x400B00);
    h::poke32(m, 0x400900 + 0x0C, posx);
    h::poke32(m, 0x400900 + 0x10, posy);
    h::poke8(m, 0x400900 + 0x1A, 0x5A);
    h::poke32(m, 0x400900 + 0x6E, 0x5A5A5A5A);
    h::poke32(m, 0x400900 + 0x68, 0x5A5A5A5A);
    for i in 0..recs.len() {
        h::poke8(m, 0x400B00 + i * 6, recs[i][0]);
        h::poke8(m, 0x400B00 + i * 6 + 1, recs[i][1]);
    }
    h::poke8(m, 0x400B00 + recs.len() * 6, 0xFF);
    h::poke8(m, 0x400B00 + recs.len() * 6 + 1, 0xFF);

    // D6 PINNED, for the same reason diff_15d10.rhai pins it:
    // $160D4 never touches D6, so a no-winner search inside it
    // stores whatever this harness left there.
    m.set_reg(0, "d6", 0);
    h::plant(m, 0x401280, 0x160D4, label, 60, [0x400900]);

    if m.read(0, 0x400900 + 0x1A) != 0x23 {
        throw label + ": mode want 35 got " + m.read(0, 0x400900 + 0x1A);
    }
    let want = if want_idx < 0 { 0 } else { 0x400B00 + want_idx * 6 };
    if h::rd32(m, 0x400900 + 0x6E) != want {
        throw label + ": +0x6E want " + want + " got " +
            h::rd32(m, 0x400900 + 0x6E);
    }
    if h::rd32(m, 0x400900 + 0x68) != 0x70000 {
        throw label + ": +0x68 want 458752 got " +
            h::rd32(m, 0x400900 + 0x68);
    }
}

let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// T0: the record on the position wins.
check(m, "160d4", 0, 0, [[0, 0], [10, 10], [20, 20]], 0);

// T1: a later record wins, so the pointer really is refreshed
// rather than left alone.
check(m, "160d4-later", 0x00A00000, 0x00A00000,
      [[0, 0], [10, 10], [20, 20]], 2);

// T2: a single record.
check(m, "160d4-one", 0, 0, [[1, 1]], 0);

// T3: NOTHING WINS. An immediate terminator, so $15D10 parks 0 -
// see diff_15d10.rhai for why that is the contract and what the
// ROM does instead when D6 is not pinned. The point here is the
// other two writes: the mode and the $70000 stamp still land, so
// a port that bailed out when the search came back with nothing
// would fail this and pass everything above it.
check(m, "160d4-nowinner", 0, 0, [], -1);

print("160d4 ok: 4 vectors, the no-winner search included");
