// REACHABILITY CENSUS: which routine entries does the game actually
// enter, and when does each first fire?
//
// THE QUESTION THAT GATES A PICK. Shim cost looks like the thing to
// rank candidates on and is not: $160D4 is a two-line shim with five
// call sites and is entered ZERO times in attract and zero times in
// the recorded game, so there is nothing to compare a port of it
// against. A routine that is never entered cannot be substituted at
// all, however cheap its shim, and first fire is also what a row's
// warmup has to be.
//
// Driven by tools/candidates.py, which passes the addresses and reads
// the `census` lines back. Run it directly with:
//   phosphor-script run tests/phosphor/census.rhai \
//     --machine marblemadness <roms> --define addrs=1ABD4,13ADE
//
// Addresses are BARE HEX, comma separated, because --define carries
// one string and phosphor-script honours one --define.
let FRAMES = 2600;
let STOPS = 900;
let WARMUP = 240;

let ADDRS = [];
for a in params.addrs.split(",") {
    ADDRS.push(a.parse_int(16));
}
let m = open_lenient("marblemadness", "build/romset-stock");
m.run_frames(WARMUP);

let seen = #{};
let first = #{};
let stops = 0;
// A GAP IS NOT THE END. run_until throws when none of the addresses
// comes up inside its budget, and that budget's frames have run by
// then, so a quiet stretch is stepped over rather than ending the
// census - which is the difference between seeing 5 candidates and
// seeing 28.
while stops < STOPS && m.frame_count() < FRAMES {
    let ok = true;
    try { m.run_until(0, ADDRS, 40); } catch { ok = false; }
    if !ok {
        continue;
    }
    let k = "" + m.pc(0);
    if seen[k] == () {
        seen[k] = 1;
        first[k] = m.frame_count();
    } else {
        seen[k] = seen[k] + 1;
    }
    // Off the entry, or the next run_until stops on it again.
    m.step();
    stops += 1;
}

let live = 0;
for a in ADDRS {
    let k = "" + a;
    if seen[k] != () {
        print("census " + a.to_hex() + " " + seen[k] + " " + first[k]);
        live += 1;
    } else {
        print("census " + a.to_hex() + " 0 -1");
    }
}
print("census-done " + live + " of " + ADDRS.len() + " reached by frame "
      + m.frame_count() + ", " + stops + " stops");
