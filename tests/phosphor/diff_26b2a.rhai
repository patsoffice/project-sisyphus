// diff_26b2a.rhai - ROM-vs-C differential for the $26B2A
// level-table copy. Calls the entry with the level long,
// then asserts the $C3-word copy from the level slice
// through the $20534 pointer table and the $26B10 tail
// copy. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26b2a.rhai \
//     --machine marblemadness <roms>
//
// No boot is needed or wanted: both cases read the live
// ROM slice and the live pointer table with no staging.
// The caller pushes the level as a long and the callee
// reads its low word at entry-SP + 6, so the fixture
// pokes the whole long at the stack top + 4. $26B2A takes
// the level word only.
//
// BOTH LEGS. $26B2A is substituted, so a run on the stock
// set compares Atari's code with itself; each level below
// is driven once on Atari's image and once on ours, and
// the destinations are read back out of the live pointer
// table rather than computed, because they are NOT
// consecutive: $B002CE jumps to $B002E0 and the last
// three descend.

import "mach" as h;

// Call the $26B2A entry with the level long on the stack.
fn call_26b2a(m, level, label) {
    h::plant(m, 0x401280, 0x26B2A, label, 20000, [level]);
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported {
        mm.load_elf("build/rom3.elf");
    }
    mm
}

// One level, checked end to end: every destination in the
// table holds that level's word, and the base block behind
// it holds sis_paltab's.
fn level(m, lv, tag, key) {
    // POISON FIRST, or a destination that was already right
    // from an earlier call says nothing. The table's own
    // longs are read before the call, so a port that wrote
    // somewhere else leaves the poison where this looks.
    for k in 0..195 {
        h::poke16(m, h::rd32(m, 0x20534 + k * 4), 0x5A5A);
    }
    for k in 0..32 {
        h::poke16(m, 0xB00000 + k * 2, 0x5A5A);
    }

    call_26b2a(m, lv, tag);

    for k in 0..195 {
        let d = h::rd32(m, 0x20534 + k * 4);
        let got = h::rd16(m, d);
        let exp = key[lv * 195 + k];
        if got != exp {
            throw tag + ": word " + k + " at $" + d.to_hex() +
                " got $" + got.to_hex() + " want $" + exp.to_hex();
        }
    }
    for k in 0..32 {
        if h::rd16(m, 0xB00000 + k * 2) != h::rd16(m, 0x1FBD0 + k * 2) {
            throw tag + ": tail word " + k;
        }
    }
    print(tag + " ok");
}

// THE ANSWER KEY IS ATARI'S DATA AND NOT THE LEG'S OWN BYTES.
// tools/substitute.py puts pass $018000's checksum fixup in
// $01FFCC-$01FFFF and pass $020000's in $020160-$02019F, and BOTH of
// those are inside sis_lvlslice, which runs $1FC10-$20533: $01FFFE is
// level 3's word 113. So on romset-mod those words hold a fixup where
// Atari has its $ABCD fill, and reading the expectation out of the leg
// under test would compare our carried table against a patched word
// and call the port wrong. The slices come from the stock set once.
//
// The $26B10 tail still reads from the leg: sis_paltab is $1FBD0, below
// the slices, and no spare region touches it.
let key = [];
{
    let s = open_lenient("marblemadness", "build/romset-stock");
    for i in 0..(6 * 195) {
        key.push(h::rd16(s, 0x1FC10 + i * 2));
    }
}

let vectors = 0;

for pass in 0..2 {
    let m = leg(pass == 1);
    let tag = if pass == 1 { "mod" } else { "rom" };
    h::arm_trap(m);

    // SIX LEVELS, WHICH IS THE WHOLE SLICE TABLE. The dormant
    // version of this script checked two; sis_lvlslice is
    // $924 long, which is exactly six $186 slices, so a
    // stride wrong by anything at all lands outside the cell
    // on one of levels 2 through 5 even when it agrees at 0.
    for lv in 0..6 {
        level(m, lv, tag + " l" + lv, key);
        vectors += 1;
    }
}

print("diff_26b2a: " + vectors + " levels ok across two legs");
