// diff_288f8.rhai - ROM-vs-C differential for three small leaves
// under $28788: $288F8, $2893C and $28C38.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_288f8.rhai \
//     --machine marblemadness <roms>
//
// $288F8 picks one of three sound ids by a threshold on the word at
// $4003EA and hands it to $158AC. $158AC's own effect is a BIOS call
// at $23C with no RAM behind it, so there is nothing to read back -
// instead each vector BREAKS at $158AC and reads the long $288F8
// pushed, which pins the choice directly rather than by inference.
//
//   timer >= 24          -> $67
//   12 <= timer < 24     -> $65
//   timer < 12           -> $61
//
// The comparisons are "moveq #n,d0; cmp.w $4003EA,d0; bgt", so the
// constant is on the LEFT: the branch is taken when the constant is
// greater than the timer. Read the other way round the thresholds
// inverse, which is why both boundaries are vectors here.
//
// $2893C is a two-sample debounce. It reads the input byte at
// $F60001, folds it against the previous sample at $4003A8 into the
// debounced state at $4003AA, and ORs the falling edges into
// $4003AC:
//
//   state |= (prev & in)      set a bit only when both agree set
//   state &= (prev | in)      clear a bit only when both agree clear
//   prev   = in
//   edges |= (state ^ old) & old
//
// $F60001 is an input port, so a fixture cannot poke it. Each vector
// reads the live value first and computes its expectation from THAT,
// which pins the arithmetic without needing to control the input.
//
// $28C38 is a three-level countdown taking a record pointer: a byte
// at +4 reloading at 5, a byte at +2 reloading at 9, and a word at
// +0. Six steps times ten is sixty, so the word is a one-second
// clock at 60 Hz. $FF at +4 disables the whole thing. It answers a
// bit mask: 2 when the word moved, 3 when the word reached -1.

import "mach" as h;

const TMR = 0x4003EA;
const PREV = 0x4003A8;
const STATE = 0x4003AA;
const EDGES = 0x4003AC;
const REC = 0x401300;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Plant $288F8 and stop at the $158AC call, answering the long it
// pushed. Same register recipe as h::plant, but run_until stops at
// the callee rather than at the trap.
fn sound_id(m, timer) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x4003EA, timer);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x288F8);
    m.run_until(0, 0x158AC, 30);
    // at $158AC: sp+0 is the return address, sp+4 the pushed long
    let sp = m.regs(0)["A7"];
    h::rd32(m, sp + 4)
}

// ---------------- $288F8 ----------------

want(sound_id(m, 24), 0x67, "288f8 timer 24 picks 67");
want(sound_id(m, 100), 0x67, "288f8 a large timer picks 67");
want(sound_id(m, 23), 0x65, "288f8 timer 23 picks 65");
want(sound_id(m, 12), 0x65, "288f8 timer 12 picks 65");
want(sound_id(m, 11), 0x61, "288f8 timer 11 picks 61");
want(sound_id(m, 0), 0x61, "288f8 timer 0 picks 61");
vectors += 6;

// ---------------- $2893C ----------------

// $F60001 is an input port and does not answer a debug read - it
// comes back -1 - so the live value is MEASURED with the routine
// itself. Staging prev = 0 and state = $FF makes the two folds
// collapse to the input:
//
//   state |= (0 & in)    = $FF
//   state &= ($00 | in)  = in
//
// and staging prev = $FF with state = 0 collapses the other way,
// so the two agreeing is a cross-check rather than a tautology.

fn debounce(m, prev, state, edges, live) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke8(m, 0x4003A8, prev);
    h::poke8(m, 0x4003AA, state);
    h::poke8(m, 0x4003AC, edges);
    h::plant(m, 0x401280, 0x2893C, "2893c", 30, []);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $288F8 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

debounce(m, 0x00, 0xFF, 0, 0);
let live = m.read(0, 0x4003AA);
print("input at $F60001 measures $" + live.to_hex());
want(m.read(0, 0x4003A8), live, "2893c stores the new sample as prev");
vectors += 1;

debounce(m, 0xFF, 0x00, 0, 0);
want(m.read(0, 0x4003AA), live, "2893c the other collapse agrees");
vectors += 1;

// A state and a prev that both already match the live input leave
// the state alone and raise no edge.
debounce(m, live, live, 0, live);
want(m.read(0, 0x4003AA), live, "2893c agreeing samples hold the state");
want(m.read(0, 0x4003AC), 0, "2893c no edge when nothing changed");
vectors += 2;

// A state of all-ones: bits the live input and prev both clear get
// cleared, and each of those is a falling edge.
debounce(m, live, 0xFF, 0, live);
want(m.read(0, 0x4003AA), live, "2893c clears bits both samples agree are low");
want(m.read(0, 0x4003AC), 0xFF - live, "2893c records those as edges");
vectors += 2;

// A disagreeing prev holds every bit: nothing may change on one
// sample alone. This is the vector that proves it is a debounce and
// not a plain copy. $5A is chosen so it differs from the live input
// in both directions whatever that input turns out to be.
debounce(m, 0xFF - live, 0x5A, 0, live);
want(m.read(0, 0x4003AA), 0x5A, "2893c one disagreeing sample changes nothing");
want(m.read(0, 0x4003AC), 0, "2893c and raises no edge");
vectors += 2;

// Existing edges are ORed into, never replaced.
debounce(m, live, 0xFF, 0x03, live);
want(m.read(0, 0x4003AC), (0xFF - live) | 0x03, "2893c ORs into the edges");
vectors += 1;

// ---------------- $28C38 ----------------

fn clock(m, w, b2, b4) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x401300, w);
    h::poke8(m, 0x401302, b2);
    h::poke8(m, 0x401304, b4);
    h::plant(m, 0x401280, 0x28C38, "28c38", 30, [0x401300])
}

// $FF at +4 disables it: nothing moves and the answer is 0.
let r = clock(m, 5, 9, 0xFF);
want(r, 0, "28c38 disabled answers 0");
want(h::rd16(m, 0x401300), 5, "28c38 disabled leaves the word");
want(m.read(0, 0x401304), 0xFF, "28c38 disabled leaves the byte");
vectors += 3;

// An ordinary tick: only the +4 byte moves.
r = clock(m, 5, 9, 3);
want(r, 0, "28c38 a plain tick answers 0");
want(m.read(0, 0x401304), 2, "28c38 steps the fast byte");
want(m.read(0, 0x401302), 9, "28c38 leaves the slow byte");
want(h::rd16(m, 0x401300), 5, "28c38 leaves the word");
vectors += 4;

// The fast byte going negative reloads at 5 and steps the slow one.
r = clock(m, 5, 9, 0);
want(r, 0, "28c38 a fast rollover still answers 0");
want(m.read(0, 0x401304), 5, "28c38 reloads the fast byte at 5");
want(m.read(0, 0x401302), 8, "28c38 steps the slow byte");
want(h::rd16(m, 0x401300), 5, "28c38 word unmoved on a fast rollover");
vectors += 4;

// Both rolling over steps the word, and the answer gains bit 1.
r = clock(m, 5, 0, 0);
want(r, 2, "28c38 a word step answers 2");
want(m.read(0, 0x401304), 5, "28c38 reloads the fast byte");
want(m.read(0, 0x401302), 9, "28c38 reloads the slow byte at 9");
want(h::rd16(m, 0x401300), 4, "28c38 steps the word");
vectors += 4;

// The word reaching -1 adds bit 0.
r = clock(m, 0, 0, 0);
want(r, 3, "28c38 the word hitting -1 answers 3");
want(h::rd16(m, 0x401300), 0xFFFF, "28c38 leaves the word at -1");
vectors += 2;

print("diff_288f8 ok: " + vectors + " vectors");
