// diff_1281c.rhai - ROM-vs-C differential for $1281C, the
// shadow gate, ported as sis_gate. Throws on mismatch.
//
// It said sis_1281c until that second port was retired: it did the
// same four lines but RECORDED the builder call into a witness
// instead of making it, on the belief that $264AA had no port.
// $264AA is sis_sight, and sis_gate calls it.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1281c.rhai \
//     --machine marblemadness <roms>
//
// One slot in. It clears the slot's +0x1C, decides from the
// +0x20 word whether the slot casts a shadow at all, and if it
// does sets +0x1C to 1 and hands the slot to the builder at
// $264AA with a flag.
//
// THE WINDOW IS LOPSIDED AND BOTH ENDS ARE OFF BY ONE from the
// obvious reading: the word must be GREATER than -$10 and LESS
// than $100. -$10 itself is out and -$F is in; $FF is in and
// $100 is out. J1 through J4 sit on all four edges, because a
// port with >= or <= anywhere here still looks right in the
// middle.
//
// THE FLAG IS INVERTED. It is 1 for a slot that is NOT one of
// the two player slots at $400018 and $4000FA, and 0 for one
// that is: the ROM builds it with `seq` on "not a player" and
// then negates, so reading it as "is a player" is the natural
// mistake. J5 takes a player slot and J0 an ordinary one.
//
// +0x1C IS CLEARED FIRST, before the window is even read, so a
// slot that fails the window comes back with it clear whatever
// it held before. J1 stages $5A there to catch a port that only
// writes the byte on the way through.
//
// $264AA IS PORTED, and this file waits at sis_sight rather than
// at the ROM entry for that reason: what it pins is the two
// arguments the builder is handed, which the stack still carries.

import "mach" as h;

// THE PATCHED IMAGE, AND NOT THE ONE ON THE COMMAND LINE. check-phosphor
// runs this with --machine marblemadness $(MAME_ROMS), which is Atari's
// stock set, so a script that never opens a romset compares Atari with
// the model and says nothing about our port. This line was missing when
// $13D38 was ported: its differential passed green with a deliberate bug
// in the port, which is how the omission came to light.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// THE BUILDER BY SYMBOL. sis_gate reaches sis_sight as a C call, so
// $264AA's own entry is executed by nothing and a vector that waits
// there runs to the planted sentinel instead. The arguments are still
// on the stack, this ABI passing them there, so the reads below are
// unchanged.
// RESOLVED INSIDE THE FUNCTION BELOW, because a Rhai fn does not see
// an outer let: binding it here reads as "Variable not found: SIGHT".

const SLOT = 0x401E00;
const P0 = 0x400018;
const P1 = 0x4000FA;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Run the gate on one slot and hand back +0x1C plus, when the
// builder is reached, its two arguments. A slot that fails the
// window never reaches it, so the pair comes back as -1.
fn gate(m, slot, w20, mark, label) {
    h::budget(m, 0);
    h::poke16(m, slot + 0x20, w20 & 0xFFFF);
    h::poke8(m, slot + 0x1C, mark & 0xFF);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1281C);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    [h::rd16(m, slot + 0x1C) / 0x100, -1, -1]
}

// The same, but stopping at the builder to read its arguments.
fn gate_to_builder(m, slot, w20, label) {
    let sight = m.address(0, "sis_sight");

    if sight == () {
        throw "1281c: build/rom3.elf has no sis_sight, so this vector " +
              "would wait at an address nothing enters";
    }
    h::budget(m, 0);
    h::poke16(m, slot + 0x20, w20 & 0xFFFF);
    h::poke8(m, slot + 0x1C, 0x5A);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1281C);
    m.run_until(0, sight, 20000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let a = h::rd32(m, sp + 4);
    let b = h::rd32(m, sp + 8);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    [h::rd16(m, slot + 0x1C) / 0x100, a, b]
}

h::arm_trap(m);

// J0: an ordinary slot inside the window. +0x1C comes back 1,
// the builder gets the slot, and the flag is 1 BECAUSE this is
// not a player slot.
let r0 = gate_to_builder(m, SLOT, 0x40, "j0");
want(r0[0], 1, "j0 an in-window slot sets +0x1C");
want(r0[1], SLOT, "j0 the builder gets the slot");
want(r0[2], 1, "j0 and a flag of 1 for a non-player slot");
vectors += 1;
print("j0 ok");

// J1: -$10 is OUT, and +0x1C is cleared anyway. The $5A staged
// there is what a port that writes the byte only on the way
// through would leave behind.
let r1 = gate(m, SLOT, 0xFFF0, 0x5A, "j1");
want(r1[0], 0, "j1 -$10 is outside the window, and +0x1C is cleared");
vectors += 1;
print("j1 ok");

// J2: -$F is IN, one along from J1.
let r2 = gate_to_builder(m, SLOT, 0xFFF1, "j2");
want(r2[0], 1, "j2 -$F is inside it");
vectors += 1;
print("j2 ok");

// J3: $FF is IN.
let r3 = gate_to_builder(m, SLOT, 0xFF, "j3");
want(r3[0], 1, "j3 $FF is inside the window");
vectors += 1;
print("j3 ok");

// J4: $100 is OUT, one along from J3.
let r4 = gate(m, SLOT, 0x100, 0x5A, "j4");
want(r4[0], 0, "j4 $100 is outside it");
vectors += 1;
print("j4 ok");

// J5: a player slot gets a flag of 0, the inverse of J0.
let r5 = gate_to_builder(m, P0, 0x40, "j5");
want(r5[2], 0, "j5 a player slot gets a flag of 0");
let r6 = gate_to_builder(m, P1, 0x40, "j5b");
want(r6[2], 0, "j5 and so does the second player slot");
vectors += 1;
print("j5 ok");

print("diff_1281c: " + vectors + " vectors ok");
