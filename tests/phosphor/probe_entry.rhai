// probe_entry.rhai - the frame an oracle row's `from` should name.
//
//   phosphor-script run tests/phosphor/probe_entry.rhai \
//     --machine marblemadness ~/ws/mame-runtime/roms \
//     --define at=15BD0 --define movie=all_levels
//
// WHY NOT `make census`. The census answers "is this routine entered
// at all, and first when" against its own replay, and that is the
// right question for whether a routine can be substituted. It is NOT
// the frame an oracle row wants: oracle_effects replays on
// build/romset-stock with trace() armed, and its scan BREAKS on the
// first run_until that does not meet the PC within 300 frames. So a
// `from` more than 300 frames before a call reports "no probe ran"
// however many hits the census counted - which cost three windows on
// $26B2A and one on $15BD0 before this script existed.
//
// It reports entries on the SAME machine the oracle builds, so the
// number it prints can be pasted into a row.

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

fn movie_path(name) {
    if name == "all_levels" {
        "tests/phosphor/movies/marblemadness-all-levels-highscore.phmi"
    } else if name == "full_playthrough" {
        "tests/phosphor/movies/marblemadness-full-playthrough.phmi"
    } else {
        name
    }
}

let AT = 0;
try { if params.at != () { AT = parse_int("" + params.at, 16); } } catch { }
if AT == 0 { throw "pass --define at=<hex rom address>"; }
let MOVIE = "";
try { if params.movie != () { MOVIE = "" + params.movie; } } catch { }
let LIMIT = 13000;
try { if params.limit != () { LIMIT = parse_int("" + params.limit); } }
catch { }

let m = open_lenient("marblemadness", "build/romset-stock");
m.load_elf("build/rom3.elf");
m.trace(true);
m.detect_hangs();
if MOVIE != "" { m.load_movie_lenient(movie_path(MOVIE)); }

print("looking for $" + AT.to_hex() + " on romset-stock" +
      (if MOVIE == "" { ", attract" } else { ", " + MOVIE }));

// THE SAME STEP THE ORACLE TAKES, 300 frames at a time, so a hit here
// is a hit there. Reported as a list because a row wants a window with
// SEVERAL calls in it, not just the first.
let found = [];
let scanned = 0;
while scanned < LIMIT && found.len() < 12 {
    let ok = true;
    try { m.run_until(0, [AT], 300); } catch { ok = false; }
    if !ok || m.pc(0) != AT {
        scanned += 300;
        continue;
    }
    found.push(m.frame_count());
    m.step();
    scanned += 1;
}

if found.len() == 0 {
    print("NOT REACHED in " + LIMIT + " frames of scanning.");
} else {
    print("entered at frames: " + found);
    print("");
    print("a row wants `from` just below the first of those, because");
    print("the oracle's scan stops at the first 300-frame miss.");
}
