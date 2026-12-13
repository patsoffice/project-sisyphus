// diff_2ff28.rhai - ROM-vs-C differential for $2FF28, $2FF40
// and $2FFB8, the three bank switchers, ported as sis_2ff28,
// sis_2ff40 and sis_2ffb8. Throws on mismatch.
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
// $2FF28 AND $2FF40 BOTH SAVE A2 THROUGH A0 and restore it on
// the way out, which is the only register either of them is
// careful with and the only thing a caller can see them do.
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

// J0: $2FF28 returns cleanly and gives A2 back.
let r0 = switch_call(m, 0x2FF28, 0, "j0");
want(r0[0], 0x401234, "j0 $2FF28 restores A2");
vectors += 1;
print("j0 ok");

// J1: so does $2FF40, whose argument only moves the address it
// writes to, never a register the caller keeps.
let r1 = switch_call(m, 0x2FF40, 0, "j1");
want(r1[0], 0x401234, "j1 $2FF40 restores A2");
let r2 = switch_call(m, 0x2FF40, 0x10, "j1b");
want(r2[0], 0x401234, "j1 and still does with an argument");
vectors += 1;
print("j1 ok");

// J2: $2FFB8 answers the word at $80080 plus 32 times the
// argument. THE WINDOW IS DEAD IN THIS IMAGE: the CPU reads 0
// across it and the script cannot read it at all, so the answer
// is 0 whatever the argument. That is all the board can say
// about the value, and it is why the index arithmetic is pinned
// by the host vectors rather than here.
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

print("diff_2ff28: " + vectors + " vectors ok");
