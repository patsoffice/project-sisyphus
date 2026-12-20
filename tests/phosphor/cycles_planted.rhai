// cycles_planted.rhai - cost a routine ab_cycles cannot reach.
//
// WHY THIS EXISTS. ab_cycles warms two machines and times each one's own
// calls, which needs both to be running the same part of the game. For a
// routine gated on the LEVEL WORD that is impossible: $1912C wants it at
// 4 and $1844A at 3, neither runs in attract or the diagnostic menu, and
// driving both from the all-levels recording puts the control machine on
// level word 4 and the substituted one on 1 - the open-loop drift in a
// played game is wide enough to change which level is being played. Our
// port then returns on its gate while Atari's walks nine records, and
// the ratio compares a gate check with a full walk. $1912C read 0.03x
// that way, which is a vacuous number rather than a fast one.
//
// SO BOTH CALLS ARE PLANTED FROM ONE SNAPSHOT, the way
// oracle_effects.rhai compares writes: warm once, snapshot, run Atari's
// entry, restore, run our shim. The two see byte-identical memory, so
// the gate resolves the same way for both and the costs are comparable
// by construction. There is no second run to drift from.
//
// BY HAND RATHER THAN plant_call, because a CallOutcome carries writes
// and no cycle count, and the machine exposes no cycle counter either.
// m.step() steps ONE CYCLE - ab_cycles.rhai's own wrapper split depends
// on that - so counting steps to the sentinel IS the cost.

const SET_STOCK = "build/romset-stock";
const SET_MOD = "build/romset-mod";
const ELF = "build/rom3.elf";
const MOVIE = "tests/phosphor/movies/marblemadness-all-levels-highscore.phmi";

// Shared with oracle_effects.rhai: a scratch stack well clear of
// Atari's, and a ROM address the routine cannot reach by itself, so
// "stopped at the sentinel" means "returned".
const CALL_SP = 0x401C00;
const SENTINEL = 0x3FFFFE;

// A planted call that never returns is a hang, not a slow routine. The
// longest costed here is under 6000 cycles; 200000 is four frames of
// 68010 and leaves no doubt.
const CEILING = 200000;

let rows = [
    #{
        // The level 5 record walk. Level 5 runs frames 9020 to 13310,
        // measured off the level word, and the first call after a 9040
        // warmup is at frame 9332 - sparse, which is its own reason
        // ab_cycles could not reach it.
        "name": "1912C", "at": 0x1912C, "shim": "rom3_1912c",
        "from": 9340,
    },
    #{
        // The level 4 wave driver, gated on the level word holding 3
        // AND the arm byte at $400760. Level 4 runs 6160 to 9020.
        "name": "1844A", "at": 0x1844A, "shim": "rom3_1844a",
        "from": 6200,
    },
    #{
        // The enemy facing pick. Here not because a level gate hides it
        // from ab_cycles but because ATTRACT NEVER ENTERS IT AT ALL -
        // the demo plays level 1 and these enemies are not there. Same
        // consequence either way: no pairing, so no ab_cycles row.
        // Shares $1912C's window, firing from frame 9183.
        "name": "1953E", "at": 0x1953E, "shim": "rom3_1953e",
        "from": 9040,
    },
    #{
        // The display-queue splice. Movie-only like $1953E, and the
        // ONLY board measurement it has: oracle_effects found no window
        // supplying a call that writes, so the cost is all there is.
        "name": "18F46", "at": 0x18F46, "shim": "rom3_18f46",
        "from": 2110,
    },
    /* The t789 movement family, all four movie-only on $1953E's
     * window. Measured here for the same reason $1953E is: attract
     * never enters them, so ab_cycles has no pair of builds to run. */
    #{
        "name": "19460", "at": 0x19460, "shim": "rom3_19460",
        "from": 9040,
    },
    #{
        "name": "193D8", "at": 0x193D8, "shim": "rom3_193d8",
        "from": 9040,
    },
    #{
        "name": "1937C", "at": 0x1937C, "shim": "rom3_1937c",
        "from": 9040,
    },
    #{
        "name": "19976", "at": 0x19976, "shim": "rom3_19976",
        "from": 9040,
    },
];

let ONLY = "";
try { if params.only != () { ONLY = "" + params.only; } } catch { ONLY = ""; }
if ONLY != "" { print("cycles_planted: ONLY " + ONLY); }

fn belong(v) {
    [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]
}

// Plant one call and return the cycles it took, or -1 if it never
// reached the sentinel.
fn cost(m, entry) {
    m.write_bytes(0, global::CALL_SP, belong(global::SENTINEL));
    m.set_reg(0, "A7", global::CALL_SP);
    m.set_reg(0, "PC", entry);
    let n = 0;
    while n < global::CEILING {
        m.step();
        n += 1;
        if m.pc(0) == global::SENTINEL { return n; }
    }
    -1
}

let fails = [];
let lines = [];

for r in rows {
    if ONLY != "" && r.name.to_upper() != ONLY.to_upper() { continue; }

    // ONE MACHINE, ONE SNAPSHOT, BOTH COSTS, and the STOCK set is what
    // makes that possible: it carries the ROM3 chips in the empty
    // sockets but NOT the patched entries, so Atari's $1912C is still
    // Atari's and rom3_1912c is still resolvable. Planting the first
    // runs the ROM and planting the second runs ours, from memory that
    // is byte-identical because the snapshot is the same one.
    //
    // TWO MACHINES WAS THE FIRST ATTEMPT AND IT CANNOT WORK. Warmed to
    // the same frame, the stock set read level word 4 and the mod set 1
    // - so the gate resolved differently and the costs were of
    // different work. That is the same failure ab_cycles has, moved.
    let m = open_lenient("marblemadness", global::SET_STOCK);
    m.load_elf(global::ELF);
    m.load_movie_lenient(global::MOVIE);
    m.detect_hangs();
    m.run_frames(r.from);
    let lvl = m.read(0, 0x400394) * 256 + m.read(0, 0x400395);
    let shim = m.address(0, r.shim);

    let base = m.snapshot();
    let rom = cost(m, r.at);
    m.restore(base);
    let our = cost(m, shim);

    if rom < 0 || our < 0 {
        fails.push(r.name + ": a planted call did not reach the sentinel" +
                   " (rom " + rom + ", ours " + our + ")");
        continue;
    }

    // Hundredths, printed as a whole part and a padded fraction. The
    // first version was `"0." + ratio`, which read 281 against 205 as
    // 0.137x instead of 1.37x - every ratio over parity came out ten
    // times too small, and $1844A is over parity.
    let ratio = (our * 100) / rom;
    let whole = ratio / 100;
    let frac = ratio % 100;
    lines.push("  $" + r.name + ": ROM " + rom + " cycles, ours " + our +
               " -- " + whole + "." +
               (if frac < 10 { "0" } else { "" }) + frac +
               "x   (planted, level word " + lvl + ")");
}

for l in lines { print(l); }
print("cycles_planted: " + lines.len() + " routine(s), " +
      fails.len() + " findings");
for f in fails { print("  " + f); }
if fails.len() != 0 {
    throw "cycles_planted: " + fails.len() + " findings";
}
