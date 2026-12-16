// REACHABILITY CENSUS UNDER A RECORDED MOVIE, for routines attract
// never enters.
//
// census.rhai beside this one answers the same question for attract and
// is what tools/candidates.py drives. This one takes a movie path as
// well, so a mode the demo loop cannot reach - the cartridge's own
// diagnostic screens, behind the service switch - can be censused the
// same way. The two together say whether an unreachable routine is
// unreachable in the GAME or only in the demo.
//
// LENIENT ON THE ROM SET for ab_sub.rhai's reason: a movie recorded
// against the stock set has to replay on ours, which differ by the ROM3
// chips in the empty sockets.
//
// Driven by tools/movie_census.py, which builds the address list and
// cross-references the result; `make census MOVIE=... MAME_ROMS=...`
// is the front door. By hand:
//
//   phosphor-script run tests/phosphor/movie_census.rhai \
//     --machine marblemadness <roms> \
//     --define addrs=1ABD4,13ADE:/tmp/some_movie:7450
//
// One --define carries one string and phosphor-script honours one, so
// the movie path and the frame bound are appended after COLONS with no
// second key - addresses first, since they are bare hex and cannot
// contain one. Omit the path to census attract instead; omit the bound
// for the 9000-frame default.
//
// THE FRAME BOUND IS THE MOVIE'S OWN SPAN, passed as a third field,
// because getting it wrong looks exactly like a routine that is never
// reached. A 4000-frame bound on a 7450-frame movie censused the boot
// and the wait before the screens and reported nothing entered; a
// 7200-frame one moved 38 routines that DID run into an imagined tail.
// `disasm replay --movie M --no-verify <roms>` with no --frames prints
// the span - "movie spans N" - so there is no need to guess it.
// STOPS IS A SAFETY VALVE AND MUST NOT BIND. At 6000 it silently
// truncated the widest pass there is: 221 addresses over 13435 frames
// of the high-score movie stopped recording new entries around frame
// 9183 and reported $1216A as never entered, when a targeted run finds
// it 40-plus times from 12652. A census that stops early does not look
// stopped - it looks like a routine that is never reached, which is
// the one conclusion this tool exists to draw. The loop also ends on
// FRAMES, so a high ceiling costs nothing when it is not reached.
let FRAMES = 9000;
let STOPS = 50000;

let spec = params.addrs.split(":");
let ADDRS = [];
for a in spec[0].split(",") {
    ADDRS.push(a.parse_int(16));
}

let WATCHED = ADDRS;

if spec.len() > 2 {
    FRAMES = spec[2].parse_int(10);
}

// THE SET MATTERS WHEN THE MOVIE WAS RECORDED ON OURS. Replay is
// open-loop, so a movie taken on build/romset-mod and replayed on the
// stock set drifts - the frames a routine is reported at are then the
// frames of a DIFFERENT session, even though the entries are real. A
// fourth field picks the set, so a recording can be censused on the
// build it came from.
let SET = "build/romset-stock";
if spec.len() > 3 && spec[3] != "" {
    SET = spec[3];
}

let m = open_lenient("marblemadness", SET);
if spec.len() > 1 && spec[1] != "" {
    m.load_movie_lenient(spec[1]);
}

// RETIRE A ROUTINE ONCE IT IS PROVEN LIVE. The first run of this hit
// its stop budget at frame 1544 with 6 of 221 entered, because $2893C
// fires 1499 times in the diagnostic screens and every one of those was
// a stop. A reachability audit does not need the 1500th hit, so an
// address comes off the watch list after CAP of them and its count is
// reported as "at least CAP". That is what lets a rare routine deeper
// in the movie be seen at all.
//
// EIGHT, NOT FORTY, and the difference is whether a wide pass finishes.
// 221 addresses retiring at 40 is nearly 9000 stops before the list
// even starts shrinking, which is how the high-score pass ran out of
// budget two thirds of the way through. The question here is whether a
// routine runs AT ALL; eight hits answer it and bound the worst case at
// about 1800. A row's warmup wants to know how often, and ab_sub
// counts that properly.
const CAP = 8;

let seen = #{};
let first = #{};
let capped = #{};
let stops = 0;
// A GAP IS NOT THE END, as in census.rhai: run_until throws when none
// of the addresses comes up inside its budget, and the budget's frames
// have run by then, so a quiet stretch is stepped over.
while stops < STOPS && m.frame_count() < FRAMES {
    let ok = true;
    try { m.run_until(0, ADDRS, 40); } catch { ok = false; }
    if !ok {
        continue;
    }
    let hit = m.pc(0);
    let k = "" + hit;
    if seen[k] == () {
        seen[k] = 1;
        first[k] = m.frame_count();
    } else {
        seen[k] = seen[k] + 1;
    }
    if seen[k] >= CAP {
        capped[k] = true;
        let rest = [];
        for a in ADDRS {
            if a != hit { rest.push(a); }
        }
        ADDRS = rest;
        if ADDRS.len() == 0 { break; }
    }
    m.step();
    stops += 1;
}

// OVER THE ORIGINAL LIST, not what is left of ADDRS: the watch list is
// shortened as routines are retired, so counting against it would
// report a share of the survivors.
let live = 0;
for a in WATCHED {
    let k = "" + a;
    if seen[k] != () {
        let n = "" + seen[k];
        if capped[k] == true { n = ">=" + seen[k]; }
        print("census " + a.to_hex() + " " + n + " " + first[k]);
        live += 1;
    }
}
print("diag_census: " + live + " of " + WATCHED.len() +
      " entered, " + stops + " stops, to frame " + m.frame_count());
