// diff_machine.rhai - ROM-vs-C differential for the setup-machine
// leaves and the two BIOS entries they use: $383A as bios_tpoke,
// $31D0 as bios_vinit, $12174, $17044, $28C7E and $28580. Stages
// sentinels in every region each one writes, calls the entry, and
// asserts what changed and what did not. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_machine.rhai \
//     --machine marblemadness <roms>
//
// $28CA6 and $11428 are not here: both end in a $28DEA frame wait
// that cannot complete under a plant, for the reasons
// diff_10504.rhai sets out at length and project-sisyphus-fjs6
// tracks. Their own loops are pinned in the host suite.
//
// One budget note: nothing pets the watchdog while the CPU is
// parked in a plant and it fires after about eight frames, so a
// script gets roughly eight runs. This one uses six.

import "mach" as h;

const VID = 0xA03000;
const PLAY = 0xA00000;
const SENT = 0x2525;

let vectors = 0;

// $383A: one word, by flat index from the text base.
h::budget(m, 60);
for k in 0..0x20 {
    h::poke16(m, 0xA03000 + k * 2, 0x2525);
}
h::arm_trap(m);
h::plant(m, 0x401280, 0x383A, "383a-0", 30, [0, 0x1234]);
if h::rd16(m, 0xA03000) != 0x1234 {
    throw "383a index 0: wrote " + h::rd16(m, 0xA03000);
}
if h::rd16(m, 0xA03002) != 0x2525 {
    throw "383a index 0 disturbed the next cell";
}
h::plant(m, 0x401280, 0x383A, "383a-3", 30, [3, 0xABCD]);
if h::rd16(m, 0xA03006) != 0xABCD {
    throw "383a index 3 should land at +6, not " +
        h::rd16(m, 0xA03006);
}
// Only the low word of the second argument is taken: $383E reads
// sp+10, not sp+8.
h::plant(m, 0x401280, 0x383A, "383a-hi", 30, [5, 0x11112222]);
if h::rd16(m, 0xA0300A) != 0x2222 {
    throw "383a took " + h::rd16(m, 0xA0300A) +
        ", so it read more than the low word";
}
vectors += 4;

// $12174: 2048 longs from the playfield base. Spot-checked at
// both ends and one past, since reading 2048 longs through the
// script would cost more than it proves.
h::budget(m, 60);
for k in 0..8 {
    h::poke32(m, 0xA00000 + k * 4, 0xA5A5A5A5);
}
h::poke32(m, 0xA00000 + 2047 * 4, 0xA5A5A5A5);
h::poke32(m, 0xA00000 + 2048 * 4, 0xA5A5A5A5);
h::arm_trap(m);
h::plant(m, 0x401280, 0x12174, "12174", 30, []);
for k in 0..8 {
    if h::rd32(m, 0xA00000 + k * 4) != 0 {
        throw "12174 left long " + k + " set";
    }
}
if h::rd32(m, 0xA00000 + 2047 * 4) != 0 {
    throw "12174 stopped short of 2048 longs";
}
if h::rd32(m, 0xA00000 + 2048 * 4) != 0xA5A5A5A5 {
    throw "12174 ran past 2048 longs";
}
vectors += 3;

// $17044: six rows of twenty words from the ROM table at $19F04
// into $A00116, the destination stepping $80 a row. The expected
// words come off the board's own ROM.
h::budget(m, 60);
for k in 0..0x200 {
    h::poke16(m, 0xA00116 + k * 2, 0x2525);
}
h::arm_trap(m);
h::plant(m, 0x401280, 0x17044, "17044", 30, []);
for r in 0..6 {
    for k in 0..20 {
        let want = h::rd16(m, 0x19F04 + (r * 20 + k) * 2);
        let got = h::rd16(m, 0xA00116 + r * 0x80 + k * 2);
        if got != want {
            throw "17044 row " + r + " word " + k + " is " + got +
                " want " + want;
        }
    }
    // The twenty words move $28; the $58 added after them is what
    // makes the row stride $80, and the gap between is untouched.
    if h::rd16(m, 0xA00116 + r * 0x80 + 40) != 0x2525 {
        throw "17044 wrote into the gap after row " + r;
    }
}
if h::rd16(m, 0xA00116 + 6 * 0x80) != 0x2525 {
    throw "17044 ran past six rows";
}
vectors += 8;

// $31D0: the text-layer and BIOS-cell init. The mode it picks is
// decided by ROM the script cannot change - the config byte at
// $10072 and the signature word at $10000 - so the expectation is
// computed from those rather than asserted flat.
h::budget(m, 60);
for k in 0..0x20 {
    h::poke16(m, 0xA03000 + k * 2, 0x2525);
}
h::poke16(m, 0xA03EFE, 0x2525);
h::poke16(m, 0xA03F00, 0x2525);
for c in [0x401F00, 0x401F3A, 0x401F02, 0x401F3C, 0x401F3E] {
    h::poke16(m, c, 0x5A5A);
}
for i in 0..4 {
    h::poke32(m, 0x401F04 + i * 4, 0xA5A5A5A5);
    h::poke8(m, 0x401F1C + i, 0x77);
}
h::poke16(m, 0x401F42, 0x5A5A);
h::arm_trap(m);
let cfg = m.read(0, 0x10072);
let sig = h::rd16(m, 0x10000);
h::plant(m, 0x401280, 0x31D0, "31d0", 30, []);
let want_mode = if sig != 0x4EF9 { 0 } else if cfg != 0 { 1 } else { 0 };
if h::rd16(m, 0x401F42) != want_mode {
    throw "31d0: mode is " + h::rd16(m, 0x401F42) + " want " +
        want_mode + " - config byte " + cfg + ", signature " + sig;
}
for c in [0x401F00, 0x401F3A, 0x401F02, 0x401F3C, 0x401F3E] {
    if h::rd16(m, c) != 0 {
        throw "31d0 left " + c + " set";
    }
}
for i in 0..4 {
    if h::rd32(m, 0x401F04 + i * 4) != 0 {
        throw "31d0 left slot " + i + " set";
    }
    if m.read(0, 0x401F1C + i) != 0 {
        throw "31d0 left flag byte " + i + " set";
    }
}
if h::rd16(m, 0xA03000) != 0 || h::rd16(m, 0xA03EFE) != 0 {
    throw "31d0 did not blank the whole text layer";
}
if h::rd16(m, 0xA03F00) != 0x2525 {
    throw "31d0 ran past the end address";
}
vectors += 12;

// $28C7E: blank the text from a row on, one cell at a time. Row
// 29 is the sharp case: it starts at cell $740 and the cell
// before it keeps its sentinel.
h::budget(m, 60);
for k in 0..0x800 {
    h::poke16(m, 0xA03000 + k * 2, 0x2525);
}
h::arm_trap(m);
h::plant(m, 0x401280, 0x28C7E, "28c7e-29", 30, [29]);
if h::rd16(m, 0xA03000 + 29 * 64 * 2) != 0 {
    throw "28c7e row 29 did not clear its own first cell";
}
if h::rd16(m, 0xA03000 + (29 * 64 - 1) * 2) != 0x2525 {
    throw "28c7e row 29 reached back into row 28";
}
if h::rd16(m, 0xA03000 + 1919 * 2) != 0 {
    throw "28c7e row 29 did not reach the last cell";
}
if h::rd16(m, 0xA03000 + 1920 * 2) != 0x2525 {
    throw "28c7e ran past cell 1919";
}
vectors += 4;

// $28580: the init again, then four descriptors pointed at their
// string buffers.
h::budget(m, 60);
for c in [0x400412, 0x40041E, 0x40042A, 0x400436] {
    h::poke32(m, c, 0xA5A5A5A5);
}
h::poke16(m, 0x401F42, 0x5A5A);
h::arm_trap(m);
h::plant(m, 0x401280, 0x28580, "28580", 30, []);
for c in [[0x400412, 0x4006AC], [0x40041E, 0x4006D0],
          [0x40042A, 0x4006E2], [0x400436, 0x4006F4]] {
    let got = h::rd32(m, c[0]);
    if got != c[1] {
        throw "28580: cell " + c[0] + " holds " + got + " want " +
            c[1];
    }
}
if h::rd16(m, 0x401F42) != want_mode {
    throw "28580 did not run the text-layer init first";
}
vectors += 5;

h::check_clean(m, "machine");
print("machine ok: " + vectors + " vectors - $383A's flat index " +
      "and low word, $12174's 2048 longs, $17044's six rows and " +
      "$80 stride, $31D0's mode rule and clears, $28C7E's row " +
      "start, and $28580's four descriptors");
