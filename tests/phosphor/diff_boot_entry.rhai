// diff_boot_entry.rhai - ROM-vs-C differential for $4D68, the BIOS
// event-ring pop that the cartridge entry helpers poll.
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
//
// $100E0 AND $10146 ARE NOT HERE ANY MORE. Both are substituted, so
// their vectors moved to tests/phosphor/diff_100e0.rhai and
// tests/phosphor/diff_10146.rhai, which open build/romset-mod. This
// file is $4D68's, and $4D98's effects are asserted through $100E0
// in the first of those.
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
// $4D98: ITS VECTORS LEFT WITH $100E0.
//
// The two blocks that were here planted $100E0 and read what $4D98
// left behind, which is how the cartridge reaches the service. Once
// $100E0 was substituted those plants would have entered ATARI'S
// routine on this stock set and compared the ROM with the ROM, so
// they moved to tests/phosphor/diff_100e0.rhai, which opens
// build/romset-mod. Nothing is lost: the vectors are the same and
// they still assert the mode byte with bit 7 set and the two cells
// the service clears, only now through our port's call.
//
// $4D68 and $10146 below stay here, and on the stock set, because
// neither is substituted.
// ---------------------------------------------------------------

// ---------------------------------------------------------------
// $10146: ITS VECTORS LEFT TOO.
//
// Six blocks, one per path, moved to tests/phosphor/diff_10146.rhai
// when the routine was substituted, for the same reason $100E0's
// did: a plant into a substituted routine on this stock set compares
// Atari with Atari. What is left here is $4D68 alone, which is the
// BIOS service both of those routines reach through and is not
// substituted, so the stock set is right for it.
// ---------------------------------------------------------------

print("diff_boot_entry ok: " + vectors + " vectors");
