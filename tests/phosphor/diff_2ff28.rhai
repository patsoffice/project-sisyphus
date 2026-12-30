// diff_2ff28.rhai - ROM-vs-C differential for $2FF28, $2FF40 and
// $2FFB8, the three bank switchers. All three are ports now:
// sis_bank_write, sis_bank_write_at and sis_bank_read. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_2ff28.rhai \
//     --machine marblemadness <roms>
//
// THESE THREE EXIST FOR THEIR ADDRESSES, NOT THEIR DATA. Each
// touches the window at $080000: $2FF28 copies one word from
// $87A28 to $87A48, $2FF40 copies it to $87A48 plus twice its
// argument, and $2FFB8 reads $080000 and answers the word at
// $80080 plus the argument times 32. To the CPU the word moves
// are plain moves, and the destination is not RAM, so what is
// observable from here is the shape: a clean return, the
// registers each one promises to keep, and $2FFB8's answer.
//
// WHY $2FF40 CANNOT BE PORTED, which is the one fact this file is
// here to keep. Run `disasm slapstic-trace` over a boot and exactly
// one address OUTSIDE the window moves the slapstic's FSM: $2FF5A,
// thirty-six times, always active -> alt-valid. $2FF5A is inside
// $2FF40 - it is that routine's OWN instruction prefetch, which the
//68010 issues while executing $2FF54. The alt-select that follows,
// the $87A28 read and the $87A4A write, only commits out of
// alt-valid. So the routine's ADDRESS is part of its behavior: move
// the code and the unlock never arms, every later bank read answers
// from whichever bank was already gated in, and the boot dies in
// sis_tsearch at frame 326 looking for a terrain class the table it
// can see does not hold. J6 is what fails if anyone substitutes it.
//
// $2FF28 AND $2FF40 BOTH SAVE A2 THROUGH A0 and restore it on the
// way out, which is the only register either of them is careful
// with. Each also leaves its argument in D0 - $2FF2A loads the word
// and $2FF28 never uses it, $2FF52 doubles it to build the index -
// and nothing in the game reads either value. OUR $2FF28 IS VOID
// for that reason, so J0 no longer asks it for the argument back;
// J1 still does ask $2FF40, because that one is Atari's own code on
// both legs.
//
// $2FFB8 MASKS INTERRUPTS AND PUTS THE OLD SR BACK, so the
// level it was called at survives the call. J4 enters at level
// 6 and checks it comes back at level 6, which a port that
// restored a constant $2700 would fail.
//
// $2FFB8's INDEX IS A WORD: the argument is shifted left five
// in a long but used as the low word, so the answer wraps every
// $800 arguments rather than running off the table.

import "mach" as h;

// OUR CHIPS AND NOT ATARI'S. Without this the script runs the
// implicit --machine set, which is the genuine ROM with no entry
// patches, and every plant below would compare Atari's code with
// Atari's own. That is how this file sat for as long as the three
// routines were unported: harmless while nothing was ours, and
// silently vacuous the moment they were.
let m = open_lenient("marblemadness", "build/romset-mod");
// The ELF comes with it so J6 can resolve the selector symbols: the
// fragments' org is the thing that file is proven at, and checking it
// in the booted image is what catches a stale ELF beside a fresh ROM.
m.load_elf("build/rom3.elf");

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Call one of the switchers with A2 staged, and hand back A2
// and D0 as the call left them.
fn switch_call(m, entry, arg, label) {
    h::budget(m, 0);
    m.set_reg(0, "a2", 0x401234);
    h::plant(m, 0x401280, entry, label, 20000, [arg]);
    [m.regs(0)["A2"], m.regs(0)["D0"] & 0xFFFF]
}

h::arm_trap(m);

// J6: THE SELECTORS ARE WHERE THEY WERE PROVEN. This vector used to
// assert the opposite of what it asserts now - that $2FF40 was still
// Atari's, because "a relocated copy silently stops switching banks".
// The mechanism it named was right and slapstic-trace confirms it to
// the address, 2FF54@2FF5A active -> alt-valid. What it got wrong was
// treating the address as a barrier rather than a parameter.
//
// SO THE CHECK BECOMES THE PARAMETER. src/slapswitch.S is proven at
// one org and nowhere else; rom3.ld asserts that at link time, and
// this asserts it in the image that actually booted, which is what
// catches a stale ELF beside a fresh ROM. The four entries must also
// be the four SELECTORS: each names $87A28 for the valid address and
// $87A48 + N * 2 for the select, which is $2FF40's own index. A
// regenerated block that lost the indexing would still link.
//
// FIRST, AND NOT LAST, so the failure names the cause rather than
// surfacing as a bank that went somewhere else.
let org = m.address(0, "sis_slapswitch_org");
for n in 0..4 {
    let at = m.address(0, "sis_slap_sel" + n);
    if at == () || at == 0 {
        throw "j6: sis_slap_sel" + n + " did not resolve in rom3.elf";
    }
    // lea (0x00087A28).l,a0 then lea ($87A48 + n*2).l,a1.
    want(h::rd16(m, at), 0x41F9, "j6 sel" + n + " opens with lea a0");
    want(h::rd32(m, at + 2), 0x87A28,
         "j6 sel" + n + " takes $87A28 as the valid address");
    want(h::rd16(m, at + 6), 0x43F9, "j6 sel" + n + " then lea a1");
    want(h::rd32(m, at + 8), 0x87A48 + n * 2,
         "j6 sel" + n + " selects $87A48 plus twice " + n);
    vectors += 1;
}
if org == () || org < 0x30000 || org > 0x4FFFF {
    throw "j6: sis_slapswitch_org is $" + org.to_hex() +
        ", outside ROM3 - the fragments cannot be where they were proven";
}
want(m.address(0, "sis_slap_sel0"), org,
     "j6 the block starts at the org it was proven at");
vectors += 1;
print("j6 ok");

// J0: $2FF28 returns cleanly and gives A2 back. NO D0 HERE: this
// one is our C and it is void, so what the register holds is
// whatever GCC left. What the routine DOES is in J5.
let r0 = switch_call(m, 0x2FF28, 0x1234, "j0");
want(r0[0], 0x401234, "j0 $2FF28 restores A2");
vectors += 1;
print("j0 ok");

// J1: so does $2FF40, whose argument only moves the address it
// writes to, never a register the caller keeps. Our port preserves
// MORE than Atari's does - the fragments clobber d0, a0 and a1 and
// leave a2 alone, where the ROM works through a2 - so this still
// holds and would catch a fragment that spilled into the caller's.
let r1 = switch_call(m, 0x2FF40, 0, "j1");
want(r1[0], 0x401234, "j1 $2FF40 restores A2");
let r2 = switch_call(m, 0x2FF40, 2, "j1b");
want(r2[0], 0x401234, "j1 and still does with an argument");
vectors += 1;
print("j1 ok");

// THE DOUBLING IS NO LONGER CHECKED HERE, and the reason is worth
// stating rather than quietly dropping. This vector used to read D0
// back as $20 for an argument of $10, because the ROM computes the
// index at run time and leaves it there, and the comment said "a port
// that wrote the base plus the argument fails here and nowhere else".
// That proxy is gone: our port BAKES the index into each fragment's
// own `lea`, so there is no register holding it and no run-time
// doubling to observe. The destination is inside the window and reads
// back as open bus, so the write itself was never directly visible.
//
// WHERE IT WENT. J6 checks the index statically, asserting that
// sis_slap_selN names $87A48 + N * 2, which is the doubling in the
// only place that now expresses it. The dynamic half is the bank
// sequence: slapstic-trace over 340 frames gives 44 bank changes
// identical to the stock image's, which is what caught the earlier
// attempt that got the arithmetic right and the transaction wrong.
// Neither lives in this file, and an argument above 3 reaches only
// the arithmetic fallback, which nothing in the game passes.

// J2: $2FFB8 answers the word at $80080 plus 32 times the
// argument. THE WINDOW IS DEAD IN THIS IMAGE: the CPU reads 0
// across it and the script cannot read it at all, so the answer
// is 0 whatever the argument. That is all the board can say about
// the value, and it is why the index arithmetic is pinned by J5's
// watch rather than by anything read back.
let r3 = switch_call(m, 0x2FFB8, 0, "j2");
want(r3[1], 0, "j2 $2FFB8 answers from a dead window");
vectors += 1;
print("j2 ok");

// J3: and a non-zero argument reaches a word that is just as
// dead, without taking an exception on the way.
let r4 = switch_call(m, 0x2FFB8, 1, "j3");
want(r4[1], 0, "j3 an argument lands inside the window too");
vectors += 1;
print("j3 ok");

// J4: the SR goes back the way it came. Entering at level 6
// keeps everything below 7 masked for the duration, so the
// fixture is as safe as it is under plant's own $2700, and the
// level on return is the evidence.
h::budget(m, 0);
h::poke32(m, 0x401280, 0x400160);
h::poke32(m, 0x401284, 0);
m.set_reg(0, "sr", 0x2600);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x2FFB8);
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "j4");
want(m.regs(0)["SR"] & 0x0700, 0x0600, "j4 $2FFB8 puts the old SR back");
vectors += 1;
print("j4 ok");

// J5: THE ACCESS SEQUENCE, which is the only check here on which
// address each routine touched and in what order. Everything above
// reads a VALUE back, and the window has none to give: the CPU
// reads zero across it and a write to it is swallowed. What is
// observable is the access itself, through m.watch - the same
// mechanism diff_2bc5c's own J5 uses on the routine next door, and
// for the same reason: the PAL has no data pins, so the sequence
// IS the routine and a port that drops one access or reorders two
// agrees with every other vector in this file.
//
// IT IS WHAT PINS $2FFBE. That read's value is thrown away, so
// -Os deletes it unless the access is volatile - which is how an
// earlier port of $2FFB8 lost its first instruction, as
// src/membus.h's at_rd16_io says in as many words. Delete the
// at_rd16_io call in sis_bank_read and every host vector and the
// four board vectors above stay green; this one drops to one
// address and fails.
//
// ONE KIND PER ADDRESS, so the list needs no kind printed: $87A28
// is only ever read and the three destinations are only ever
// written, which is what makes a bare address list unambiguous.
let plan5 = [
    [0x2FFB8, 0, "$80000 $80080", "the window first, then the table"],
    [0x2FFB8, 1, "$80000 $800a0", "one step is thirty-two bytes"],
    [0x2FFB8, 3, "$80000 $800e0", "the fourth entry"],
    // $7FF SHIFTS TO $FFE0, which the index mode takes as -32: the
    // one vector here that reads BELOW the table, and the only
    // board check that the index is signed at all.
    [0x2FFB8, 0x7FF, "$80000 $80060", "a signed index reads below"],
    [0x2FF28, 0x1234, "$87a28 $87a48", "source read, then the base"],
    // ACCESSES SIX BYTES ALONG, not writes: ours reads the select
    // address where Atari writes it, and the watch list above takes
    // both so this row holds on both sides.
    [0x2FF40, 3, "$87a28 $87a4e", "index 3 selects six bytes along"],
    [0x2FF40, -2, "$87a28 $87a44", "a negative index walks back"],
];

// A FRESH MACHINE PER VECTOR, for the reason diff_2bc5c spells
// out: a watch armed after the shared legs have run comes back
// with an empty hit list, which looks exactly like a port that
// performs no accesses at all.
fn accesses_of(set, elf, entry, arg) {
    let m = open_lenient("marblemadness", set);
    if elf { m.load_elf("build/rom3.elf"); }
    h::arm_trap(m);
    m.watch(0x080000, "read");
    m.watch(0x080080, "read");
    m.watch(0x0800A0, "read");
    m.watch(0x0800E0, "read");
    m.watch(0x080060, "read");
    m.watch(0x087A28, "read");
    // BOTH DIRECTIONS ON THE SELECT ADDRESSES, because the two sides
    // reach them differently and the chip cannot tell. Atari's $2FF40
    // is `move.w (A1),(A2)`, which WRITES the select address; the
    // proven fragments in src/slapswitch.S end in
    // `cmpm.b (a0)+,(a1)+`, which READS it. A1 is in no matcher, the
    // slapstic decodes the address and not the direction, and the two
    // encodings are the same length so no prefetch moves - which is
    // why `disasm slapstic-encode` could prove the compare in the
    // first place. Watching writes alone made this vector report
    // "accessed $87a28" for our side and read as a port that had
    // stopped selecting at all.
    //
    // OUR OWN TWO PATHS ALSO DIFFER. Arguments 0 to 3 take a fragment
    // and read; anything else takes the arithmetic fallback, which is
    // still a store, so the -2 row below is a write on both sides.
    m.watch(0x087A48, "write");
    m.watch(0x087A4E, "write");
    m.watch(0x087A44, "write");
    m.watch(0x087A48, "read");
    m.watch(0x087A4E, "read");
    m.watch(0x087A44, "read");
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, arg);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", entry);
    m.run_until(0, 0x400160, 20000);
    let got = "";
    for x in m.hits() { got += "$" + x.addr.to_hex() + " "; }
    // Trim mutates and answers unit, so the variable is what goes
    // back: `got.trim()` as the last expression returns nothing and
    // every comparison below then reports an empty list.
    got.trim();
    got
}

let legs = ["rom", "ours"];
for i in 0..2 {
    for row in plan5 {
        let set = if i == 1 {
            "build/romset-mod"
        } else {
            "build/romset-stock"
        };
        let got = accesses_of(set, i == 1, row[0], row[1]);
        if got != row[2] {
            throw legs[i] + " j5 $" + row[0].to_hex() + " arg "
                  + row[1] + " (" + row[3] + "): accessed " + got
                  + ", want " + row[2];
        }
        vectors += 1;
    }
}
print("j5 ok");

print("diff_2ff28: " + vectors + " vectors ok");
