// diff_286ee.rhai - ROM-vs-C differential for the $286EE
// slot-word uploader. Stages a source word plus the $400434
// descriptor and its field, calls the entry with (wordaddr,
// idx), then asserts the formatted field, the row and column the
// index picks, and the cleared link byte. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_286ee.rhai \
//     --machine marblemadness <roms>
//
// The entry formats the word zero-padded two digits wide, so the
// field is always exactly two bytes and a NUL, and the clamp
// holds it to 99. The clamp is a signed word compare that only
// caps the top: a negative word would reach the formatter's
// decimal path, which has no sign handling, so negatives stay
// out of domain here.
//
// The index picks three things at once: the attribute word (2
// gives $2C00, 3 gives $3400, anything else $2800), the row
// (0 for index 3, else 1), and the column, which is a signed
// byte read live from the ROM table at $23D3C. The attribute
// reaches only the staged blit, which this script does not
// assert, so the cases below pin the row and column.
//
// Table bytes read live at $23D3C: index 0 gives $13, 1 gives
// $0D, 2 gives $19, 3 gives $13.

import "mach" as h;

const DESC = 0x400434;
const WORD = 0x400940;
const FIELD = 0x400980;
const SENT = 0x7E;

fn stage(m, v) {
    h::poke8(m, 0x400434, 0x7E);
    h::poke8(m, 0x400434 + 1, 0x7E);
    h::poke32(m, 0x400434 + 2, 0x400980);
    h::poke8(m, 0x400434 + 6, 0x7E);
    h::poke32(m, 0x400434 + 8, 0x400434);
    h::poke16(m, 0x400940, v);
    for i in 0..16 {
        h::poke8(m, 0x400980 + i, 0x7E);
    }
    h::poke16(m, 0x401F00, 0);
    h::poke16(m, 0x401F3A, 0);
    h::poke16(m, 0x401F42, 0);
}

fn check(m, label, v, idx, d0, d1, wx, wy) {
    stage(m, v);
    h::plant(m, 0x401280, 0x286EE, label, 60, [0x400940, idx]);
    if m.read(0, 0x400980) != d0 {
        throw label + ": digit 0 want " + d0 + " got " +
            m.read(0, 0x400980);
    }
    if m.read(0, 0x400980 + 1) != d1 {
        throw label + ": digit 1 want " + d1 + " got " +
            m.read(0, 0x400980 + 1);
    }
    if m.read(0, 0x400980 + 2) != 0 {
        throw label + ": field not NUL ended at 2";
    }
    if m.read(0, 0x400980 + 3) != 0x7E {
        throw label + ": wrote past the two digit field";
    }
    if m.read(0, 0x400434) != wx {
        throw label + ": column want " + wx + " got " +
            m.read(0, 0x400434);
    }
    if m.read(0, 0x400434 + 1) != wy {
        throw label + ": row want " + wy + " got " +
            m.read(0, 0x400434 + 1);
    }
    if m.read(0, 0x400434 + 6) != 0 {
        throw label + ": desc link byte not cleared";
    }
}

// OPEN THE PATCHED SET EXPLICITLY. $286EE is substituted now, and
// the set --machine loads is Atari's own, so without this line every
// vector below plants into the ROM and reports a port check it never
// made. tools/audit.py keeps it true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// U0-U3: each index picks its own column, and only index 3
// takes row 0.
check(m, "286ee-0", 7, 0, 0x30, 0x37, 0x13, 1);
check(m, "286ee-1", 7, 1, 0x30, 0x37, 0x0D, 1);
check(m, "286ee-2", 7, 2, 0x30, 0x37, 0x19, 1);
check(m, "286ee-3", 7, 3, 0x30, 0x37, 0x13, 0);

// U4: two digits fill the field with no pad.
check(m, "286ee-99", 99, 0, 0x39, 0x39, 0x13, 1);

// U5: the clamp caps the top at 99 rather than wrapping.
check(m, "286ee-clamp", 1234, 0, 0x39, 0x39, 0x13, 1);

// U6: exactly at the clamp boundary, no clamp applies.
check(m, "286ee-100", 100, 0, 0x39, 0x39, 0x13, 1);

// U7: zero formats as both pad digits.
check(m, "286ee-zero", 0, 0, 0x30, 0x30, 0x13, 1);

print("286ee ok: four indices, clamp, zero");
