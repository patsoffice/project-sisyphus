// diff_10116.rhai - ROM-vs-C differential for $10116, the VBLANK
// slot itself and the last routine of the frame-245 burst.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10116.rhai \
//     --machine marblemadness <roms>
//
// Short and entirely about its own four effects: acknowledge the
// video interrupt, bump two byte counters, run $28788, and keep
// the lowest stack pointer ever seen.
//
// IT ENDS IN RTE, NOT RTS, so the usual plant recipe does not fit:
// rte pops a whole exception frame rather than a return address.
// The 68010's format-0 frame is eight bytes - a status word, the
// return long, and a format/vector word - so the stack is staged
// with all three and the trap address goes in the middle one.
//
// The low-water mark is a SIGNED compare. $10132 is "cmpa.l
// $400440,sp" with a BPL, so the store happens only when the
// stack pointer is below what is recorded. Both directions are
// vectors here, and so is the boundary: equal does not store,
// because bpl takes the branch on zero.
//
// IT DOES NOT PIN THE MARK'S VALUE, AND IT USED TO. Atari pushes
// four longs and the vectors below once read the mark as
// `sp - 16`, which is that `movem` written into the test. Our
// handler is C carrying GCC's `interrupt_handler`, so GCC decides
// what to save and the depth is not ours to choose or to know.
//
// So the depth is MEASURED once, from the handler's own first
// store, and every vector after that is expressed against it. That
// is not a weakening: `measured` and `measured + 2` on either side
// of the boundary pin the comparison exactly, for any frame, where
// the old `- 16` pinned it only for Atari's. A port that stores on
// `<=` instead of `<` passes the old test's equal vector by
// accident if its frame is a different size, and fails this one.
//
// It opens build/romset-mod itself. While dormant it ran on the
// stock machine --machine binds, where every vector below compared
// Atari's handler with itself.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const ACK = 0x8A0000;
const C16 = 0x400016;
const C14 = 0x400014;
const SPMARK = 0x400440;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Quiet every callee below $28788 the same way diff_28788 does,
// then lay a format-0 exception frame at `sp` and enter.
//
// SPLIT IN TWO because a write watch has to be armed between the
// staging and the entry: the staging's own pokes would otherwise
// fill the hit list. run() is the two halves back to back, which is
// what every vector that does not watch the bus still uses.
fn stage(m, sp, mark) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x40 {
        h::poke8(m, 0x400390 + j, 0);
    }
    h::poke16(m, 0x400396, 0);
    h::poke8(m, 0x4003E2, 0);
    h::poke8(m, 0x40039A, 0);
    h::poke8(m, 0x400008, 0);
    h::poke16(m, 0x4003EA, 0xFFFF);
    h::poke8(m, 0x4003AC, 0);
    h::poke8(m, 0x40039E + 4, 0xFF);
    h::poke8(m, 0x4003F0, 1);
    h::poke8(m, 0x4003F2, 0);
    h::poke8(m, 0x4003F4, 0);
    h::poke8(m, 0x400016, 0);
    h::poke8(m, 0x400014, 0);
    h::poke32(m, 0x400440, mark);

    // the format-0 frame rte will pop
    h::poke16(m, sp, 0x2700);        // status
    h::poke32(m, sp + 2, 0x400160);  // return address
    h::poke16(m, sp + 6, 0x0000);    // format 0

}

fn enter(m, sp) {
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", sp);
    m.set_reg(0, "pc", 0x10116);
    m.run_until(0, 0x400160, 30);
    h::check_clean(m, "10116");
}

fn run(m, sp, mark) {
    stage(m, sp, mark);
    enter(m, sp);
}

// The first index at which `addr` was written, or -1.
fn first_at(hits, addr) {
    let found = -1;
    for i in 0..hits.len() {
        if found < 0 && hits[i].addr == addr {
            found = i;
        }
    }
    found
}

// The two counters bump, and the acknowledge happens.
run(m, 0x401280, 0xFFFFFFFF);
want(m.read(0, 0x400016), 1, "10116 bumps the 400016 counter");
want(m.read(0, 0x400014), 1, "10116 bumps the 400014 counter");
vectors += 2;

// Running twice bumps them twice, and they are BYTES.
run(m, 0x401280, 0xFFFFFFFF);
h::budget(m, 99);
h::poke8(m, 0x400016, 0xFF);
h::poke8(m, 0x400014, 0x10);
h::poke16(m, 0x401280, 0x2700);
h::poke32(m, 0x401282, 0x400160);
h::poke16(m, 0x401286, 0x0000);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x10116);
m.run_until(0, 0x400160, 30);
want(m.read(0, 0x400016), 0, "10116 the 400016 counter wraps as a byte");
want(m.read(0, 0x400014), 0x11, "10116 and the other one carries on");
vectors += 2;

// MEASURE THE FRAME ONCE. An impossible mark forces the store, so
// whatever lands is the pointer the handler compared, and every
// vector below is written against that rather than against a
// constant.
run(m, 0x401280, 0x7FFFFFFF);
let measured = h::rd32(m, 0x400440);

// It has to be BELOW the entry pointer and within one sane frame of
// it. Those two bounds are what stop `measured` from being vacuous:
// a port that stored a constant, or stored nothing and left
// $7FFFFFFF, fails here before any boundary is tested.
if measured >= 0x401280 {
    throw "10116 the mark is not below the stack it was entered on: " + measured;
}
if measured < 0x401280 - 0x80 {
    throw "10116 the mark is implausibly far below the entry stack: " + measured;
}
let depth = 0x401280 - measured;
vectors += 2;

// A recorded value BELOW the pointer is left alone.
run(m, 0x401280, 0x401000);
want(h::rd32(m, 0x400440), 0x401000, "10116 a lower mark survives");
vectors += 1;

// THE BOUNDARY, BOTH SIDES. Equal does not store, because bpl takes
// the branch on zero; two bytes above it does. This is the pair the
// old `- 16` could only express for Atari's frame.
run(m, 0x401280, measured);
want(h::rd32(m, 0x400440), measured, "10116 an equal mark is not rewritten");
vectors += 1;

run(m, 0x401280, measured + 2);
want(h::rd32(m, 0x400440), measured, "10116 a mark two bytes above is replaced");
vectors += 1;

// A different stack lands a different mark, which is what says the
// value really is the live pointer rather than a constant. The same
// depth, because it is the same handler.
run(m, 0x401200, 0x7FFFFFFF);
want(h::rd32(m, 0x400440), 0x401200 - depth,
     "10116 the mark follows the stack it was entered on");
vectors += 1;

// $28788 really did run underneath: its deadman counter moved,
// because the staging leaves the heartbeat differing.
run(m, 0x401280, 0xFFFFFFFF);
want(m.read(0, 0x4003F2), 1, "10116 ran 28788, which caught the heartbeat up");
vectors += 1;

// THE ACKNOWLEDGE, AND THE ORDER. Everything above reads final
// state, and final state cannot see either of two real defects:
// dropping the `clr.w` on $8A0000 entirely, or sending it to another
// board register. The hardware latch is not RAM and holds nothing to
// read back, so the only witness is the bus. Both mutations passed
// every vector above, and ACK was a const this file declared and
// never used.
//
// The order comes free with the same watch, and pays for a third:
// running the frame service BEFORE the two counters. $28788 reads
// sis_slip on its scroll arm, so the counters are its input and not
// its neighbors, and a handler that bumps them afterwards hands it
// last frame's values. $4003F2 stands in for the service here,
// being a cell it always moves.
m.clear_watchpoints();
m.watch(0x8A0000, "write");
m.watch(0x400016, "write");
m.watch(0x400014, "write");
m.watch(0x4003F2, "write");
stage(m, 0x401280, 0xFFFFFFFF);
enter(m, 0x401280);
let hits = m.hits();
let i_ack = first_at(hits, 0x8A0000);
let i_tick = first_at(hits, 0x400016);
let i_slip = first_at(hits, 0x400014);
let i_svc = first_at(hits, 0x4003F2);
m.clear_watchpoints();

if i_ack < 0 {
    throw "10116 never acknowledged the interrupt at $8A0000";
}
if i_ack != 0 {
    throw "10116 acknowledged at hit " + i_ack + ", want first";
}
if hits[i_ack].width != 2 {
    throw "10116 the acknowledge is width " + hits[i_ack].width + ", want 2";
}
if i_tick < 0 || i_slip < 0 {
    throw "10116 a counter was never written: tick " + i_tick +
          " slip " + i_slip;
}
if i_svc < 0 {
    throw "10116 the frame service left no trace at $4003F2";
}
if i_tick > i_svc || i_slip > i_svc {
    throw "10116 bumped a counter AFTER the service: tick " + i_tick +
          " slip " + i_slip + " service " + i_svc;
}
vectors += 4;

// EQUAL DOES NOT STORE, AND ONLY THE BUS CAN SAY SO. The vector
// above that stages `measured` and reads `measured` back cannot
// fail: a port comparing `<=` stores the pointer over a cell that
// already holds it, and an identical value written is invisible in
// state. `<=` passed it. A write watch sees the cycle.
m.clear_watchpoints();
m.watch(0x400440, "write");
stage(m, 0x401280, measured);
enter(m, 0x401280);
let marked = m.hits().len();
m.clear_watchpoints();
if marked != 0 {
    throw "10116 wrote the mark on an EQUAL compare: " + marked + " write(s)";
}
vectors += 1;

print("diff_10116 ok: " + vectors + " vectors");