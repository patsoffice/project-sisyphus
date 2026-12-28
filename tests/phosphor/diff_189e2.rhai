// diff_189e2.rhai - ROM-vs-C differential for $189E2, the text
// position walk, ported as sis_189e2. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_189e2.rhai \
//     --machine marblemadness <roms>
//
// The routine is a gate and a loop and nothing else: unless the
// word at $400394 is ZERO it returns, and otherwise it walks the
// stride-$C records at $40098C against the count word at
// $400396, handing each to $18A1E.
//
// WHAT MAKES IT OBSERVABLE is that $18A1E publishes the record's
// first two words to $400690 and $400692, and does so only when
// the record's +0x0A byte is not $FF. Poisoning those two cells
// therefore says plainly whether a call happened, and because
// the LAST call wins, a three-record walk also pins the stride
// and the count: J3 would read record 0's words if the stride
// were wrong and record 1's if the count were.
//
// Note the gate is inverted from $1912C's, which runs only when
// that same $400394 word holds 4. Both read the same cell and
// want opposite things from it.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

const GATE = 0x400394;
const RECS = 0x40098C;   // stride $C
const CNT = 0x400396;
const G690 = 0x400690;
const G692 = 0x400692;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Three records, each carrying its own marker words and a +0x0A
// byte that lets $18A1E publish.
fn stage(m, recs, g690, g692) {
    for k in 0..3 {
        let r = recs + k * 0x0C;

        for j in 0..0x0C {
            h::poke8(m, r + j, 0);
        }
        h::poke16(m, r, 0x1100 + k);
        h::poke16(m, r + 2, 0x2200 + k);
        h::poke8(m, r + 0x0A, 0);
    }
    h::poke16(m, g690, 0x5A5A);
    h::poke16(m, g692, 0x5A5A);
}

fn call_189e2(m, label) {
    h::plant(m, 0x401280, 0x189E2, label, 200000, [])
}

// BOTH LEGS. $189E2 and the $18A1E it calls are both substituted,
// so a run on the stock set compares Atari's code with itself.
// Every vector below is driven once on each image, and the walk's
// own constants - the gate, the stride and the count - are what
// the two legs are being compared on.
fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported {
        mm.load_elf("build/rom3.elf");
    }
    mm
}

for pass in 0..2 {
let m = leg(pass == 1);
let tag = if pass == 1 { " mod" } else { " rom" };
h::arm_trap(m);

// J0: the gate holds something other than zero, so the walk
// never runs and the poison survives.
h::poke16(m, GATE, 4);
h::poke16(m, CNT, 3);
stage(m, RECS, G690, G692);
call_189e2(m, "j0" + tag);
want(h::rd16(m, G690), 0x5A5A, "j0" + tag + " a nonzero gate walks nothing");
vectors += 1;
print("j0" + tag + " ok");

// J1: the gate open but the count zero, so again no call.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 0);
stage(m, RECS, G690, G692);
call_189e2(m, "j1" + tag);
want(h::rd16(m, G690), 0x5A5A, "j1" + tag + " a count of 0 walks nothing");
vectors += 1;
print("j1" + tag + " ok");

// J2: one record, so its words reach the published cells.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 1);
stage(m, RECS, G690, G692);
call_189e2(m, "j2" + tag);
want(h::rd16(m, G690), 0x1100, "j2" + tag + " record 0 published");
want(h::rd16(m, G692), 0x2200, "j2" + tag + " record 0 second word");
vectors += 1;
print("j2" + tag + " ok");

// J3: three records, and the last one wins, which pins the
// stride and the count together.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 3);
stage(m, RECS, G690, G692);
call_189e2(m, "j3" + tag);
want(h::rd16(m, G690), 0x1102, "j3" + tag + " the third record wins");
want(h::rd16(m, G692), 0x2202, "j3" + tag + " its second word too");
vectors += 1;
print("j3" + tag + " ok");

// J4: a record whose +0x0A byte is $FF publishes nothing, so
// with only that one in the count the poison survives. This is
// $18A1E's own gate rather than the walk's, and it is here so
// J2's pass cannot be read as "any call publishes".
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 1);
stage(m, RECS, G690, G692);
h::poke8(m, RECS + 0x0A, 0xFF);
call_189e2(m, "j4" + tag);
want(h::rd16(m, G690), 0x5A5A, "j4" + tag + " a skipped record publishes nothing");
vectors += 1;
print("j4" + tag + " ok");

// J5: TWO RECORDS, WHICH SEPARATES THE STRIDE FROM THE COUNT.
// J3's three records pass with a doubled stride only if the
// count also halves, and nothing in J3 can tell those apart; at
// a count of two the second record's words are $1101/$2201 on
// the ROM's stride and record 2's $1102/$2202 on a doubled one.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 2);
stage(m, RECS, G690, G692);
call_189e2(m, "j5" + tag);
want(h::rd16(m, G690), 0x1101, "j5" + tag + " the second record wins");
want(h::rd16(m, G692), 0x2201, "j5" + tag + " its second word too");
vectors += 1;
print("j5" + tag + " ok");

// J6: THE GATE IS A tst.w AND NOT A tst.b. A level word whose low
// byte is zero and whose high byte is not - $0100 - must still
// walk nothing, and a port that read sis_level as a byte would
// walk here.
h::poke16(m, GATE, 0x0100);
h::poke16(m, CNT, 2);
stage(m, RECS, G690, G692);
call_189e2(m, "j6" + tag);
want(h::rd16(m, G690), 0x5A5A, "j6" + tag + " a high-byte level walks nothing");
vectors += 1;
print("j6" + tag + " ok");

// J7: THE COUNTER IS COMPARED WITH bne AND NOT blt, so a count
// that the byte counter steps PAST never terminates. Atari's
// loop would hang; what is pinned here is the one case that
// cannot hang - a count of one past the staged pair reads the
// third record, which stage() leaves zeroed, so the published
// words become zero rather than staying poisoned.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 3);
stage(m, RECS, G690, G692);
h::poke16(m, RECS + 2 * 0x0C, 0);
h::poke16(m, RECS + 2 * 0x0C + 2, 0);
h::poke8(m, RECS + 2 * 0x0C + 0x0A, 0);
call_189e2(m, "j7" + tag);
want(h::rd16(m, G690), 0, "j7" + tag + " the third record is reached");
vectors += 1;
print("j7" + tag + " ok");

print("diff_189e2: " + vectors + " vectors ok so far");
}

print("diff_189e2 done");

