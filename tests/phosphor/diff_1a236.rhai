// diff_1a236.rhai - ROM-vs-C differential for $1A236, the round
// reset, ported as sis_round_reset. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a236.rhai \
//     --machine marblemadness <roms>
//
// Nineteen instructions: clear the state word at $400394 and
// $400662, set $400664 to 1, point $400474 at a long from the
// level directory, then run four calls in order. THE STOCK LEG'S
// DIRECTORY IS $2BE00 AND OURS IS sis_level_data; each leg is
// checked against the one its own code reads.
//
// THE TABLE INDEX IS ALWAYS ZERO AND THE ROM COMPUTES IT ANYWAY.
// $1A24C re-reads $400394 - which $1A238 has just cleared - sign
// extends it, scales by four and adds $2BE00. So the index is
// dead, every time, and the port keeps the read rather than
// folding it to a constant. J1 shows it cannot be anything else
// by poking a nonzero value in first and watching it still land
// on entry zero.
//
// ONE ARGUMENT SERVES FOUR CALLS. $1A266 pushes a single zero
// and $1A280 pops it once, so the three calls after $28C7E see
// that same zero at their own sp+4. Stepping over each call
// lets this read the argument back and show it is the one long.
//
// The callees themselves are stepped over: all four are ported
// and have their own differentials, and running them here would
// bury what this routine does under what they do.
//
// IT RUNS BOTH IMAGES, and the two legs do not break at the same
// places. ALL FOUR CALLEES ARE NOW SUBSTITUTED: our port calls
// sis_alpha_clear, sis_tiles_clear, sis_paint_rows and
// sis_palette_scatter DIRECTLY, so on the patched image nothing
// reaches $28C7E, $12174, $16F6C or $1A41E and a leg waiting at any
// of them would hang. The patched leg breaks at a symbol for every
// one, each leg collects the four subjects in the order it meets
// them, and the two orders are compared.
//
// $16F6C AND THEN $1A41E MOVED FROM THE SECOND GROUP TO THE FIRST as
// each was ported, which is what this file is here to survive. Neither
// move is visible from $1A236: nothing about this routine changed.
// Each was visible as a leg faulting on a run_until, having waited at
// a ROM entry our C no longer executes.
//
// THE PUSHED ARGUMENT IS A BOARD FACT. Atari pushes one zero for
// four calls; in C it is sis_alpha_clear's own argument and the
// other three take none. The stock leg asserts the sharing, the
// patched leg asserts only that the alpha clear gets a zero.

import "mach" as h;

const TABLE = 0x2BE00;
const STOCK_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";
const ROM3_ELF = "build/rom3.elf";

// The four calls in the order the ROM makes them. `sym` is the ROM3
// symbol the patched leg breaks at, or () where the call still goes
// to the ROM through a reverse entry; a routine that gets ported
// moves from the second form to the first, and until it does the
// patched leg waits forever at an entry nothing executes. All four
// have made that move. THE ORDER HERE IS NOT ITSELF A CHECK: both
// legs collect what they actually meet, and the comparison is between
// the two collections.
const SUBJECTS = [
    #{ "name": "alpha clear",    "at": 0x28C7E, "sym": "sis_alpha_clear" },
    #{ "name": "playfield clear","at": 0x12174, "sym": "sis_tiles_clear" },
    #{ "name": "level build",    "at": 0x16F6C, "sym": "sis_paint_rows" },
    #{ "name": "1A41E",          "at": 0x1A41E,
       "sym": "sis_palette_scatter" },
];

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Break at a callee, read the argument the caller left at
// (a7+4), then return by hand without running it.
fn through(m, entry, what) {
    m.run_until(0, entry, 40000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let arg = h::rd32(m, sp + 4);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    arg
}

fn start(m) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1A236);
}

h::arm_trap(m);

// ---------------- the stock leg ----------------

let m = open_lenient("marblemadness", STOCK_SET);
h::arm_trap(m);

// J0: the four cells and the four calls, in order.
h::poke16(m, 0x400394, 0x5A5A);
h::poke16(m, 0x400662, 0x5A5A);
h::poke16(m, 0x400664, 0x5A5A);
h::poke32(m, 0x400474, 0x5A5A5A5A);
start(m);
let a0 = through(m, 0x28C7E, "j0 first");
let a1 = through(m, 0x12174, "j0 second");
let a2 = through(m, 0x16F6C, "j0 third");
let a3 = through(m, 0x1A41E, "j0 fourth");
m.run_until(0, 0x400160, 40000);
h::check_clean(m, "j0");
want(h::rd16(m, 0x400394), 0, "j0 the level word clears");
want(h::rd16(m, 0x400662), 0, "j0 $400662 clears");
want(h::rd16(m, 0x400664), 1, "j0 $400664 takes 1");
want(h::rd32(m, 0x400474), h::rd32(m, TABLE), "j0 $400474 takes entry 0");
want(a0, 0, "j0 the pushed argument is zero");
want(a1, 0, "j0 and the second call sees the same long");
want(a2, 0, "j0 and the third");
want(a3, 0, "j0 and the fourth");
vectors += 1;
print("j0 ok");

// J1: a nonzero level word going in still lands on entry zero,
// because the clear happens before the read.
h::poke16(m, 0x400394, 3);
h::poke32(m, 0x400474, 0x5A5A5A5A);
start(m);
through(m, 0x28C7E, "j1 first");
through(m, 0x12174, "j1 second");
through(m, 0x16F6C, "j1 third");
through(m, 0x1A41E, "j1 fourth");
m.run_until(0, 0x400160, 40000);
h::check_clean(m, "j1");
want(h::rd32(m, 0x400474), h::rd32(m, TABLE),
     "j1 a nonzero level word still picks entry 0");
vectors += 1;
print("j1 ok");

// ---------------- the patched leg ----------------

let p = open_lenient("marblemadness", SUB_SET);
p.load_elf(ROM3_ELF);
h::arm_trap(p);

// THE TWO LEGS READ DIFFERENT DIRECTORIES, and that is the whole point
// of carrying the terrain. $2BE00 is Atari's; our port reads
// sis_level_data in ROM3, so entry 0 is sis_l1_header and not $2BEE2.
// Comparing this leg against $2BE00 would be comparing our answer with
// the table we stopped using. Resolved rather than written down,
// because the address moves with every build.
let p_table = ();
try { p_table = p.address(0, "sis_level_data"); } catch { p_table = (); }
if p_table == () {
    throw "1a236: build/rom3.elf has no sis_level_data, so the " +
          "patched leg has no directory to check entry 0 against";
}

// Where each call lands on this image: a symbol for every one of the
// four, now that none of them is a reverse entry. A
// symbol that is not in the image would make run_until a no-op and
// the leg would collect nothing, so it is named as an error here
// rather than discovered as an empty list.
let stops = [];
let by_addr = #{};
for sub in SUBJECTS {
    let a = sub.at;
    if sub.sym != () {
        let found = ();
        try { found = p.address(0, sub.sym); } catch { found = (); }
        if found == () {
            throw "1a236: build/rom3.elf has no " + sub.sym +
                  ", so the patched leg cannot see the " + sub.name;
        }
        a = found;
    }
    stops.push(a);
    by_addr[`${a}`] = sub.name;
}
vectors += 1;

// K0: the same staging, and the same four cells, on our image.
h::poke16(p, 0x400394, 0x5A5A);
h::poke16(p, 0x400662, 0x5A5A);
h::poke16(p, 0x400664, 0x5A5A);
h::poke32(p, 0x400474, 0x5A5A5A5A);
start(p);

// STOPS AT WHICHEVER COMES NEXT, not at the one expected next, so an
// EXTRA call shows up as a fifth entry. A loop that ran to each in
// turn would step over the first of a doubled call and run the
// second for real on the way to the next subject.
let order = [];
let alpha_arg = -1;
let guard = 0;
loop {
    p.run_until(0, stops, 40000);
    let pc = p.regs(0)["PC"];
    let name = by_addr[`${pc}`];
    if name == () {
        throw "1a236 patched leg: stopped at " + pc +
              ", which is none of the four";
    }
    let sp = p.regs(0)["A7"];
    if name == "alpha clear" && order.len() == 0 {
        alpha_arg = h::rd32(p, sp + 4);
    }
    let ret = h::rd32(p, sp);
    p.set_reg(0, "a7", sp + 4);
    p.set_reg(0, "pc", ret);
    order.push(name);
    if ret == 0x400160 { break; }
    guard += 1;
    if guard > 10 {
        throw "1a236 patched leg: still calling after 10 steps";
    }
}

want(h::rd16(p, 0x400394), 0, "k0 the level word clears");
want(h::rd16(p, 0x400662), 0, "k0 $400662 clears");
want(h::rd16(p, 0x400664), 1, "k0 $400664 takes 1");
want(h::rd32(p, 0x400474), h::rd32(p, p_table),
     "k0 $400474 takes entry 0");
want(alpha_arg, 0, "k0 the alpha clear is given row 0");
vectors += 1;
print("k0 ok");

// K1: the same nonzero level word, on our image.
h::poke16(p, 0x400394, 3);
h::poke32(p, 0x400474, 0x5A5A5A5A);
start(p);
for sub in SUBJECTS {
    p.run_until(0, stops, 40000);
    let sp = p.regs(0)["A7"];
    let ret = h::rd32(p, sp);
    p.set_reg(0, "a7", sp + 4);
    p.set_reg(0, "pc", ret);
}
want(h::rd32(p, 0x400474), h::rd32(p, p_table),
     "k1 a nonzero level word still picks entry 0");
vectors += 1;
print("k1 ok");

// ---------------- the two legs agree ----------------

let stock_order = ["alpha clear", "playfield clear", "level build", "1A41E"];
if order.len() != stock_order.len() {
    throw "1a236: the ROM makes " + stock_order.len() +
          " calls and ours makes " + order.len();
}
for i in 0..order.len() {
    if order[i] != stock_order[i] {
        throw "1a236: call " + (i + 1) + " is the " + stock_order[i] +
              " in the ROM and the " + order[i] + " in ours";
    }
}
vectors += 1;

print("diff_1a236: " + vectors + " vectors ok - the four cells and " +
      "the four calls in order on both images, the one pushed long " +
      "shared across all four on the board, and the dead index that " +
      "is computed anyway");
