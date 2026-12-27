// diff_10146.rhai - ROM-vs-C differential for $10146, the attract
// poller, ported as sis_boot_poll.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10146.rhai \
//     --machine marblemadness <roms>
//
// SPLIT OUT OF diff_boot_entry.rhai for the reason $100E0's vectors
// were: this routine is substituted, so a plant on the stock set
// would enter Atari's copy and compare the ROM with the ROM. That
// file keeps $4D68, the BIOS event-ring pop behind this routine,
// which is not substituted.
//
// ONE VECTOR PER PATH, and the paths are tested in this order:
//
//   the ring is empty                 -> nothing moves
//   timer armed and the event is 255  -> clear the timer
//   flag set and the event is 0 mod 8 -> clear the flag and count
//   otherwise                         -> bump the count
//
// THE FIRST TWO TESTS ARE AN AND, NOT A CHAIN, which is the reading
// this script exists to settle. $1015A falls through to the flag arm
// when the timer is clear and $10160 falls through to the SAME place
// when the event is not 255, so an armed timer does not swallow the
// event. The "timer other" vector below is the one that separates
// them: it arms the timer AND sends a non-255 event, and the count
// still moves.
//
// EVERY VECTOR STAGES ALL THREE CELLS with a value that is not the
// answer, so each path has to show both what it writes and what it
// leaves alone. The empty-ring vector is the whole routine's
// no-write case and would pass with the body deleted if the three
// were staged at their answers.
//
// THE MASK NEEDS MORE THAN ONE MULTIPLE OF 8. $10172 is an andi.w
// against 7, and a port written as a comparison against 8 agrees
// with it on 8 and on 9. The vectors below send 0 and 16 as well,
// which is what tells `(event & 7) == 0` from `event == 8`; that
// break passed this script before they were added.
//
// WHAT IS NOT REACHABLE FROM HERE. $1015C compares the event as a
// WORD against $00FF, so $01FF would match it too; bios_popev
// answers a zero-extended byte and cannot produce one. The port
// compares the same width rather than narrowing to a byte and
// agreeing by luck, and no vector here can tell the two apart.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE: $10146 is substituted.
let m = open_lenient("marblemadness", "build/romset-mod");

const RING = 0x401F46;
const HEAD = 0x401F56;
const TAIL = 0x401F57;
const FLAG = 0x4003B2;
const COUNT = 0x4003B4;
const TIMER = 0x4003B8;

let vectors = 0;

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

// Stage one event in the ring and the three cells, then enter.
fn poll(m, ev, timer, flag, count, label) {
    h::budget(m, 1);
    clear_slice(m);
    if ev >= 0 {
        h::poke8(m, 0x401F46, ev);
        h::poke8(m, 0x401F56, 0);
        h::poke8(m, 0x401F57, 1);
    } else {
        h::poke8(m, 0x401F56, 0);
        h::poke8(m, 0x401F57, 0);
    }
    h::poke16(m, 0x4003B8, timer);
    h::poke8(m, 0x4003B2, flag);
    h::poke8(m, 0x4003B4, count);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x10146, label, 30, []);
}

// Empty ring: the routine returns having touched nothing.
poll(m, -1, 9, 4, 7, "10146 empty");
want(h::rd16(m, 0x4003B8), 9, "10146 empty leaves the timer");
want(m.read(0, 0x4003B2), 4, "10146 empty leaves the flag");
want(m.read(0, 0x4003B4), 7, "10146 empty leaves the count");
vectors += 3;

// Timer armed and the event is 255: the timer is cleared and nothing
// else moves.
poll(m, 0xFF, 9, 4, 7, "10146 ff");
want(h::rd16(m, 0x4003B8), 0, "10146 clears the timer on FF");
want(m.read(0, 0x4003B2), 4, "10146 FF leaves the flag");
want(m.read(0, 0x4003B4), 7, "10146 FF leaves the count");
vectors += 3;

// Timer armed but the event is not 255: falls through to the flag
// arm, which here is zero, so only the count moves. THE AND.
poll(m, 0x10, 9, 0, 7, "10146 timer other");
want(h::rd16(m, 0x4003B8), 9, "10146 keeps the timer for a non-FF event");
want(m.read(0, 0x4003B4), 8, "10146 bumps the count");
vectors += 2;

// Timer clear, flag set, event a multiple of 8: flag and count clear.
poll(m, 0x08, 0, 4, 7, "10146 mult8");
want(m.read(0, 0x4003B2), 0, "10146 clears the flag on a multiple of 8");
want(m.read(0, 0x4003B4), 0, "10146 clears the count too");
vectors += 2;

// Same, but the event is not a multiple of 8: the count bumps and the
// flag survives. This is the pair that pins the "& 7" rather than a
// comparison.
poll(m, 0x09, 0, 4, 7, "10146 not mult8");
want(m.read(0, 0x4003B2), 4, "10146 keeps the flag for 9");
want(m.read(0, 0x4003B4), 8, "10146 bumps the count for 9");
vectors += 2;

// An event of 0 with the flag CLEAR. 0 is a multiple of 8, so this
// separates the two halves of that arm's AND the way "timer other"
// separates the first: the flag test comes first and sends a zero
// flag to the bump whatever the event is.
poll(m, 0x00, 0, 0, 7, "10146 zero event, flag clear");
want(m.read(0, 0x4003B2), 0, "10146 leaves a clear flag clear");
want(m.read(0, 0x4003B4), 8, "10146 bumps the count for a zero event");
vectors += 2;

// TWO MORE MULTIPLES OF 8, WITH THE FLAG SET. The "mult8" vector
// above sends 8 itself, and 8 is the only multiple any vector sent:
// a port testing `event == 8` instead of `(event & 7) == 0` passed
// every check here. 0 and 16 are the two that separate them, 0
// because it is the multiple a comparison always misses and 16
// because it is one a comparison against 8 misses in the other
// direction.
poll(m, 0x00, 0, 4, 7, "10146 zero event, flag set");
want(m.read(0, 0x4003B2), 0, "10146 clears the flag on a zero event");
want(m.read(0, 0x4003B4), 0, "10146 clears the count on a zero event");
vectors += 2;

poll(m, 0x10, 0, 4, 7, "10146 sixteen, flag set");
want(m.read(0, 0x4003B2), 0, "10146 clears the flag on 16");
want(m.read(0, 0x4003B4), 0, "10146 clears the count on 16");
vectors += 2;

// The count is a BYTE: 255 wraps to 0 rather than widening.
poll(m, 0x09, 0, 0, 0xFF, "10146 count wrap");
want(m.read(0, 0x4003B4), 0, "10146 count wraps at 255");
want(m.read(0, 0x4003B5), 0, "10146 carries nothing into 4003B5");
vectors += 2;

print("diff_10146 ok: " + vectors + " vectors - one per path, each " +
      "staging all three cells wrong, plus the two vectors that " +
      "separate the ANDs, three multiples of 8 for the mask, and " +
      "the byte wrap at 255");
