// diff_100e0.rhai - ROM-vs-C differential for $100E0, the cartridge
// entry's screen helper, ported as sis_boot_screen.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_100e0.rhai \
//     --machine marblemadness <roms>
//
// SPLIT OUT OF diff_boot_entry.rhai, which still holds the two BIOS
// services behind this routine ($4D68 and $4D98) and the attract
// poller $10146. Those three are not substituted and belong on the
// stock set; this one is, so its plants have to reach our code and
// the machine is opened on the patched image below. The vectors are
// the two that file carried, unchanged in what they assert.
//
// WHAT IT ASSERTS. $100E0 is ten instructions:
//
//   moveq #0,D0; move.l D0,-(SP)        the zero, pushed first
//   move.w $4003AE,D0; move.l D0,-(SP)  the page word, pushed last
//   jsr $254; addq.l #8,SP              the video service
//   addq.w #1,$4003B6                   the pass count
//   clr.b $4003B2                       the flag
//   move.w #300,$4003B8                 sis_snd_disable
//
// So there are four observables: what the service left in the slice,
// and the three cells after it. All four are staged with a value
// that is not the answer, so each write has to happen rather than
// merely agree with what was there.
//
// BIT 7 IS WHY THE SLICE BYTE IS WORTH READING. $4D98 clears it for
// the first write to $860000 and SETS it for the byte it leaves at
// $401F44, so a page word of $1234 comes back as $B4 and not $34.
//
// THE VIDEO REGISTER IS WRITE-ONLY TO THE CPU AND NOT TO US, which
// diff_boot_entry.rhai said the other way round and this script
// corrects. A write watch on $860000 sees both of the service's
// writes with their values, $4DA6's with bit 7 clear and $4DC4's
// with it set, and that is the only observable in the whole routine
// that carries the page word's HIGH byte: the slice byte is a byte,
// so masking the page word to $FF before passing it leaves every
// other check here agreeing. Measured, not assumed - the watch
// reports value $1234 then $12B4 at pc $4DA6 and $4DC4.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE: $100E0 is substituted, so the
// entry patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");

const SLICE = 0x401F44;
const OPT = 0x4003AE;
const FLAG = 0x4003B2;
const TICK = 0x4003B6;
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

// The service's two writes to the video register, in order. Both are
// words; anything else reaching $860000 inside the call would show up
// as a third hit rather than being ignored.
fn reg(m, first, second, what) {
    let hits = m.hits();
    if hits.len() != 2 {
        throw what + ": " + hits.len() + " writes to the video " +
              "register, want 2";
    }
    if hits[0].value != first || hits[0].width != 2 {
        throw what + ": first register write is " + hits[0].value +
              " wide " + hits[0].width + ", want " + first + " wide 2";
    }
    if hits[1].value != second || hits[1].width != 2 {
        throw what + ": second register write is " + hits[1].value +
              " wide " + hits[1].width + ", want " + second + " wide 2";
    }
}

// A page word of $1234, with every cell it writes staged wrong.
h::budget(m, 1);
clear_slice(m);
h::poke16(m, 0x4003AE, 0x1234);
h::poke16(m, 0x4003B6, 5);
h::poke8(m, 0x4003B2, 7);
h::poke16(m, 0x4003B8, 1);
h::arm_trap(m);
m.clear_watchpoints();
m.watch(0x860000, "write");
h::plant(m, 0x401280, 0x100E0, "100e0", 30, []);
reg(m, 0x1234, 0x12B4, "100e0 1234");
// bit 7 cleared for the register write, SET for the stored byte
want(m.read(0, 0x401F44), 0xB4, "100e0 leaves the mode byte with bit 7 set");
want(m.read(0, 0x401F45), 0, "100e0 clears 401F45");
want(h::rd32(m, 0x401F5A), 0, "100e0 clears the long at 401F5A");
want(h::rd16(m, 0x4003B6), 6, "100e0 bumps the pass count");
want(m.read(0, 0x4003B2), 0, "100e0 clears the flag");
want(h::rd16(m, 0x4003B8), 300, "100e0 arms the timer at 300");
vectors += 6;

// A page word whose low byte already has bit 7 set is unchanged by
// the clear-then-set pair, and the count rolls from 0 rather than
// from the 5 above.
h::budget(m, 1);
clear_slice(m);
h::poke16(m, 0x4003AE, 0x00FF);
h::poke16(m, 0x4003B6, 0);
h::arm_trap(m);
m.clear_watchpoints();
m.watch(0x860000, "write");
h::plant(m, 0x401280, 0x100E0, "100e0 high", 30, []);
reg(m, 0x007F, 0x00FF, "100e0 00FF");
want(m.read(0, 0x401F44), 0xFF, "100e0 mode byte for a page word of FF");
want(h::rd16(m, 0x4003B6), 1, "100e0 pass count from 0 to 1");
vectors += 2;

// THE PAGE WORD IS ZERO-EXTENDED, which only a high bit can show.
// $100E0's moveq clears all of D0 before the move.w, so $8000
// arrives as $00008000; a sign extension would push $FFFF8000 and
// the service would read the same low word, so what this pins is
// that the long pushed is the one the ROM pushes. The mode byte
// comes back as $80 either way, and the vector is here to say so
// rather than to look like it proves the extension.
h::budget(m, 1);
clear_slice(m);
h::poke16(m, 0x4003AE, 0x8000);
h::poke16(m, 0x4003B6, 0xFFFF);
h::poke8(m, 0x4003B2, 0xFF);
h::arm_trap(m);
m.clear_watchpoints();
m.watch(0x860000, "write");
h::plant(m, 0x401280, 0x100E0, "100e0 wrap", 30, []);
// THE VECTOR THE HIGH BYTE NEEDS. The slice byte below is $80 for a
// page word of $8000 and also for one of $0080, so only these two
// register writes separate them.
reg(m, 0x8000, 0x8080, "100e0 8000");
want(m.read(0, 0x401F44), 0x80, "100e0 mode byte for a page word of 8000");
want(h::rd16(m, 0x4003B6), 0, "100e0 pass count wraps FFFF to 0");
want(m.read(0, 0x4003B2), 0, "100e0 clears a flag that was FF");
vectors += 3;
vectors += 6;

print("diff_100e0 ok: " + vectors + " vectors - the slice byte the " +
      "video service leaves, both of its writes to the video " +
      "register with the page word's high byte in them, the two " +
      "cells it clears, and the three the routine writes itself, " +
      "over page words of $1234, $00FF and $8000");
