// ab_ram.rhai - run our cartridge beside the real one and diff work RAM.
//
// Usage:
//   phosphor-script run tests/phosphor/ab_ram.rhai \
//     --machine marblemadness <roms>
//
// `m` is the REAL machine, pre-bound by --machine. This script opens
// OUR machine itself from build/romset, so both run in one process and
// neither needs a second invocation. Everything in PHOSPHOR_CHECKS
// drives one machine; this is the only check that drives two.
//
// WHY WORK RAM AND NOT A CALL TRACE. The obvious A/B is "do we call
// the same routines", and it is blocked on a map that does not exist:
// only about half our ports carry their ROM address in the symbol name
// (sis_13ee6 does, sis_hitbox and sis_freescan do not), and
// tools/coverage.py cannot supply the rest - it scans whole files for
// cited addresses, so it knows THAT an address is ported, not which C
// function is its subject. Work RAM needs no map at all: both machines
// use identical addresses, so a cell is a cell on both sides.
//
// WHAT A DIFFERENCE MEANS. Almost every one is "the real machine
// filled something we never fill", which is a worklist and not a
// correctness fault - our cartridge dispatches two master states and
// reaches a fraction of the frame. A cell that differs with a NON-zero
// value on our side is the interesting kind, and that count is
// reported separately.
//
// WHAT AGREEMENT MEANS, which is less than it looks. A region where
// both sides are all-zero agrees VACUOUSLY. The report prints the live
// byte count per region for exactly this reason: 100% agreement over a
// region that is blank on both machines is not evidence of anything.
//
// The frame is 1800, which docs/s2n-baseline.md establishes as
// deterministic in attract with no inputs - the same anchor the s2n
// checklist uses, so a difference here cannot be a timing artifact.

import "mach" as h;

const FRAME = 1800;

// Region table. Bounds are the object tables this project already
// knows: see src/board.c's B_ macros and src/slots.h. The last entry
// is EXCLUDED from the verdict rather than merely reported - our .bss
// and stack live from $401C28 up, so those bytes answer a different
// question on each machine and their agreement is meaningless.
fn regions() {
    [
        ["control words   $400000", 0x400000, 0x400017, true],
        ["player slots    $400018", 0x400018, 0x4001DB, true],
        ["collision boxes $4001DC", 0x4001DC, 0x40038F, true],
        ["FSM block       $400390", 0x400390, 0x4003FF, true],
        ["control         $400400", 0x400400, 0x40098B, true],
        ["text records    $40098C", 0x40098C, 0x4009A3, true],
        ["marbles         $4009A4", 0x4009A4, 0x400A9B, true],
        ["25 x $56        $400A9C", 0x400A9C, 0x401301, true],
        ["foes            $401302", 0x401302, 0x401481, true],
        ["ghosts          $401482", 0x401482, 0x40164F, true],
        ["36 x $10        $401650", 0x401650, 0x40188F, true],
        ["9 x $28         $401890", 0x401890, 0x4019F7, true],
        ["10 x $38        $4019F8", 0x4019F8, 0x401C27, true],
        ["our bss/stack   $401C28", 0x401C28, 0x401FFF, false]
    ]
}

// The floor the verdict is checked against, over the counted regions
// only. RAISE THIS as wiring lands - it is a regression guard, not a
// target, and a drop means our cartridge stopped filling something it
// used to fill. Recorded 2026-12-13 at 82% overall.
const FLOOR = 78;

let real = m;
let ours = open_lenient("marblemadness", "build/romset");
ours.load_elf("build/game.elf");

real.run_frames(FRAME);
ours.run_frames(FRAME - ours.frame_count());
if real.frame_count() != ours.frame_count() {
    throw "the two machines are at different frames (" +
          real.frame_count() + " and " + ours.frame_count() +
          "), so every difference below would be a timing artifact";
}
print("both machines at frame " + real.frame_count());
print("");
print("region                    agree   differ  blank-ours  live-real");

let tot_n = 0;
let tot_d = 0;
let tot_live = 0;
let ours_nonzero = [];
for reg in regions() {
    let lo = reg[1];
    let hi = reg[2];
    let counted = reg[3];
    let n = 0;
    let d = 0;
    let blank = 0;
    let live = 0;
    for a in lo..(hi + 1) {
        let r = real.read(0, a);
        let o = ours.read(0, a);
        n += 1;
        if r != 0 { live += 1; }
        if r != o {
            d += 1;
            if o == 0 {
                blank += 1;
            } else if ours_nonzero.len() < 24 {
                ours_nonzero.push([a, r, o]);
            }
        }
    }
    let pct = ((n - d) * 100) / n;
    let mark = if counted { "  " } else { " *" };
    print(reg[0] + mark + "  " + pct + "%  " + d + "/" + n +
          "  blank " + blank + "  live " + live);
    if counted {
        tot_n += n;
        tot_d += d;
        tot_live += live;
    }
}

let overall = ((tot_n - tot_d) * 100) / tot_n;
print("");
print("* excluded from the verdict: our .bss and stack live there");
print("counted: " + (tot_n - tot_d) + " of " + tot_n + " bytes agree (" +
      overall + "%), " + tot_live + " live on the real machine");

// The interesting kind of difference: a cell we fill with something
// the real machine does not have. "Blank on ours" is a gap; this is a
// disagreement, and it is what would catch a wrong port rather than a
// missing one.
if ours_nonzero.len() > 0 {
    print("");
    print("cells where BOTH are non-zero and they disagree - these are");
    print("the ones that mean a wrong value rather than a missing one:");
    for e in ours_nonzero {
        print("  $" + e[0].to_hex() + "  real $" + e[1].to_hex() +
              "  ours $" + e[2].to_hex());
    }
}

if overall < FLOOR {
    throw "work RAM agreement is " + overall + "%, below the " + FLOOR +
          "% floor: our cartridge stopped filling something it used to " +
          "fill. Compare against docs/ab-ram.md and find what regressed.";
}
print("");
print("ab_ram ok: " + overall + "% of counted work RAM agrees at frame " +
      FRAME + ", floor " + FLOOR + "%");
