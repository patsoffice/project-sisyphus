// diff_2ff28.rhai - ROM-vs-C differential for $2FF28, $2FF40 and
// $2FFB8, the three bank switchers. $2FF28 and $2FFB8 are ports,
// sis_bank_write and sis_bank_read; $2FF40 IS STILL ATARI'S AND HAS
// TO BE. Throws on mismatch.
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

// J6: $2FF40 IS STILL ATARI'S, and this is the check that notices if
// it stops being. substitute.py writes a six-byte `jmp` over a
// substituted routine's entry, so the first word at $2FF40 is $4EF9
// the moment it is listed - and the header above says what that
// costs. Add a rom3_2ff40 shim and this vector fails; nothing else
// FIRST, AND NOT LAST, so that the failure names the cause. A
// relocated copy performs every access this file watches, so J5 still
// passes; J1b does fail, because our copy would be void where Atari's
// answers the doubled argument - but "got $0 want $20" says nothing
// about the slapstic, and this throw does.
let head40 = h::rd16(m, 0x2FF40);
if head40 == 0x4EF9 {
    throw "j6: $2FF40's entry is a JMP, so it has been substituted - " +
        "its own prefetch at $2FF5A is the slapstic's alt-select arm " +
        "and a relocated copy silently stops switching banks";
}
want(head40, 0x204A, "j6 $2FF40 still begins with Atari's movea.l A2,A0");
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
// writes to, never a register the caller keeps.
let r1 = switch_call(m, 0x2FF40, 0, "j1");
want(r1[0], 0x401234, "j1 $2FF40 restores A2");
want(r1[1], 0, "j1 and a zero argument doubles to zero");
let r2 = switch_call(m, 0x2FF40, 0x10, "j1b");
want(r2[0], 0x401234, "j1 and still does with an argument");
// $20 AND NOT $10. The index is twice the argument, so a port
// that wrote the base plus the argument fails here and nowhere
// else: the destination is inside the window and reads back as
// open bus whatever was written to it.
want(r2[1], 0x20, "j1b $2FF40 doubles its argument");
vectors += 1;
print("j1 ok");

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
    [0x2FF40, 3, "$87a28 $87a4e", "index 3 writes six bytes along"],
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
    m.watch(0x087A48, "write");
    m.watch(0x087A4E, "write");
    m.watch(0x087A44, "write");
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
