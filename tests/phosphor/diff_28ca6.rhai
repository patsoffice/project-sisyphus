// diff_28ca6.rhai - board check for $28CA6, the reset both display
// lists get between scenes, ported as sis_mob_reset. Frees 31 object
// slots, terminates 31 display-list bytes, drives the display twice
// and asks for a latch. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28ca6.rhai \
//     --machine marblemadness <roms>
//
// WHY THIS BOOTS AND DOES NOT PLANT FROM RESET. $28CA6 ends on
// $28DEA, which clears the tick and spins until the VBLANK handler
// sets it, so a masked plant never returns: measured, it parks at
// $034666 for frames 601-606 and the watchdog resets the board in
// 607. h::plant_live boots first and leaves interrupts on, which
// both releases the spin and keeps $880001 pet by the real handler.
// See the note on that helper for the measurement both ways.
//
// AND WHY THE EFFECTS ORACLE STILL CANNOT HAVE THIS ROW. Two
// interrupts land inside the call, so comparing every write below
// the stack floor would compare the handler's writes too, at
// whichever phase each run happened to catch. This script asserts
// the cells the routine OWNS instead, which is the part that is
// about the port.
//
// THE ASYMMETRY IS THE POINT. sis_olist holds 31 records and
// sis_dlist is 32 bytes; $28CD0 loads $1F and $28CD4 branches while
// the counter differs, so both walks share one counter and THE LAST
// DISPLAY-LIST BYTE IS NEVER WRITTEN. Staging all 32 bytes with a
// value the routine never writes is what makes that failure visible
// rather than invisible: a port that ran to 32 would terminate the
// last byte AND box an object one past the end of the array.

import "mach" as h;

const DLIST = 0x4003BC;     // 32 bytes
const OLIST = 0x4001DC;     // 31 records of $E
const SLOTS = 31;
const STAGED = 0x5A;

let checks = 0;

// OUR IMAGE AND NOT THE STOCK ONE. The machine --machine binds is the
// stock set, where $28CA6 is Atari's own code and every assertion
// below would be Atari checked against Atari: green, and about
// nothing. $28CA6 is substituted, so the entry patch has to be in the
// image under test.
let m = open_lenient("marblemadness", "build/romset-mod");

// Boot far enough that the handler and its tables are real. 600
// overshoots the power-on self test rather than sitting on its
// boundary, which is the same budget boot_600f uses.
m.run_frames(600);
if m.frame_count() != 600 {
    throw "frame count stuck at " + m.frame_count();
}

h::arm_trap(m);

// Every display-list byte, including the one the routine must leave.
for k in 0..32 {
    h::poke8(m, DLIST + k, STAGED);
}

// THE STAGED KIND IS $2C AND NOT ZERO, so the two arms of $1B12A are
// told apart afterwards: its kind-0 arm pushes a free entry to $7FFF
// on all three axes and its kind-$2C arm puts a point at the ORIGIN.
// The routine frees a slot and then boxes it, in that order, so a
// port that boxed first would read $2C here and leave zeros.
for s in 0..SLOTS {
    h::poke8(m, OLIST + s * 0x0E, 0x2C);
    h::poke8(m, OLIST + s * 0x0E + 1, s);
    for w in 0..6 {
        h::poke16(m, OLIST + s * 0x0E + 2 + w * 2, 0x1234);
    }
}

h::plant_live(m, 0x401280, 0x28CA6, "28CA6", 15, []);

// A: the thirty-one terminators, and the byte the shorter walk leaves.
for k in 0..SLOTS {
    let got = h::rd8(m, DLIST + k);
    if got != 0xFF {
        throw "dlist byte " + k + " is " + got + " want $FF";
    }
}
checks += 1;

if h::rd8(m, DLIST + 31) != STAGED {
    throw "dlist byte 31 was written (" + h::rd8(m, DLIST + 31) +
        "): the two walks share one counter and sis_olist ends first, " +
        "so the thirty-second byte must keep what was staged";
}
checks += 1;

// B: every slot free, and boxed AS a free slot.
for s in 0..SLOTS {
    let kind = h::rd8(m, OLIST + s * 0x0E);
    if kind != 0 {
        throw "slot " + s + " kind is " + kind + " want 0 (free)";
    }
    for w in 0..6 {
        let got = h::rd16(m, OLIST + s * 0x0E + 2 + w * 2);
        if got != 0x7FFF {
            throw "slot " + s + " box word " + w + " is " + got +
                " want $7FFF: the free arm pushes both corners to " +
                "infinity, so a zero here means the slot was boxed " +
                "before it was freed and $1B12A saw the staged $2C";
        }
    }
}
checks += 1;

print("28CA6 ok: " + checks + " groups - 31 terminators, the " +
      "thirty-second byte left alone, and 31 slots freed before " +
      "they were boxed");
