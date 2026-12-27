// diff_12dae.rhai - ROM-vs-C differential for the $12DAE
// pointer matcher, ported as sis_drive_holds in src/drive.c. Pokes the 25 live drive records plus a
// scratch caller record, calls the entry, then asserts D0
// holds the 1/0 hit result. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12dae.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the status, held
// pointer, and class bytes of all 25 records at $400A9C
// plus the caller long, so every case is deterministic
// whatever the reset state holds. $12DAE takes the caller
// record address as one stack long and walks the
// hardcoded $400A9C table.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $12DAE is substituted, so the entry
// patch has to be in the image under test; without this the three
// groups below plant into Atari's own code and report a port check they
// never made. They were green against the stock set first, which is
// what makes them a transcription of the ROM rather than of the port.
let m = open_lenient("marblemadness", "build/romset-mod");

// Poke all 25 records dead, then arm record k with the
// given held pointer and class byte.
fn stage(m, k, held, cls) {
    for i in 0..25 {
        let rec = 0x400A9C + i * 0x56;
        if i == k {
            h::poke8(m, rec + 0x18, 1);
            h::poke32(m, rec + 0x3A, held);
            h::poke8(m, rec + 0x1F, cls);
        } else {
            h::poke8(m, rec + 0x18, 0);
        }
    }
}

// Call the $12DAE entry with the scratch caller record,
// returning D0.
fn call_12dae(m, want) {
    h::poke32(m, 0x400500 + 2, want);
    h::plant(m, 0x401280, 0x12DAE, "12dae", 60, [0x400500])
}

h::arm_trap(m);

// R0: live record holds the caller pointer.
stage(m, 3, 0x12345678, 0);
if call_12dae(m, 0x12345678) != 1 {
    throw "r0: want hit";
}
print("r0 ok");

// R1: no live record holds the caller pointer.
stage(m, -1, 0, 0);
if call_12dae(m, 0x12345678) != 0 {
    throw "r1: want miss";
}
print("r1 ok");

// R2: null caller pointer with class $0C hits.
stage(m, 7, 0xDEADBEEF, 0x0C);
if call_12dae(m, 0) != 1 {
    throw "r2: want null-class hit";
}
print("r2 ok");

// R3: A STATUS OF 2 IS NOT A HIT. $12DBE is `cmpi.b #1`, not a test
// for nonzero, so a record in any other live state is walked past as
// though it were free. This stages one holding the exact pointer the
// caller is asking about: a port testing `status != 0` answers 1 here
// and agrees with the ROM on every other group in this file.
for i in 0..25 {
    h::poke8(m, 0x400A9C + i * 0x56, 0);
    h::poke8(m, 0x400A9C + i * 0x56 + 0x18, 0);
}
h::poke8(m, 0x400A9C + 3 * 0x56 + 0x18, 2);
h::poke32(m, 0x400A9C + 3 * 0x56 + 0x3A, 0x12345678);
if call_12dae(m, 0x12345678) != 0 {
    throw "r3: a status of 2 must not match";
}
print("r3 ok");

// R4: AND THE FLAVOR ARM IS GATED ON THE NULL, not reached for every
// record. A live flavor $0C whose script is not null, asked about by a
// caller whose script is not null either, is a miss on both tests; the
// pair with R2 above is what makes the gate visible rather than the
// flavor alone.
stage(m, 5, 0xDEADBEEF, 0x0C);
if call_12dae(m, 0x12345678) != 0 {
    throw "r4: flavor $0C must not match a non-null script";
}
print("r4 ok");

// R5: a null caller against a live record whose flavor is NOT $0C.
// $12DD8 compares against $0C exactly, so $0B and $0D both miss.
stage(m, 5, 0xDEADBEEF, 0x0B);
if call_12dae(m, 0) != 0 {
    throw "r5: flavor $0B must not match a null script";
}
stage(m, 5, 0xDEADBEEF, 0x0D);
if call_12dae(m, 0) != 0 {
    throw "r5: flavor $0D must not match a null script";
}
print("r5 ok");

// R6: A NULL CALLER STILL MATCHES A NULL HELD POINTER, through the
// FIRST test and not the flavor one. Without this the two arms cannot
// be told apart: every other null-caller group here reaches the answer
// through the flavor.
stage(m, 9, 0, 0x00);
if call_12dae(m, 0) != 1 {
    throw "r6: a null held pointer must match a null caller";
}
print("r6 ok");

// R7: THE LAST RECORD IS IN THE WALK. $12DEA compares the index
// against $19, so the twenty-fifth is tested and the loop ends after
// it. Every group above arms a record at index 9 or below and so
// passes a port that stops at 24, which a teeth run found and this
// closes.
stage(m, 24, 0x12345678, 0);
if call_12dae(m, 0x12345678) != 1 {
    throw "r7: the twenty-fifth record must be walked";
}
print("r7 ok");
