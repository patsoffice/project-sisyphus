// oracle_grid.rhai - does our $1CABA write the grid Atari's writes, on
// every arm of its class dispatch?
//
// IT EXISTS BECAUSE THE PORT IS 68010 ASSEMBLY. src/heightfield.c
// compiles to asm under __m68k__ and to C everywhere else, so
// test_heightfield exercises the specification and not the code the
// board runs. Every other substituted routine has a host test standing
// behind its oracle rows; this one does not, and that is the whole
// reason for a second instrument.
//
// IT DOES NOT REPLACE THE $1CABA ROW IN oracle_effects.rhai, and the two
// answer different questions. That row's probes are the GAME's own calls
// at the real call site, so it is evidence about what the game reaches;
// this one POKES the query tile, so it is evidence about what the code
// does. Neither subsumes the other and the teeth test below is what
// says so: of twelve deliberate breaks, the effects row caught seven and
// this caught eleven, and only together do they cover all twelve.
//
// THE SWEEP IS CHECKED, NOT ASSUMED. At the bare warmup every corner
// takes the flat arm, and a comparison confined to one arm agrees with a
// port whose other four are broken. A run that fails to reach all five
// arms FAILS here rather than reporting what it did reach, because the
// tile list is the thing most likely to rot: it is a set of magic
// coordinates chosen against one level's terrain.
//
// WHAT IT COMPARES is the whole of sis_heightgrid, $401C28 through
// $401C48: four tiles of four corner words, written in the order 0, 2,
// 1, 3. That is the routine's entire output.
//
// THE TEETH TEST IS IN THE HISTORY AND HAS TO BE RE-RUN, not trusted.
// Break an arm in src/heightfield.c, `make all MAME_ROMS=...`, and watch
// the row fail. MAKE ALL, NOT `make build/rom3.elf`: the emulator runs
// the CHIPS, and load_elf supplies symbols, not code. Rebuilding the ELF
// alone leaves the previous image executing and every break reads as
// "not caught" - which is how eleven breaks once reported clean against
// code that was never in the machine.
const SET_STOCK = "build/romset-stock";
const ELF = "build/rom3.elf";
const MOVIE = "tests/phosphor/movies/marblemadness-all-levels-highscore.phmi";
// The planted stack is oracle_effects.rhai's, for its reasons: 2KB of
// debug scratch RAM outside every region the program addresses, and a
// sentinel the routine cannot reach by itself.
const CALL_SP = 0x500780;
const SENTINEL = 0x3FFFFE;
const CEILING = 200000;
const WARM = 370;
const TILE_X = 0x400696;
const TILE_Y = 0x400698;
const GRID = 0x401C28;
const GRID_LEN = 32;

// THE FIVE WAYS OUT OF THE CLASS DISPATCH, by the address each arm
// starts at. $1CBD6 AND NOT $1CBD0: $1CBD0 is the shared `code >= $1000`
// test that the FLAT arm also goes through, so watching it would report
// "bit-select reached" on a sweep that only ever ran flat. Naming the
// wrong address is how a coverage line comes to lie about the thing it
// exists to measure.
const ARM_PC = [0x1CB76, 0x1CBC0, 0x1CBD6, 0x1CC2E, 0x1CC42];
const ARM_NAME = ["profile", "chase", "bit-select", "flat", "zero"];

fn belong(v) { [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF] }
fn beword(v) { [(v >> 8) & 0xFF, v & 0xFF] }

// Plant one call and answer [grid bytes, arms reached], or () if it
// never came back through the sentinel.
fn probe(m, base, entry, tx, ty) {
    m.restore(base);
    m.write_bytes(0, global::TILE_X, beword(tx));
    m.write_bytes(0, global::TILE_Y, beword(ty));
    // POISONED FIRST, so a routine that writes NOTHING is not mistaken
    // for one that agrees: without this the two legs would compare what
    // the previous call left behind.
    let poison = [];
    for _i in 0..global::GRID_LEN { poison.push(0xA5); }
    m.write_bytes(0, global::GRID, poison);
    m.write_bytes(0, global::CALL_SP, belong(global::SENTINEL));
    m.set_reg(0, "A7", global::CALL_SP);
    m.set_reg(0, "PC", entry);
    let hit = [false, false, false, false, false];
    let n = 0;
    while n < global::CEILING {
        m.step();
        n += 1;
        let pc = m.pc(0);
        if pc == global::SENTINEL {
            let got = [];
            for i in 0..global::GRID_LEN { got.push(m.read(0, global::GRID + i)); }
            return [got, hit];
        }
        for i in 0..5 { if pc == global::ARM_PC[i] { hit[i] = true; } }
    }
    ()
}

fn show(bytes) {
    let s = "";
    for b in bytes { s += " " + b; }
    s
}

let m = open_lenient("marblemadness", global::SET_STOCK);
m.load_elf(global::ELF);
m.load_movie_lenient(global::MOVIE);
m.detect_hangs();
m.run_frames(global::WARM);
let base = m.snapshot();
let shim = m.address(0, "rom3_1caba");

// THE TILES, AND WHY THESE. row = tile_y + 1 + tile_x - $15 and col =
// $15 - tile_x + (row >> 1), and the extract tables hold 22 columns. The
// ROM bounds NEITHER, so a pair whose col left the table would compare
// two reads of the same wild memory and prove nothing: every pair below
// keeps col in 0..21. x = 20 walks row 0..40 with col 1..21, which is
// the bulk of the sweep and reaches the bit-select, flat and zero arms.
let cases = [];
for y in 0..41 { cases.push([20, y]); }
// The rest were found by scanning for the arms that walk does not
// reach, which is work this file should not make anybody repeat.
cases.push([16, 16]);    // the link chase, $1CBC0
cases.push([24, 28]);    // the profile arm
cases.push([28, 32]);    // the profile arm again, a different key
// THE PROFILE ARM'S FOURTH CORNER ON ITS ZERO PATH. No tile above
// reaches it and neither does any call in the effects row's window: one
// `clr.w` that BOTH instruments agreed with while it was writing $4321.
// Found by planting that marker and sweeping for a grid carrying it.
cases.push([28, 28]);
cases.push([28, 34]);
cases.push([34, 28]);
cases.push([10, 0]);     // row -10: below the level
cases.push([100, 80]);   // row 160: at or past the level's last row

let fails = [];
let agreed = 0;
let seen = [false, false, false, false, false];
for c in cases {
    let want = probe(m, base, 0x1CABA, c[0], c[1]);
    let got = probe(m, base, shim, c[0], c[1]);
    if want == () || got == () {
        fails.push("tile " + c[0] + "," + c[1] + ": a planted call never returned");
        continue;
    }
    for i in 0..5 { if want[1][i] { seen[i] = true; } }
    if want[0] != got[0] {
        // The arms the ROM took, so a finding says which arm to read.
        let arm = "";
        for i in 0..5 { if want[1][i] { arm += " " + global::ARM_NAME[i]; } }
        fails.push("tile " + c[0] + "," + c[1] + ", arms" + arm +
                   ":\n    ROM " + show(want[0]) + "\n    ours" + show(got[0]));
        continue;
    }
    agreed += 1;
}

let reached = "";
for i in 0..5 {
    if seen[i] { reached += " " + global::ARM_NAME[i]; }
    else { fails.push("the " + global::ARM_NAME[i] + " arm is never reached - " +
                      "this sweep says nothing about it, whatever it agrees on"); }
}

if fails.len() > 0 {
    for f in fails { print("FAIL " + f); }
    throw "grid oracle: " + fails.len() + " finding(s) over " + cases.len() +
          " query tiles";
}
// NOT reached.trim(): Rhai's trim() changes the string in place and
// answers unit, so a trimmed summary prints an EMPTY arm list beside a
// pass, which is the one thing this line exists to rule out.
print("grid oracle ok: " + agreed + " query tiles, agreeing on all " + GRID_LEN +
      " bytes of sis_heightgrid, over every arm of the class dispatch:" +
      reached);
