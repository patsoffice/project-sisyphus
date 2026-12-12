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

h::arm_trap(m);

// J0: the gate holds something other than zero, so the walk
// never runs and the poison survives.
h::poke16(m, GATE, 4);
h::poke16(m, CNT, 3);
stage(m, RECS, G690, G692);
call_189e2(m, "j0");
want(h::rd16(m, G690), 0x5A5A, "j0 a nonzero gate walks nothing");
vectors += 1;
print("j0 ok");

// J1: the gate open but the count zero, so again no call.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 0);
stage(m, RECS, G690, G692);
call_189e2(m, "j1");
want(h::rd16(m, G690), 0x5A5A, "j1 a count of 0 walks nothing");
vectors += 1;
print("j1 ok");

// J2: one record, so its words reach the published cells.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 1);
stage(m, RECS, G690, G692);
call_189e2(m, "j2");
want(h::rd16(m, G690), 0x1100, "j2 record 0 published");
want(h::rd16(m, G692), 0x2200, "j2 record 0 second word");
vectors += 1;
print("j2 ok");

// J3: three records, and the last one wins, which pins the
// stride and the count together.
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 3);
stage(m, RECS, G690, G692);
call_189e2(m, "j3");
want(h::rd16(m, G690), 0x1102, "j3 the third record wins");
want(h::rd16(m, G692), 0x2202, "j3 its second word too");
vectors += 1;
print("j3 ok");

// J4: a record whose +0x0A byte is $FF publishes nothing, so
// with only that one in the count the poison survives. This is
// $18A1E's own gate rather than the walk's, and it is here so
// J2's pass cannot be read as "any call publishes".
h::poke16(m, GATE, 0);
h::poke16(m, CNT, 1);
stage(m, RECS, G690, G692);
h::poke8(m, RECS + 0x0A, 0xFF);
call_189e2(m, "j4");
want(h::rd16(m, G690), 0x5A5A, "j4 a skipped record publishes nothing");
vectors += 1;
print("j4 ok");

print("diff_189e2: " + vectors + " vectors ok");
