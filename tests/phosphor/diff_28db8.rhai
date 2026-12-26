// diff_28db8.rhai - board check for $28DB8, the frame hold that gives
// up when the machine changes state, ported as sis_frame_hold. Plants
// the call with a frame count and a staged sis_master, then asserts how
// many times $28DEA was entered. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28db8.rhai \
//     --machine marblemadness <roms>
//
// THE WITNESS IS THE HEARTBEAT AND NOT THE FRAME COUNT. $28DEA bumps
// the BYTE at $4003F0 once per call, so its delta across the plant is
// the EXACT number of waits the routine performed; the frame count
// would only be that number give or take the phase the plant started
// in, and a test that had to tolerate +/-1 could not tell a 2-frame
// hold from a 3-frame one. Measured, the delta is exactly the count
// asked for.
//
// AND THE CELL HAS OTHER WRITERS, none of which can reach this window.
// Watched through attract, $4003F0 is bumped from $010FEC, $011010 and
// $011804 as well as from the pacer at $028DF8: three routines carry
// their own `addq.b #1` rather than calling $28DEA for it. All three
// are main-line code, and a plant runs no main line, only the handler,
// which bumps nothing here. That is why the delta is the routine's own
// and why it is read across a plant rather than across free-running
// frames, where it would count all four.
//
// IT IS A BYTE, AND READING IT AS A WORD IS HOW THIS WAS FIRST WRONG.
// The map gives sis_heartbeat as four bytes and the pacer bumps the
// first of them, so a word read at $4003F0 reports every delta 256
// times over: this group asked for 3 frames and was told 768.
//
// WHY THIS BOOTS AND USES h::plant_live. $28DB8's whole body is calls
// to $28DEA, which clears the vblank tick and spins until the handler
// sets it, so a masked plant parks there until the watchdog resets the
// board. See the note on that helper.
//
// WHY sis_master IS SAFE TO STAGE HERE. Watched for writes across
// frames 600-620 of attract, the cell is never written, by the handler
// or by anything else, so a value poked before the plant is still
// there when the routine reads it and still there when it compares.
// That is what makes the early-exit groups below deterministic rather
// than a race with the state machine.

import "mach" as h;

// THE TWO ADDRESSES ARE WRITTEN OUT AT EACH USE, which is not an
// oversight. A Rhai `fn` does not capture an outer `const`, so naming
// $4003F0 and $400390 up here and using the names inside waits() below
// would fail at run time with "Variable not found"; naming them and
// using literals anyway would leave a reader one tidy-up away from
// that crash. $4003F0 is the heartbeat's counter byte and $400390 is
// sis_master, whose +1 byte is what the routine saves.

let checks = 0;

// OUR IMAGE AND NOT THE STOCK ONE.
let m = open_lenient("marblemadness", "build/romset-mod");

m.run_frames(600);
if m.frame_count() != 600 {
    throw "frame count stuck at " + m.frame_count();
}

h::arm_trap(m);

// Plant one call and answer with the number of waits it performed.
fn waits(m, master, count) {
    h::poke16(m, 0x400390, master);
    let before = h::rd8(m, 0x4003F0);
    h::plant_live(m, 0x401280, 0x28DB8, "28DB8", 40, [count]);
    let after = h::rd8(m, 0x4003F0);
    let n = after - before;
    if n < 0 {
        n += 0x100;
    }
    n
}

// A: THE ORDINARY HOLD. A state whose low byte sign-extends to itself
// matches on every pass, so all the asked-for frames are spent.
let a3 = waits(m, 1, 3);
if a3 != 3 {
    throw "A: master $0001 count 3 waited " + a3 + " want 3";
}
checks += 1;

let a1 = waits(m, 1, 1);
if a1 != 1 {
    throw "A: master $0001 count 1 waited " + a1 + " want 1";
}
checks += 1;

// B: NOTHING IS ASKED FOR, NOTHING IS WAITED. The loop tests before
// its first pass, so a count of 0 never reaches $28DEA. A port written
// as a do-while would wait once here, which is the whole point of the
// group.
let b0 = waits(m, 1, 0);
if b0 != 0 {
    throw "B: count 0 waited " + b0 + ": the ROM tests before the " +
        "first pass, so no frame is spent";
}
checks += 1;

// C: A NEGATIVE COUNT IS NOT A LONG WAIT. `tst.w` and `bgt` throw it
// out, where a port that compared against zero as unsigned, or that
// counted down from a widened long, would hold for 32,768 frames and
// hang the gate rather than fail it.
let c = waits(m, 1, 0xFFFF);
if c != 0 {
    throw "C: count -1 waited " + c + " want 0";
}
checks += 1;

// D: THE SIGN-EXTENSION QUIRK, from both sides. A low byte of $80 or
// more sign-extends away from the word it came from, so the compare
// fails on the first pass and the hold ends after ONE frame however
// many were asked for. A port that saved and compared BYTES, which is
// what the routine looks like it is doing, waits the full count here.
let d = waits(m, 0x0080, 5);
if d != 1 {
    throw "D: master $0080 count 5 waited " + d + " want 1: the byte " +
        "sign-extends to $FF80 and never matches the word, so the " +
        "hold ends after one frame";
}
checks += 1;

let d2 = waits(m, 0x00FF, 4);
if d2 != 1 {
    throw "D: master $00FF count 4 waited " + d2 + " want 1";
}
checks += 1;

// E: A HIGH BYTE BREAKS THE MATCH TOO, for the same reason and without
// the sign: $0101's low byte is $01, which widens to $0001 and is not
// $0101. This is the group that fails a port comparing only the low
// half of the word.
let e = waits(m, 0x0101, 4);
if e != 1 {
    throw "E: master $0101 count 4 waited " + e + " want 1: the byte " +
        "widens to $0001 and the word is $0101";
}
checks += 1;

// F: AND THE MATCH IS NOT VACUOUS. $007F is the largest low byte that
// still widens to itself, so it holds the full count while $0080 one
// above it holds one. A port with the comparison inverted passes every
// group above except this pair.
let f = waits(m, 0x007F, 3);
if f != 3 {
    throw "F: master $007F count 3 waited " + f + " want 3: $007F is " +
        "the largest state that sign-extends to itself";
}
checks += 1;

// Leave the cell as attract found it.
h::poke16(m, 0x400390, 1);

print("28DB8 ok: " + checks + " groups - the ordinary hold, the " +
      "test-first loop, a negative count, and the sign-extension " +
      "boundary at $007F/$0080 from both sides");
