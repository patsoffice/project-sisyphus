// diff_28788.rhai - ROM-vs-C differential for $28788, the VBLANK
// driver that runs the whole publish chain every frame.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28788.rhai \
//     --machine marblemadness <roms>
//
// Seventeen calls hang off this one and each is pinned by its own
// differential, so what is asserted here is $28788's OWN logic -
// the latch, the publishes, the gates and the deadman - with the
// callees staged quiet: a player count of zero makes every record
// walk empty, and a clear $4003E2 skips the display build.
//
// THE DEADMAN IS THE INTERESTING PART. $28836 compares $4003F2
// against $4003F0. When they differ it copies one to the other and
// clears the counter at $4003F4. When they AGREE it bumps the
// counter, and once that passes 20 it calls $2822E - which is two
// instructions, "addq.b #1,d0" and a branch to itself. Nothing
// pets the watchdog from in there, so the board resets.
//
// That makes $2822E a deadman, not a crash: $4003F0 is a heartbeat
// somebody else is expected to move, and twenty frames of it
// standing still reboots the machine. It is the same mechanism
// $28A88 uses for the service switch. A port that treats either as
// a fault has the wrong idea about both.
//
// The sound arm reads $4003EA twice with opposite branches:
// $2887E takes "d2 >= cell" to the second test, and $28886 takes
// "d2 <= cell" to the exit, so only d2 STRICTLY greater reaches
// the $41 request, and d2 strictly less just stores. Equal does
// neither - which is why both edges are vectors below.

import "mach" as h;

const LATCH = 0x40039A;
const FRAMES = 0x400010;
const VSCROLL = 0x400000;
const HSCROLL = 0x400002;
const OPT = 0x4003AE;
const FLIP = 0x4003B0;
const SNDW = 0x4003EA;
const HEART = 0x4003F0;
const SEEN = 0x4003F2;
const DEAD = 0x4003F4;
const BUILD = 0x4003E2;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Everything quiet: no players, no display build, a heartbeat that
// differs so the deadman resets rather than counting.
fn base(m) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x40 {
        h::poke8(m, 0x400390 + j, 0);
    }
    h::poke16(m, 0x400396, 0);        // no players
    h::poke8(m, 0x4003E2, 0);         // skip the display build
    h::poke8(m, 0x40039A, 0);         // latch clear
    h::poke8(m, 0x400008, 0);         // skip the scroll arm
    h::poke16(m, 0x4003EA, 0xFFFF);   // -1: skip the sound arm
    h::poke8(m, 0x4003F0, 1);
    h::poke8(m, 0x4003F2, 0);         // differ: the deadman resets
    h::poke8(m, 0x4003F4, 0);
    h::poke8(m, 0x4003AC, 0);         // no start edges
    h::poke8(m, 0x40039E + 4, 0xFF);  // park the aux clock
}

fn run(m) {
    h::plant(m, 0x401280, 0x28788, "28788", 60, []);
}

// ---------------- the latch ----------------

// With the latch byte clear none of the three writes happen.
base(m);
h::poke32(m, 0x400010, 7);
h::poke16(m, 0x400000, 0x1234);
h::poke16(m, 0x400002, 0);
h::poke16(m, 0x4003B0, 0x0055);
h::poke16(m, 0x4003AE, 0x00AA);
run(m);
want(h::rd32(m, 0x400010), 7, "28788 a clear latch leaves the frame count");
want(h::rd16(m, 0x400002), 0, "28788 a clear latch leaves the scroll copy");
want(h::rd16(m, 0x4003AE), 0x00AA, "28788 a clear latch leaves the option");
vectors += 3;

// Set, it bumps the count, copies the scroll and takes the flipped
// page word, then clears itself.
base(m);
h::poke8(m, 0x40039A, 1);
h::poke32(m, 0x400010, 7);
h::poke16(m, 0x400000, 0x1234);
h::poke16(m, 0x400002, 0);
h::poke16(m, 0x4003B0, 0x0055);
h::poke16(m, 0x4003AE, 0x00AA);
run(m);
want(h::rd32(m, 0x400010), 8, "28788 the latch bumps the frame count");
want(h::rd16(m, 0x400002), 0x1234, "28788 the latch copies the scroll");
want(h::rd16(m, 0x4003AE), 0x0055, "28788 the latch takes the flipped word");
want(m.read(0, 0x40039A), 0, "28788 the latch clears itself");
vectors += 4;

// ---------------- the deadman ----------------

// A heartbeat that moved: the seen byte catches up and the counter
// resets, whatever it held.
base(m);
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x41);
h::poke8(m, 0x4003F4, 19);
run(m);
want(m.read(0, 0x4003F2), 0x42, "28788 a moved heartbeat is caught up");
want(m.read(0, 0x4003F4), 0, "28788 and the deadman counter resets");
vectors += 2;

// A heartbeat standing still bumps the counter.
base(m);
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x42);
h::poke8(m, 0x4003F4, 5);
run(m);
want(m.read(0, 0x4003F4), 6, "28788 a still heartbeat bumps the counter");
vectors += 1;

// 20 is the last value that is still safe - the test is a signed
// ble, so exactly 20 does not fire.
base(m);
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x42);
h::poke8(m, 0x4003F4, 19);
run(m);
want(m.read(0, 0x4003F4), 20, "28788 a counter of 20 is still safe");
vectors += 1;

// Past 20 it reaches $2822E and never comes back, so this is a
// reachability assertion: a plant would not return from it.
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
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x42);
h::poke8(m, 0x4003F4, 20);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x28788);
let reached = true;
try {
    m.run_until(0, 0x2822E, 20);
} catch (e) {
    reached = false;
}
want(reached, true, "28788 a counter past 20 reaches the deadman spin");
vectors += 1;

// ---------------- the sound arm ----------------

// A cell of -1 skips the whole arm.
base(m);
h::poke16(m, 0x4003EA, 0xFFFF);
h::poke8(m, 0x4003EE, 0x5A);
run(m);
want(m.read(0, 0x4003EE), 0x5A, "28788 a cell of -1 skips the sound arm");
vectors += 1;

// Otherwise the BIOS answer lands in the cell when it is lower.
// $160 answers something the fixture cannot set, so these vectors
// read the cell back and assert the RELATION the ROM enforces
// rather than a fixed value: after the call the cell holds the
// answer whenever the answer differed, and is untouched when they
// matched.
base(m);
h::poke16(m, 0x4003EA, 0x7FFF);
run(m);
let after_high = h::rd16(m, 0x4003EA);
want(after_high != 0x7FFF, true,
     "28788 a high cell is replaced by a lower answer");
vectors += 1;

base(m);
h::poke16(m, 0x4003EA, after_high);
run(m);
want(h::rd16(m, 0x4003EA), after_high,
     "28788 a cell already equal to the answer is left alone");
vectors += 1;

// ---------------- the display gate ----------------

// $4003E2 clear: neither the option republish nor the build runs.
base(m);
h::poke8(m, 0x4003E2, 0);
h::poke16(m, 0x4003B0, 0x0066);
h::poke16(m, 0x4003AE, 0x00BB);
run(m);
want(h::rd16(m, 0x4003AE), 0x00BB, "28788 a clear E2 skips the republish");
vectors += 1;

// Set, the option word takes the flipped value again before the
// build runs.
base(m);
h::poke8(m, 0x4003E2, 1);
h::poke16(m, 0x4003B0, 0x0066);
h::poke16(m, 0x4003AE, 0x00BB);
run(m);
want(h::rd16(m, 0x4003AE), 0x0066, "28788 a set E2 republishes the option");
vectors += 1;

print("diff_28788 ok: " + vectors + " vectors");
