// ab_grid.rhai - the tilemap staging grid, compared at the SAME EVENT
// on both machines.
//
//   phosphor-script run tests/phosphor/ab_grid.rhai \
//     --machine marblemadness <roms>
//
// WHY THIS EXISTS. Three separate comparisons of $400A9C produced
// three leads that evaporated, all for one reason: they sampled the
// two boards at different moments. ab_ram diffs at a fixed frame and
// ab_writers matches on frame count, and neither is the same thing as
// "the same point in the work". A grid half-built on one side against
// a grid fully built on the other differs everywhere and says nothing.
//
// The event here is the Nth entry to the terrain classifier - $1AA38
// on the board, sis_1aa38 in ours - which is called once per row. At
// that moment the grid holds what the paint and the patch list put
// there for the row about to be classified, on both machines, and a
// difference is a real difference.
//
// It advances both machines call by call rather than restarting, so
// the first differing N is found in one pass. It stops at the first
// one, because after that the grids diverge for a reason already
// found and the rest is noise.
//
// NEEDS THE BUILD WIRED. board.c declines $16EC6 while the fault it
// causes is open, and with it declined our side never reaches the
// classifier at all - the script says so rather than reporting an
// empty grid as agreement.

const CELLS = 0x400A9C;
// 24 rows at $B0: what sis_1a444 walks and what terrain.c:479 clears.
const SPAN = 0x1080;
// Rows are classified one per call; ours faults partway through 17.
const CALLS = 16;

fn advance(mach, at, label) {
    let ok = true;
    try { mach.run_until(0, [at], 60); } catch { ok = false; }
    if !ok || mach.regs(0)["PC"] != at {
        return false;
    }
    // Step off the entry so the next run_until cannot re-hit it.
    let g = 0;
    while g < 600 {
        mach.step();
        if mach.regs(0)["PC"] != at { break; }
        g += 1;
    }
    true
}

fn diff_grid(a, b, base, span) {
    let out = [];
    let n = 0;
    let i = 0;
    while i < span {
        let x = (a.read(0, base + i) << 8) | a.read(0, base + i + 1);
        let y = (b.read(0, base + i) << 8) | b.read(0, base + i + 1);
        if x != y {
            n += 1;
            if out.len() < 6 {
                let row = i / 0xB0;
                let cell = (i % 0xB0) / 8;
                let word = (i % 8) / 2;
                out.push("+$" + i.to_hex() + " (row " + row + " cell " +
                         cell + " w" + word + ") real $" + x.to_hex() +
                         " ours $" + y.to_hex());
            }
        }
        i += 2;
    }
    [n, out]
}

let real = open("marblemadness", "/home/pjl/ws/mame-runtime/roms");
let ours = open_lenient("marblemadness", "build/romset");
ours.load_elf("build/game.elf");
let mine = ours.address(0, "sis_1aa38");

// The first build lands around frame 316, so walk up to just short of
// it before stepping call by call. Without this the per-call bound
// below would have to span three hundred frames and the first
// run_until would swallow the whole boot.
real.run_frames(300);
ours.run_frames(300);

let found = false;
let k = 1;
while k <= CALLS {
    if !advance(real, 0x1AA38, "real") {
        print("real never reached classifier call " + k + "; stopping");
        break;
    }
    if !advance(ours, mine, "ours") {
        print("ours never reached classifier call " + k + ".");
        print("If board.c still declines .level/.build, that is why: " +
              "wire them to use this script.");
        break;
    }
    let d = diff_grid(real, ours, CELLS, SPAN);
    print("call " + k + ": real frame " + real.frame_count() +
          ", ours frame " + ours.frame_count() + ", " + d[0] +
          " words differ");
    if d[0] != 0 {
        for line in d[1] { print("   " + line); }
        // The rows that differ are what to chase, NOT the row this
        // call is about to read: the whole pass is painted before the
        // first row is classified, so a difference at call 1 is the
        // paint's, wherever in the grid it lands.
        print("FIRST DIVERGENCE at classifier call " + k + ". The rows" +
              " named above are where to look - the pass paints the" +
              " whole grid before classifying any of it, and the" +
              " per-pass clear ran first, so these are writes the" +
              " paint or the patch list made on one board only.");
        found = true;
        break;
    }
    k += 1;
}
if !found && k > CALLS {
    print("the grid agrees at every one of " + CALLS +
          " classifier calls; the divergence is later or elsewhere");
}
