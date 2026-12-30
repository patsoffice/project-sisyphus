// diff_2bc5c.rhai - ROM-vs-C differential for $2BC5C, the bank
// select sequencer, ported as sis_2bc5c. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_2bc5c.rhai \
//     --machine marblemadness <roms>
//
// One flag word in, one word out. It masks interrupts, reads
// the window at $080000 and $086984 in an order its flag bits
// choose, hands bits 2 and 3 to $2FF40 when bit 4 is set, reads
// $80080 plus bits 5 and 6, and unmasks on the way out.
//
// A READ-WATCH WITNESSES ALL OF IT. This file used to say that
// bits 0, 1 and 7 add reads of a dead window that "no script,
// and no C port, can tell whether they happened", and asserted
// around them. That is false: m.watch(addr, "read") reports
// every access to the window with its address, so the whole
// sequence is observable and J5 below compares it call for call.
// Reading the window's CONTENTS back is what tells you nothing -
// it answers $FFFF - and that is as far as the old note got.
//
// It matters because the sequence is the routine. The PAL has no
// data pins, so each access is a command; a port that drops one
// agrees on every value this file checked before J5 existed and
// is still wrong on the board.
//
// The rest is still asserted and still real: the argument handed
// to $2FF40, the one bit that decides whether it is called at
// all, D2 coming back intact, and the interrupt level on
// return.
//
// IT RETURNS AT LEVEL 0, NOT THE LEVEL IT WAS CALLED AT. The
// tail is a plain `move #$2000,SR`, so a caller at level 7 is
// handed back an unmasked machine. J0 enters at $2700 and
// checks for $2000, which is the opposite of what $2FFB8 does
// two routines along and easy to port the other way round.
//
// $2FF40's ARGUMENT IS BITS 2 AND 3 SHIFTED DOWN, not the flag
// word: J2 sets both so that a port passing the word, or
// shifting the wrong way, lands somewhere else.
//
// IT RUNS BOTH LEGS. This file used to run whatever machine
// --machine bound, which is the stock set, so every expectation
// below was asserted against Atari's own routine and would have
// passed whatever a port did. Now each vector runs on Atari's
// ROM and on the patched image and both must agree with the
// expectation, so the numbers are transcribed from the ROM AND
// checked against it.
//
// THE ANSWER'S HIGH HALF IS NOT ASSERTED, and that is deliberate
// rather than an oversight. The ROM's `moveq #$60,D0` two
// instructions before the final `move.w (A0),D0` leaves the high
// half zero; our port reaches the same `move.w` with whatever
// was in D0, so the longs differ while the words agree. Nothing
// reads either: $1AD54 hands D0 straight on and $1A53A, its one
// caller, never looks at it. Asserting a high half nobody reads
// would pin our codegen, not Atari's behavior.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Enter at level 7 with D2 staged, run to the trap, and hand
// back the answer, D2 and the SR.
fn seq(m, flags, label) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, flags);
    m.set_reg(0, "d2", 0x5A5A5A5A);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x2BC5C);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    [m.regs(0)["D0"] & 0xFFFF, m.regs(0)["D2"], m.regs(0)["SR"] & 0x0700]
}

// The same, stopping at $2FF40 to read the argument it was
// handed, then stepping over it.
//
// THE STOP IS PER LEG SINCE $2FF40 WAS SUBSTITUTED. Our sis_bank_select
// calls sis_bank_write_at by symbol, so the ROM entry at $2FF40 is
// never fetched on the ported leg and a breakpoint there runs to the
// trap instead: "took an exception before reaching $02FF40" is what
// that looks like, and it says nothing about the argument this vector
// is for. The entry is where the stack still holds [return, argument]
// on either side.
fn seq_to_copy(m, ported, flags, label) {
    let stop = if ported {
        m.address(0, "sis_bank_write_at")
    } else {
        0x2FF40
    };
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, flags);
    m.set_reg(0, "d2", 0x5A5A5A5A);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x2BC5C);
    m.run_until(0, [stop], 20000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let arg = h::rd32(m, sp + 4);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    arg
}

fn boot(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    h::arm_trap(mm);
    mm
}

let names = ["rom", "ours"];

// J5: the access sequence itself, for twelve flag words chosen so
// that every arm fires and every arm is also skipped. The
// expected lists are transcribed from $2BC68 through $2BCBC; both
// legs must produce them, so a wrong list condemns the port and
// not the transcription.
//
// $2FF40's own accesses do not appear: it WRITES $87A48 + n * 2
// and these watches are reads. Its argument is J1 through J3's
// business.
let plan = [
    [0x00, "$80000 $80080"],
    [0x01, "$80000 $86984 $80080"],
    [0x02, "$80000 $80000 $80080"],
    [0x80, "$80000 $80000 $80080"],
    [0x03, "$80000 $86984 $80000 $80080"],
    [0x83, "$80000 $86984 $80000 $80000 $80080"],
    [0x20, "$80000 $800a0"],
    [0x40, "$80000 $800c0"],
    [0x60, "$80000 $800e0"],
    [0xE3, "$80000 $86984 $80000 $80000 $800e0"],
    // THE LAST TWO SET BIT 4, and a teeth run is why. Bit 4 adds no
    // read of its own - $2FF40 writes - so every word above leaves it
    // clear, and with it clear a bank mask widened from $60 to $70
    // selects exactly the same four addresses and no vector moves.
    // These two put a set bit 4 under the mask.
    [0x30, "$80000 $800a0"],
    [0x50, "$80000 $800c0"],
];

// A FRESH MACHINE PER VECTOR, because a watch does not survive
// what the shared legs have already done to them: armed on a leg
// that has run J0 through J4 the hit list comes back empty,
// which is indistinguishable from a port that performs no
// accesses at all. Opening per vector is slower and says what it
// means.
fn reads_of(set, elf, flags) {
    let m = open_lenient("marblemadness", set);
    if elf { m.load_elf("build/rom3.elf"); }
    h::arm_trap(m);
    m.watch(0x080000, "read");
    m.watch(0x086984, "read");
    m.watch(0x080080, "read");
    m.watch(0x0800A0, "read");
    // $800B0 IS WATCHED THOUGH NOTHING SHOULD READ IT: it is where a
    // bank mask of $70 sends flags $30, and watching it turns that
    // failure from a short list into a named wrong address.
    m.watch(0x0800B0, "read");
    m.watch(0x0800C0, "read");
    m.watch(0x0800E0, "read");
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, flags);
    m.set_reg(0, "d2", 0x5A5A5A5A);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x2BC5C);
    m.run_until(0, 0x400160, 20000);
    let got = "";
    for x in m.hits() { got += "$" + x.addr.to_hex() + " "; }
    // TRIM IN PLACE AND RETURN THE VARIABLE. Rhai's String::trim
    // mutates and answers unit, so `got.trim()` as the last
    // expression returns nothing at all and every comparison below
    // reports an empty read list: a port that performs no accesses
    // and a helper that forgot to return look identical.
    got.trim();
    got
}

for i in 0..2 {
    for row in plan {
        let set = if i == 1 {
            "build/romset-mod"
        } else {
            "build/romset-stock"
        };
        let got = reads_of(set, i == 1, row[0]);
        if got != row[1] {
            throw names[i] + " j5 flags $" + row[0].to_hex()
                  + ": window reads " + got + ", want " + row[1];
        }
        vectors += 1;
    }
}

print("j5 ok: the access sequence agrees for 12 flag words");

let legs = [boot(false), boot(true)];

// J0: no flags at all. The window is dead, so the answer is 0,
// and the two things that are real: D2 comes back and the
// machine comes back UNMASKED from a masked call.
for i in 0..2 {
    let r0 = seq(legs[i], 0, "j0 " + names[i]);
    want(r0[0], 0, names[i] + " j0 a dead window answers 0");
    want(r0[1], 0x5A5A5A5A, names[i] + " j0 and D2 comes back intact");
    want(r0[2], 0x0000, names[i] + " j0 returns at level 0, not 7");
    vectors += 3;
}
print("j0 ok");

// J1: bit 4 alone calls $2FF40 with 0, bits 2 and 3 being
// clear.
for i in 0..2 {
    want(seq_to_copy(legs[i], i == 1, 0x10, "j1 " + names[i]), 0, names[i] + " j1 bit 4 calls $2FF40 with 0");
    vectors += 1;
}
print("j1 ok");

// J2: bits 2 and 3 become the argument, shifted down to 3. A
// port handing over the flag word would pass $1C.
for i in 0..2 {
    want(seq_to_copy(legs[i], i == 1, 0x1C, "j2 " + names[i]), 3, names[i] + " j2 bits 2 and 3 shift down");
    vectors += 1;
}
print("j2 ok");

// J3: bit 2 alone is 1, which tells the shift from a mask.
for i in 0..2 {
    want(seq_to_copy(legs[i], i == 1, 0x14, "j3 " + names[i]), 1, names[i] + " j3 bit 2 alone is 1");
    vectors += 1;
}
print("j3 ok");

// J4: the bits that only pick window addresses leave the answer
// and the register discipline alone, every one of them set.
for i in 0..2 {
    let r4 = seq(legs[i], 0xE3, "j4 " + names[i]);
    want(r4[0], 0, names[i] + " j4 the read-only bits change no answer");
    want(r4[1], 0x5A5A5A5A, names[i] + " j4 and D2 still comes back");
    want(r4[2], 0x0000, names[i] + " j4 and the level still drops");
    vectors += 3;
}
print("j4 ok");


print("diff_2bc5c: " + vectors + " vectors ok");
