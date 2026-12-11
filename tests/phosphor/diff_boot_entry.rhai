// diff_boot_entry.rhai - ROM-vs-C differential for the cartridge
// entry helpers the boot runs at frame 245, and the two BIOS
// services behind them.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_boot_entry.rhai \
//     --machine marblemadness <roms>
//
// Subjects:
//   $4D68  pop one byte from the BIOS event ring, or -1 when empty.
//          Reached from the cartridge as $178, which is a six-byte
//          "jmp" like every other low-table slot.
//   $4D98  set the video mode word and seed the BIOS slice.
//          Reached as $254. Takes two longs; only their low words
//          are used.
//   $100E0 the cartridge's own init helper: call $254 with the
//          option word, bump a counter, clear a flag, arm a timer.
//   $10146 the attract poller: pop an event and fold it into the
//          three cells $100E0 just set up.
//
// The ring lives in the BIOS slice at the top of the shared 8 KB
// work RAM: sixteen bytes at $401F46, a head at $401F56 and a tail
// at $401F57. $4D68 compares head against tail, and equal means
// empty - so a full ring and an empty one are the same state, which
// is why the staging below never fills all sixteen.
//
// Two details that a reading could get backwards, both pinned here:
//
// - $4D68 advances the head BEFORE deciding whether to wrap it, and
//   the wrap test uses the ORIGINAL head. The byte it returns is
//   read at the original head too, so the pop and the advance see
//   different values of the same cell.
// - $4D98 clears bit 7 of the mode word for the first write to
//   $860000 and SETS it for the byte it leaves at $401F44 and for
//   the second write. The cell therefore never holds the word that
//   was passed in.
//
// $860000 and $FE0000 are write-only hardware, so nothing here
// asserts them; what is asserted is every RAM cell the two services
// leave behind, which is what the C has to reproduce.

import "mach" as h;

const B = 0x401F44;
const RING = 0x401F46;
const HEAD = 0x401F56;
const TAIL = 0x401F57;
const OPT = 0x4003AE;
const FLAG = 0x4003B2;
const COUNT = 0x4003B4;
const TICK = 0x4003B6;
const TIMER = 0x4003B8;

let vectors = 0;
let fails = [];

fn clear_slice(m) {
    for j in 0..0x20 {
        h::poke8(m, 0x401F44 + j, 0);
    }
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// ---------------------------------------------------------------
// $4D68, the event-ring pop.
// ---------------------------------------------------------------

// head == tail is empty, whatever the ring holds.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46, 0x42);
h::poke8(m, 0x401F56, 3);
h::poke8(m, 0x401F57, 3);
h::arm_trap(m);
let d0 = h::plant(m, 0x401280, 0x4D68, "4d68 empty", 30, []);
want(d0, 0xFFFFFFFF, "4d68 empty answers -1");
want(m.read(0, 0x401F56), 3, "4d68 empty leaves the head");
vectors += 2;

// One queued byte: returns it and advances the head.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46, 0x42);
h::poke8(m, 0x401F56, 0);
h::poke8(m, 0x401F57, 1);
h::arm_trap(m);
d0 = h::plant(m, 0x401280, 0x4D68, "4d68 one", 30, []);
want(d0, 0x42, "4d68 answers the queued byte");
want(m.read(0, 0x401F56), 1, "4d68 advances the head");
vectors += 2;

// The byte is read at the ORIGINAL head, not the advanced one.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46 + 4, 0x7E);
h::poke8(m, 0x401F46 + 5, 0x11);
h::poke8(m, 0x401F56, 4);
h::poke8(m, 0x401F57, 6);
h::arm_trap(m);
d0 = h::plant(m, 0x401280, 0x4D68, "4d68 offset", 30, []);
want(d0, 0x7E, "4d68 reads at the pre-advance head");
want(m.read(0, 0x401F56), 5, "4d68 head is 5 after");
vectors += 2;

// Head 15 is the last slot: it is read, then the head wraps to 0.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46 + 15, 0x99);
h::poke8(m, 0x401F56, 15);
h::poke8(m, 0x401F57, 2);
h::arm_trap(m);
d0 = h::plant(m, 0x401280, 0x4D68, "4d68 wrap", 30, []);
want(d0, 0x99, "4d68 reads slot 15");
want(m.read(0, 0x401F56), 0, "4d68 wraps the head to 0");
vectors += 2;

// ---------------------------------------------------------------
// $4D98 through $100E0, which is how the cartridge reaches it.
// ---------------------------------------------------------------

h::budget(m, 1);
clear_slice(m);
h::poke16(m, 0x4003AE, 0x1234);
h::poke16(m, 0x4003B6, 5);
h::poke8(m, 0x4003B2, 7);
h::poke16(m, 0x4003B8, 1);
h::arm_trap(m);
h::plant(m, 0x401280, 0x100E0, "100e0", 30, []);
// bit 7 cleared for the register write, SET for the stored byte
want(m.read(0, 0x401F44), 0xB4, "100e0 leaves the mode byte with bit 7 set");
want(m.read(0, 0x401F45), 0, "100e0 clears 401F45");
want(h::rd32(m, 0x401F5A), 0, "100e0 clears the long at 401F5A");
want(h::rd16(m, 0x4003B6), 6, "100e0 bumps the tick word");
want(m.read(0, 0x4003B2), 0, "100e0 clears the flag");
want(h::rd16(m, 0x4003B8), 300, "100e0 arms the timer at 300");
vectors += 6;

// An option word whose low byte already has bit 7 set is unchanged
// by the clear-then-set pair.
h::budget(m, 1);
clear_slice(m);
h::poke16(m, 0x4003AE, 0x00FF);
h::poke16(m, 0x4003B6, 0);
h::arm_trap(m);
h::plant(m, 0x401280, 0x100E0, "100e0 high", 30, []);
want(m.read(0, 0x401F44), 0xFF, "100e0 mode byte for an option of FF");
want(h::rd16(m, 0x4003B6), 1, "100e0 tick from 0 to 1");
vectors += 2;

// ---------------------------------------------------------------
// $10146, the attract poller, one vector per path.
// ---------------------------------------------------------------

// Empty ring: the routine returns having touched nothing.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F56, 0);
h::poke8(m, 0x401F57, 0);
h::poke16(m, 0x4003B8, 9);
h::poke8(m, 0x4003B2, 4);
h::poke8(m, 0x4003B4, 7);
h::arm_trap(m);
h::plant(m, 0x401280, 0x10146, "10146 empty", 30, []);
want(h::rd16(m, 0x4003B8), 9, "10146 empty leaves the timer");
want(m.read(0, 0x4003B2), 4, "10146 empty leaves the flag");
want(m.read(0, 0x4003B4), 7, "10146 empty leaves the count");
vectors += 3;

// Timer armed and the byte is 255: the timer is cleared and nothing
// else moves.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46, 0xFF);
h::poke8(m, 0x401F56, 0);
h::poke8(m, 0x401F57, 1);
h::poke16(m, 0x4003B8, 9);
h::poke8(m, 0x4003B2, 4);
h::poke8(m, 0x4003B4, 7);
h::arm_trap(m);
h::plant(m, 0x401280, 0x10146, "10146 ff", 30, []);
want(h::rd16(m, 0x4003B8), 0, "10146 clears the timer on FF");
want(m.read(0, 0x4003B2), 4, "10146 FF leaves the flag");
want(m.read(0, 0x4003B4), 7, "10146 FF leaves the count");
vectors += 3;

// Timer armed but the byte is not 255: falls through to the flag
// arm, which here is zero, so only the count moves.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46, 0x10);
h::poke8(m, 0x401F56, 0);
h::poke8(m, 0x401F57, 1);
h::poke16(m, 0x4003B8, 9);
h::poke8(m, 0x4003B2, 0);
h::poke8(m, 0x4003B4, 7);
h::arm_trap(m);
h::plant(m, 0x401280, 0x10146, "10146 timer other", 30, []);
want(h::rd16(m, 0x4003B8), 9, "10146 keeps the timer for a non-FF byte");
want(m.read(0, 0x4003B4), 8, "10146 bumps the count");
vectors += 2;

// Timer clear, flag set, byte a multiple of 8: flag and count clear.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46, 0x08);
h::poke8(m, 0x401F56, 0);
h::poke8(m, 0x401F57, 1);
h::poke16(m, 0x4003B8, 0);
h::poke8(m, 0x4003B2, 4);
h::poke8(m, 0x4003B4, 7);
h::arm_trap(m);
h::plant(m, 0x401280, 0x10146, "10146 mult8", 30, []);
want(m.read(0, 0x4003B2), 0, "10146 clears the flag on a multiple of 8");
want(m.read(0, 0x4003B4), 0, "10146 clears the count too");
vectors += 2;

// Same, but the byte is not a multiple of 8: the count bumps and the
// flag survives. This is the pair that pins the "& 7" rather than a
// comparison.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46, 0x09);
h::poke8(m, 0x401F56, 0);
h::poke8(m, 0x401F57, 1);
h::poke16(m, 0x4003B8, 0);
h::poke8(m, 0x4003B2, 4);
h::poke8(m, 0x4003B4, 7);
h::arm_trap(m);
h::plant(m, 0x401280, 0x10146, "10146 not mult8", 30, []);
want(m.read(0, 0x4003B2), 4, "10146 keeps the flag for 9");
want(m.read(0, 0x4003B4), 8, "10146 bumps the count for 9");
vectors += 2;

// The count is a BYTE: 255 wraps to 0 rather than widening.
h::budget(m, 1);
clear_slice(m);
h::poke8(m, 0x401F46, 0x09);
h::poke8(m, 0x401F56, 0);
h::poke8(m, 0x401F57, 1);
h::poke16(m, 0x4003B8, 0);
h::poke8(m, 0x4003B2, 0);
h::poke8(m, 0x4003B4, 0xFF);
h::arm_trap(m);
h::plant(m, 0x401280, 0x10146, "10146 count wrap", 30, []);
want(m.read(0, 0x4003B4), 0, "10146 count wraps at 255");
vectors += 1;

print("diff_boot_entry ok: " + vectors + " vectors");
