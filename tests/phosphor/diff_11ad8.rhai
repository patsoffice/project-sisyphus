// diff_11ad8.rhai - ROM-vs-C differential for $11AD8, the high
// score restore, ported as sis_scores_default. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11ad8.rhai \
//     --machine marblemadness <roms>
//
// The routine hands the BIOS service at $01B4 one stride-8
// entry of the $1EEA0 table at a time, from the index its
// argument gives up to 9. It has no state and no answer, so the
// observable is the argument pairs and how many of them there
// are, which is what this pins.
//
// THE COUNTER IS A BYTE compared against 10, and it starts from
// the argument. An index past 9 therefore does NOT clamp: it
// counts up through 255 and wraps before it reaches 10. J3 only
// shows the cheap half of that, an argument of exactly 10
// making no calls at all, because driving the wrap would mean
// stepping over 246 of them.
//
// Same technique as diff_1493c.rhai: break at the callee, read
// the two arguments the caller pushed, then return by hand so
// the BIOS routine never runs. The index is at (a7+4) and the
// table pointer at (a7+8), the ROM pushing the pointer first.
//
// THAT TECHNIQUE IS WHY THIS SCRIPT WAS RESTORED RATHER THAN
// REPLACED. Reading the pair at the call is the only witness
// that sees which record goes to which rank directly, and it
// cost nothing to keep: a replacement written from scratch
// checked the table instead and could not tell a stride of 8
// from one of 4 until the BIOS had packed six entries.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $11AD8 is substituted, so the
// entry patch has to be in the image under test; the dormant
// version of this script opened the stock set and compared
// Atari's code with itself.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// THE TABLE MOVED WITH THE DATA, the same way the return address
// above moved with the code. $11AD8 hands $01B4 the address of the
// carried sis_defscores now, so $1EEA0 is a byte of Atari's image
// that nothing reads: the base comes from the ELF, and a build that
// dropped the array fails here rather than comparing against a
// constant that would still be in the ROM.
let TAB = ();
try { TAB = m.address(0, "sis_defscores"); } catch { TAB = (); }
if TAB == () {
    throw "no symbol sis_defscores in build/rom3.elf: $11AD8 passes "
        + "its address to $01B4 and there is nothing to compare "
        + "against without it";
}

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Start the routine with one long argument and step over every
// $01B4 call, returning how many there were.
// Rhai does not carry top-level consts into function scope, so
// the table base is passed in rather than read from TAB here.
fn run(m, tab, first, expect, label) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, first);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x11AD8);

    let n = 0;

    while n < expect {
        m.run_until(0, 0x1B4, 40000);
        let sp = m.regs(0)["A7"];
        let ret = h::rd32(m, sp);
        let idx = h::rd32(m, sp + 4);
        let ptr = h::rd32(m, sp + 8);

        // THE RETURN ADDRESS MOVED WITH THE PORT. The dormant
        // version wanted $11B08, the instruction after Atari's
        // `jsr`, and that is now a byte of the entry patch: the
        // call comes from our body at $30000 and up. A range is
        // what is left of the check, and it still fails if the
        // call arrives from anywhere but the substituted image.
        if ret < 0x30000 || ret >= 0x40000 {
            throw label + " call " + n + " returns to $" +
                ret.to_hex() + ", which is outside ROM3";
        }
        want(idx, first + n, label + " call " + n + " index");
        want(ptr, tab + (first + n) * 8, label + " call " + n + " pointer");
        m.set_reg(0, "a7", sp + 4);
        m.set_reg(0, "pc", ret);
        n += 1;
    }
    m.run_until(0, 0x400160, 40000);
    h::check_clean(m, label);
}

h::arm_trap(m);

// J0: from 0, so all ten entries go through in order.
run(m, TAB, 0, 10, "j0");
vectors += 1;
print("j0 ok");

// J1: from 7, so only the last three.
run(m, TAB, 7, 3, "j1");
vectors += 1;
print("j1 ok");

// J2: from 9, the single-entry case.
run(m, TAB, 9, 1, "j2");
vectors += 1;
print("j2 ok");

// J3: from 10, which matches the counter at once and calls
// nothing. The loop tests BEFORE the body, which this is the
// only case to show.
run(m, TAB, 10, 0, "j3");
vectors += 1;
print("j3 ok");

// J4: THE OTHER HALF, and the only vector that lets $01B4 run.
// J0 to J3 step over the BIOS, so they pin WHICH record goes to
// WHICH rank and never see a record reach the table. This one
// boots, follows the pointer $428E works from, stains the fifty
// bytes and checks them against a recomputed packing: the
// score's low three bytes then its three initials folded into
// one base-40 word, upper cased, a space going to zero and a
// digit coming down by $15.
//
// WHY BOTH ARE HERE. A pointer that is right at the call cannot
// put a wrong record in the table, so J4 is not what catches a
// stride; what it catches is a table whose records are not where
// the map says, which the pair check cannot see because it
// compares the pointer against the same literal the port uses.
fn pack_initials(m, rec) {
    let acc = 0;
    for j in 0..3 {
        let b = h::rd8(m, rec + 4 + j);
        if b > 0x60 { b -= 0x20; }
        if b < 0x41 || b > 0x5A {
            if b == 0x20 { b = 0; } else { b -= 0x15; }
        } else {
            b -= 0x40;
        }
        if b > 0x27 { b = 0; }
        acc = acc * 40 + b;
    }
    return acc;
}

m.reset();
m.run_frames(330);
let base = h::rd32(m, 0x401FFC) + 0x1E;
if base < 0x401000 || base > 0x401FF0 {
    throw "the score table pointer at $401FFC reads " + base +
        ", which is not in cartridge RAM: the boot did not finish";
}

for i in 0..50 {
    h::poke8(m, base + i, 0x80 + i);
}
h::arm_trap(m);
h::plant(m, 0x401280, 0x11AD8, "j4", 40000, [4]);

for e in 0..10 {
    let at = base + e * 5;
    if e < 4 {
        for i in 0..5 {
            let exp = 0x80 + e * 5 + i;
            if h::rd8(m, at + i) != exp {
                throw "j4: entry " + e + " is below the argument and " +
                    "byte " + i + " reads " + h::rd8(m, at + i) +
                    ", not its stain " + exp;
            }
        }
    } else {
        let rec = 0x1EEA0 + e * 8;   // sis_defscores, not in scope here
        let score = h::rd32(m, rec);
        let ini = pack_initials(m, rec);
        let exp = [(score >> 16) & 0xFF, (score >> 8) & 0xFF,
                   score & 0xFF, (ini >> 8) & 0xFF, ini & 0xFF];
        for i in 0..5 {
            if h::rd8(m, at + i) != exp[i] {
                throw "j4: entry " + e + " byte " + i + " reads " +
                    h::rd8(m, at + i) + ", not " + exp[i] +
                    " as sis_defscores packs it";
            }
        }
    }
}
h::check_clean(m, "j4");
vectors += 1;
print("j4 ok");

print("diff_11ad8: " + vectors + " vectors ok - four stepping over " +
      "$01B4 for the rank and pointer of every call, one letting it " +
      "run and checking the fifty bytes it leaves");
