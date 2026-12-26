// diff_18f46.rhai - ROM-vs-C differential for the $18F46 queue
// splice, ported as sis_unqueue. Stages the queue and the
// records its entries name, calls the entry, then asserts the
// spliced queue and the cleared record byte. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18f46.rhai \
//     --machine marblemadness <roms>
//
// The entry scans the queue at $4003BC, stopping at a -1 or at
// $4003DB, and looks each entry up in the live table at $1F0E2
// to compare the record's first two bytes against the bank and
// id it was given. On a match it clears the record's first byte,
// then shifts the rest of the queue down over the matched slot
// and writes -1 where the last entry was.
//
// The table is read live and the records it names sit in work
// RAM, so the fixture stages those records rather than inventing
// addresses.
//
// The splice is the part worth pinning: it closes the gap rather
// than blanking the slot in place, and it moves only as far as
// the first -1, leaving everything past it alone. U3 and U4 are
// those two cases.

import "mach" as h;

const QUEUE = 0x4003BC;
const QEND = 0x4003DB;
const TABLE = 0x1F0E2;

// Stage the queue from `order`, terminated by -1, and give each
// named record the bank and id pair from `pairs`.
fn stage(m, order, pairs) {
    for i in 0..32 {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    for i in 0..order.len() {
        h::poke8(m, 0x4003BC + i, order[i]);
    }
    for i in 0..pairs.len() {
        let rec = h::rd32(m, 0x1F0E2 + pairs[i][0] * 4);
        h::poke8(m, rec, pairs[i][1]);
        h::poke8(m, rec + 1, pairs[i][2]);
    }
}

fn queue(m, n) {
    let out = [];
    for i in 0..n {
        out.push(m.read(0, 0x4003BC + i));
    }
    out
}

fn check(m, label, order, pairs, bank, iden, want, cleared) {
    stage(m, order, pairs);
    h::plant(m, 0x401280, 0x18F46, label, 60, [bank, iden]);
    let got = queue(m, want.len());
    for i in 0..want.len() {
        if got[i] != want[i] {
            throw label + ": queue " + got + " want " + want;
        }
    }
    if cleared >= 0 {
        let rec = h::rd32(m, 0x1F0E2 + cleared * 4);
        if m.read(0, rec) != 0 {
            throw label + ": record " + cleared + " first byte not cleared";
        }
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $18F46 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// Entries 0, 1 and 2 carry distinct bank and id pairs.
let pairs = [[0, 3, 7], [1, 4, 8], [2, 5, 9]];

// U0: the only entry matches, so the queue empties.
check(m, "18f46-only", [0], pairs, 3, 7, [0xFF, 0xFF], 0);

// U1: the first of three matches, so the rest shift down.
check(m, "18f46-first", [0, 1, 2], pairs, 3, 7, [1, 2, 0xFF, 0xFF], 0);

// U2: the middle one.
check(m, "18f46-middle", [0, 1, 2], pairs, 4, 8, [0, 2, 0xFF, 0xFF], 1);

// U3: the last one, where the shift moves nothing and only the
// terminator moves back.
check(m, "18f46-last", [0, 1, 2], pairs, 5, 9, [0, 1, 0xFF, 0xFF], 2);

// U4: no match leaves the queue alone.
check(m, "18f46-nomatch", [0, 1, 2], pairs, 9, 9, [0, 1, 2, 0xFF], -1);

// U5: the bank and the id must both match. Each half alone is
// not enough.
check(m, "18f46-bank-only", [0, 1, 2], pairs, 3, 8, [0, 1, 2, 0xFF], -1);
check(m, "18f46-id-only", [0, 1, 2], pairs, 4, 7, [0, 1, 2, 0xFF], -1);

// U6: an empty queue returns at once.
check(m, "18f46-empty", [], pairs, 3, 7, [0xFF, 0xFF], -1);

print("18f46 ok: 8 vectors");
