// diff_29cce.rhai - the two-leg differential for $29CCE, the walk
// over the 25 drive records at $400A9C.
//
// TWO LEGS BECAUSE EVERY CARTRIDGE CALLEE IS OURS NOW, $2648C
// included since sis_restore_point - no vector here reaches the
// race's end that calls it, and diff_collide_leaves plants it
// instead. So the ported leg runs C the whole way down: the
// stock leg plants Atari's $29CCE on the unmodified set and the
// ported leg plants sis_proxwalk on the patched one, and the vectors
// below run twice against the same fixtures.
//
// `make audit` is what requires this: a differential for a
// substituted routine that opens only the stock set compares Atari
// with Atari and cannot fail on anything the port got wrong.
//
// No boot is needed or wanted: reset RAM is the clean slate and each
// vector touches only its fixture, the stack, and the live globals.
// $29CCE takes the slot long at (A6+8), and the stock leg's entry is
// its address while the ported leg's is the symbol.
//
// WHAT THE VECTORS COVER: the $10, $17 and $18 marks, the $05 metric
// pair, the $0B and $0D steering folds (exact divs.w quotients), the
// $0C negated projection with its $20FAA plant, the $12 player arm,
// the continue-set proof that a zero cls does NOT end the walk, the
// break-to-epilogue fold, the $2D ground equality, and the two
// membership cues. The $2648C arm stays host-tested: it wants two
// live slots and the entry table, which has no live-RAM shortcut.

import "mach" as h;
import "../../build/memmap" as mm;

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const REC = 0x400A9C;

// WHICH COPY OF A FRAME LIST TO POKE. Our code carries these as C
// arrays, so a bare $22016 would land in Atari's copy, which the port
// never reads: the poke would do nothing and the arm would pass for the
// wrong reason. Atari's leg still wants Atari's address.
// THE KEY IS THE CELL NAME, not either address: the caller asks for a
// list by name, the map answers where Atari put it and the ELF where the
// linker put ours. Keying on Atari's address was what a sweep over this
// file could not tell from a value to be replaced.
fn framelist(m, ported, cell) {
    if !ported { return mm::at()[cell]; }
    return m.address(0, cell);
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    mm
}

// THE ENTRY IS THE WHOLE DIFFERENCE BETWEEN THE LEGS. Planting $29CCE
// on the patched set would land on the six-byte JMP and still reach
// our code, which is a slower way to run the same leg; planting the
// symbol says so.
fn entry_of(m, ported) {
    if ported {
        m.address(0, "sis_proxwalk")
    } else {
        0x29CCE
    }
}

fn want(got, exp, what) {
    if got != exp {
        throw "29cce " + what + ": got " + got + " want " + exp;
    }
}

// Call the entry with the slot long.
fn call_29cce(m, ported, slot) {
    h::plant(m, 0x400190, entry_of(m, ported), "29cce", 30, [slot]);
}

// Shared zeroing: the dispatcher reads the G69x
// snapshots, the G684/688 publish longs, the flag
// cells, and the slot words on every record.
fn zero_all(m) {
    h::poke16(m, 0x400690, 0);
    h::poke16(m, 0x400692, 0);
    h::poke16(m, 0x400694, 0);
    h::poke16(m, 0x400696, 0);
    h::poke16(m, 0x400698, 0);
    h::poke32(m, 0x400684, 0);
    h::poke32(m, 0x400688, 0);
    h::poke32(m, 0x40068C, 0);
    m.poke(0, 0x400666, 0);
    m.poke(0, 0x400668, 0);
    h::poke32(m, 0x400800, 0);
    h::poke32(m, 0x400800 + 4, 0);
    h::poke32(m, 0x400800 + 8, 0);
    h::poke32(m, 0x400800 + 0x0C, 0);
    h::poke32(m, 0x400800 + 0x10, 0);
    h::poke32(m, 0x400800 + 0x14, 0);
    m.poke(0, 0x400800 + 0x1A, 0);
    m.poke(0, 0x400800 + 0x36, 0);
    m.poke(0, 0x400800 + 0x56, 0);
    m.poke(0, 0x400800 + 0x57, 0);
    m.poke(0, 0x400800 + 0x58, 0);
    m.poke(0, 0x400800 + 0x59, 0);
    h::poke32(m, 0x400800 + 0x5A, 0);
    m.poke(0, 0x400800 + 0x60, 0);
    m.poke(0, 0x400800 + 0x19, 0);
    m.poke(0, 0x400A9C + 0x56 + 0x18, 0);
}

// Record 0 writer: the type, live, mode, position
// words, table long, and id byte the arms read.
fn poke_rec0(m, ty, live, mode, rc, r10, tab, id) {
    m.poke(0, 0x400A9C + 0x18, live);
    m.poke(0, 0x400A9C + 0x1F, ty);
    m.poke(0, 0x400A9C + 0x1A, mode);
    h::poke16(m, 0x400A9C + 0x0C, rc);
    h::poke16(m, 0x400A9C + 0x10, r10);
    h::poke32(m, 0x400A9C + 0x46, tab);
    m.poke(0, 0x400A9C + 0x19, id);
}

for ported in [false, true] {
    let m = leg(ported);
    let nv = 0;
    h::arm_trap(m);

    // 0x1A miss then 0x10 mark: the miss leaves +0x58 at 0,
    // and 0 in the continue set lets record 1 run. If 0
    // broke the loop, record 1 would never mark.
    zero_all(m);
    poke_rec0(m, 0x1A, 1, 0, 0, 0, 0, 0);
    m.poke(0, 0x400A9C + 0x56 + 0x18, 1);
    m.poke(0, 0x400A9C + 0x56 + 0x1F, 0x10);
    h::poke16(m, 0x400A9C + 0x56 + 0x0C, 8);
    h::poke16(m, 0x400A9C + 0x56 + 0x10, 8);
    call_29cce(m, ported, SLOT);
    if m.read(0, SLOT + 0x58) != 0x10 {
        throw "10: want +0x58 10";
    }
    if m.read(0, SLOT + 0x59) != 0xFF {
        throw "10: want +0x59 FF";
    }
    print("mark ok");

    // 0x17 mark on an exact tile column.
    zero_all(m);
    poke_rec0(m, 0x17, 1, 0, 0, 0, 0, 0);
    call_29cce(m, ported, SLOT);
    if m.read(0, SLOT + 0x58) != 0x17 {
        throw "17: want +0x58 17";
    }
    if m.read(0, SLOT + 0x59) != 0xFF {
        throw "17: want +0x59 FF";
    }
    print("mark17 ok");

    // 0x18 mark on an exact tile row.
    zero_all(m);
    poke_rec0(m, 0x18, 1, 0, 0, 0, 0, 0);
    call_29cce(m, ported, SLOT);
    if m.read(0, SLOT + 0x58) != 0x18 {
        throw "18: want +0x58 18";
    }
    if m.read(0, SLOT + 0x59) != 0xFF {
        throw "18: want +0x59 FF";
    }
    print("mark18 ok");

    // 0x05 metric hit sets both flag cells.
    zero_all(m);
    poke_rec0(m, 5, 1, 0, 0, 0, 0, 0);
    call_29cce(m, ported, SLOT);
    if m.read(0, 0x400666) != 1 {
        throw "05: want f666 1";
    }
    if m.read(0, 0x400668) != 1 {
        throw "05: want f668 1";
    }
    print("metric ok");

    // 0x0B steering: d6 = 20, a0y = -12 is far-clear and
    // mid-ring, so the fold adds 4096 * 4 to +0.
    zero_all(m);
    poke_rec0(m, 0x0B, 1, 1, 20, 0xFFF4,
              framelist(m, ported, "sis_anim_22016"), 0);
    call_29cce(m, ported, SLOT);
    if h::rd32(m, SLOT) != 0x4000 {
        throw "0B: want +0 4000";
    }
    if h::rd32(m, SLOT + 4) != 0 {
        throw "0B: want +4 0";
    }
    if m.read(0, SLOT + 0x58) != 0 {
        throw "0B: want +0x58 0";
    }
    print("steer0B ok");

    // 0x0D steering: d6 = -12, a0y = 20 folds the same
    // quotient into +4.
    zero_all(m);
    poke_rec0(m, 0x0D, 1, 1, 0xFFF4, 20,
              framelist(m, ported, "sis_anim_220a6"), 0);
    call_29cce(m, ported, SLOT);
    if h::rd32(m, SLOT) != 0 {
        throw "0D: want +0 0";
    }
    if h::rd32(m, SLOT + 4) != 0x4000 {
        throw "0D: want +4 4000";
    }
    print("steer0D ok");

    // 0x0C projection: the window table gives s6 = s18 = 0
    // and s16 = s17 = 3, the (1, 1) words pass both
    // windows, and the negated fold plants the $20FAA
    // script long.
    zero_all(m);
    m.poke(0, SLOT + 0x1A, 0);
    poke_rec0(m, 0x0C, 1, 2, 1, 1, 0, 0);
    h::poke32(m, 0x400A9C + 0x3E, 0x400A20);
    h::poke32(m, 0x400A20, 0x400A30);
    m.poke(0, 0x400A30 + 4, 0);
    m.poke(0, 0x400A30 + 5, 0);
    m.poke(0, 0x400A30 + 6, 0xFD);
    m.poke(0, 0x400A30 + 7, 0xFD);
    call_29cce(m, ported, SLOT);
    if h::rd32(m, SLOT) != 0xFFFD1780 {
        throw "0C: want +0 FFFD1780";
    }
    if h::rd32(m, SLOT + 4) != 0xFFFD1780 {
        throw "0C: want +4 FFFD1780";
    }
    // THE SCRIPT LONG IS A POINTER TO OUR ARRAY on the ported leg: the
    // operand the routine plants is relocated to sis_anim_caught, so
    // the two legs expect two addresses for the same list.
    if h::rd32(m, SLOT + 0x5A) != framelist(m, ported, "sis_anim_caught") {
        throw "0C: want +0x5A the caught list";
    }
    print("project ok");

    // 0x12 player arm on the live player-0 record. The
    // $3F50 snapshot skips the $1CD00 gate, the zeroed
    // tables miss the proximity scan, and the ground fold
    // reads zeroed extent cells.
    zero_all(m);
    h::poke16(m, 0x400690, 0);
    h::poke16(m, 0x400692, 0);
    h::poke16(m, 0x400694, 0x3F50);
    m.poke(0, 0x400A9C + 0x18, 1);
    m.poke(0, 0x400A9C + 0x1F, 0x12);
    m.poke(0, 0x400A9C + 0x1A, 0);
    h::poke16(m, 0x400A9C + 0x0C, 0);
    h::poke16(m, 0x400A9C + 0x10, 0);
    h::poke32(m, 0x400018, 0);
    h::poke32(m, 0x400018 + 4, 0);
    h::poke32(m, 0x400018 + 8, 0);
    h::poke32(m, 0x400018 + 0x0C, 0);
    h::poke32(m, 0x400018 + 0x10, 0);
    h::poke32(m, 0x400018 + 0x14, 0);
    m.poke(0, 0x400018 + 0x1A, 0);
    m.poke(0, 0x400018 + 0x36, 0);
    m.poke(0, 0x400018 + 0x56, 0);
    m.poke(0, 0x400018 + 0x57, 0);
    m.poke(0, 0x400018 + 0x58, 0);
    m.poke(0, 0x400018 + 0x59, 0);
    call_29cce(m, ported, 0x400018);
    if h::rd32(m, 0x400018 + 0x0C) != 0x20C0000 {
        throw "12: want +0x0C 20C0000";
    }
    if h::rd32(m, 0x400018 + 0x10) != 0x2640000 {
        throw "12: want +0x10 2640000";
    }
    if h::rd32(m, 0x400018 + 0x14) != 0 {
        throw "12: want +0x14 0";
    }
    if h::rd32(m, 0x400018) != 0x40000 {
        throw "12: want +0 40000";
    }
    if h::rd32(m, 0x400018 + 4) != 0 {
        throw "12: want +4 0";
    }
    if m.read(0, 0x400018 + 0x1A) != 3 {
        throw "12: want +0x1A 3";
    }
    if m.read(0, 0x400018 + 0x36) != 0 {
        throw "12: want +0x36 0";
    }
    print("player ok");

    // Break and epilogue fold: the 0x0D center plants id 5,
    // which is outside the continue set, so record 1 never
    // runs; the set flag folds the publish long into +0x0C
    // and negates +0.
    zero_all(m);
    m.poke(0, SLOT + 0x58, 0x10);
    m.poke(0, 0x400666, 1);
    h::poke32(m, 0x400684, 0x11111111);
    h::poke32(m, SLOT, 5);
    h::poke32(m, SLOT + 4, 6);
    h::poke32(m, SLOT + 0x10, 0x22222222);
    poke_rec0(m, 0x0D, 1, 1, 0xFFF4, 5,
              framelist(m, ported, "sis_anim_220a6"), 0x05);
    m.poke(0, 0x400A9C + 0x56 + 0x18, 1);
    m.poke(0, 0x400A9C + 0x56 + 0x1F, 0x10);
    h::poke16(m, 0x400A9C + 0x56 + 0x0C, 8);
    h::poke16(m, 0x400A9C + 0x56 + 0x10, 8);
    call_29cce(m, ported, SLOT);
    if m.read(0, SLOT + 0x58) != 0x05 {
        throw "brk: want +0x58 05";
    }
    if m.read(0, SLOT + 0x1A) != 10 {
        throw "brk: want +0x1A 10";
    }
    if m.read(0, SLOT + 0x57) != 0x20 {
        throw "brk: want +0x57 20";
    }
    if h::rd32(m, SLOT + 0x0C) != 0x11111111 {
        throw "brk: want +0x0C 11111111";
    }
    if h::rd32(m, SLOT) != 0xFFFFFFFB {
        throw "brk: want +0 FFFFFFFB";
    }
    if h::rd32(m, SLOT + 0x10) != 0x22222222 {
        throw "brk: want +0x10 kept";
    }
    if h::rd32(m, SLOT + 4) != 6 {
        throw "brk: want +4 kept";
    }
    print("break ok");

    // THE SIXTEEN WINDOW FAMILIES, probed on all four edges. Each of
    // these arms is a tile window and two stores and they differ in
    // nothing but their two spans, which makes a mistyped span the
    // most likely error in the whole routine and the hardest to see:
    // every one of them reads correct.
    //
    // THE EXPECTED SPANS ARE REFEREED BY ATARI'S LEG. A span written
    // from the port rather than the ROM fails on the stock leg here,
    // which is the one direction that matters: the table cannot agree
    // with a wrong port, because leg 0 never runs the port.
    //
    // Each row is [flavor, span_x, span_y, needs_ground]. The probes
    // are the far corner inside (marks), one tile past it on each
    // axis (does not), and one tile before the origin (does not), so
    // a span wrong by one in either direction fails.
    let windows = [
        [0x10, 0x10, 0x0E, false],
        [0x32, 0x04, 0x02, false],
        [0x33, 0x02, 0x04, false],
        [0x34, 0x08, 0x0B, false],
        [0x35, 0x03, 0x08, false],
        [0x36, 0x06, 0x03, false],
        [0x37, 0x02, 0x03, false],
        [0x2D, 0x14, 0x0E, true],
        [0x2E, 0x02, 0x03, true],
        [0x2F, 0x0A, 0x14, true],
        [0x30, 0x13, 0x09, true],
        [0x31, 0x02, 0x06, true],
        [0x38, 0x14, 0x0E, true],
        [0x39, 0x0C, 0x0E, true],
        [0x3A, 0x04, 0x02, true],
        [0x3B, 0x02, 0x03, true],
    ];

    for w in windows {
        let flavor = w[0];
        let sx = w[1];
        let sy = w[2];
        let gnd = w[3];

        // The four corners of the probe: inside, past x, past y, and
        // before the origin on x.
        let probes = [
            [sx - 1, sy - 1, flavor],
            [sx, sy - 1, 0],
            [sx - 1, sy, 0],
            [-1, sy - 1, 0],
        ];

        for p in probes {
            // NINETY-SEVEN PLANTS IN ONE LEG AND NOTHING PETS THE
            // WATCHDOG, so the board resets itself around frame 8 and
            // takes the trap cell with it. budget() recycles before
            // staging, which is the only order that works: a reset
            // after staging wipes the fixture.
            h::budget(m, 5);
            zero_all(m);
            poke_rec0(m, flavor, 1, 0, p[0] * 8, p[1] * 8, 0, 0);
            // THE GROUND LONGS ARE STAGED EQUAL FOR EVERY ROW, not
            // only the gated ones: a row that gained a ground test it
            // should not have would then still mark, and the
            // mismatch vector below is what catches the other way.
            h::poke32(m, REC + 0x14, 0x12345678);
            h::poke32(m, SLOT + 0x14, 0x12345678);
            call_29cce(m, ported, SLOT);
            want(m.read(0, SLOT + 0x58), p[2],
                 "window " + flavor + " at " + p[0] + "," + p[1]);
            nv += 1;
        }

        if gnd {
            h::budget(m, 5);
            // A GROUND LONG THAT DIFFERS IN ITS FRACTION ALONE. The
            // ROM compares all four bytes at $2AEAC and its eight
            // siblings, so a port comparing only the whole part marks
            // here and Atari does not.
            zero_all(m);
            poke_rec0(m, flavor, 1, 0, 0, 0, 0, 0);
            h::poke32(m, REC + 0x14, 0x12345678);
            h::poke32(m, SLOT + 0x14, 0x12345679);
            call_29cce(m, ported, SLOT);
            want(m.read(0, SLOT + 0x58), 0,
                 "window " + flavor + " ground fraction");
            nv += 1;
        } else {
            h::budget(m, 5);
            // AND THE MIRROR: an ungated row marks with the grounds
            // apart, which is what fails if a ground test were added
            // to one that has none.
            zero_all(m);
            poke_rec0(m, flavor, 1, 0, 0, 0, 0, 0);
            h::poke32(m, REC + 0x14, 0x12345678);
            h::poke32(m, SLOT + 0x14, 0x7EDCBA98);
            call_29cce(m, ported, SLOT);
            want(m.read(0, SLOT + 0x58), flavor,
                 "window " + flavor + " ungated");
            nv += 1;
        }
    }

    // THE FIVE REMAINING EDGES. Each raises its own flag whenever the
    // window is met and the OTHER one only when the marble is leaving
    // through one end with the velocity carrying it out, which is what
    // keeps a marble rolling along an edge from being reflected into
    // it. The dormant set covered $05 and $1A; these are $1B through
    // $1F, and each is probed three ways: the plain window, the near
    // end with the velocity outward, and the near end with it inward.
    //
    // Each row is [flavor, dx, dy, which flag is unconditional,
    // vx, vy, whether the second flag is expected].
    let edges = [
        // THE FOURTH COLUMN IS THE UNCONDITIONAL FLAG: 0 when it is
        // the x one and 1 when it is the y one, which is the opposite
        // of the conditional axis named in each comment.
        //
        // $1B: window dx in (-8, 0x20), dy in (-12, 0). The x flag is
        // conditional and the near end is dx in (-8, 0).
        [0x1B, 4, -4, 1, 0, 0, false],
        [0x1B, -4, -4, 1, -1, 0, true],
        [0x1B, -4, -4, 1, 1, 0, false],
        [0x1B, 0x1C, -4, 1, 1, 0, true],
        // $1C: dx in (-8, 0x20), dy in (-8, 4).
        [0x1C, 4, 0, 1, 0, 0, false],
        [0x1C, -4, 0, 1, -1, 0, true],
        [0x1C, 0x1C, 0, 1, 1, 0, true],
        // $1D: dy in (-8, 0x20), dx in (-8, 4); the y flag is
        // conditional here and the x one unconditional.
        [0x1D, 0, 4, 0, 0, 0, false],
        [0x1D, 0, -4, 0, 0, -1, true],
        [0x1D, 0, 0x1C, 0, 0, 1, true],
        // $1E: the long edge, dx in (-12, 0x5E) with the inner ends at
        // (-12, -4) and (0x56, 0x5E).
        [0x1E, 0x20, -4, 1, 0, 0, false],
        [0x1E, -8, -4, 1, -1, 0, true],
        [0x1E, 0x5A, -4, 1, 1, 0, true],
        [0x1E, 0x5A, -4, 1, -1, 0, false],
        // $1F: the long edge on the other axis.
        [0x1F, -4, 0x20, 0, 0, 0, false],
        [0x1F, -4, -8, 0, 0, -1, true],
        [0x1F, -4, 0x50, 0, 0, 1, true],
    ];

    for e in edges {
        h::budget(m, 5);
        zero_all(m);
        poke_rec0(m, e[0], 1, 0, e[1], e[2], 0, 0);
        h::poke32(m, SLOT, e[4]);
        h::poke32(m, SLOT + 4, e[5]);
        // THE SENTINEL IS WHAT MAKES THE RESTORE VISIBLE. zero_all
        // leaves sis_save_x and sis_save_y at zero and the position
        // pair at zero too, so a raised flag would write zero over
        // zero and no probe below could fail. The pair is staged
        // non-zero and the saves left at zero instead.
        h::poke32(m, SLOT + 0x0C, 0x55550000);
        h::poke32(m, SLOT + 0x10, 0x55550000);
        call_29cce(m, ported, SLOT);
        // THE EPILOGUE CONSUMES THE FLAGS, so what the vector reads is
        // the position pair rather than the cells: a raised x flag put
        // sis_save_x back into +$0C and negated +$0, and the saves are
        // zero here, so the mark is a zeroed position long.
        let uncond = if e[3] == 0 { SLOT + 0x0C } else { SLOT + 0x10 };
        let cond = if e[3] == 0 { SLOT + 0x10 } else { SLOT + 0x0C };
        want(h::rd32(m, uncond), 0,
             "edge " + e[0] + " at " + e[1] + "," + e[2] + " uncond");
        nv += 1;
        if e[6] {
            want(h::rd32(m, cond), 0,
                 "edge " + e[0] + " at " + e[1] + "," + e[2] + " cond");
        } else {
            want(h::rd32(m, cond), 0x55550000,
                 "edge " + e[0] + " at " + e[1] + "," + e[2] + " no cond");
        }
        nv += 1;
    }

    print("diff_29cce leg " + ported + " ok: " + nv + " probes");
}
