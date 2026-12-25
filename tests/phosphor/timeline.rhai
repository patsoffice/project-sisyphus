// WHEN EACH RECORD KIND IS LIVE, over a recorded movie.
//
// Samples every record of every typed array plus the 25 drive records
// at a fixed frame interval and prints each liveness transition with
// the level word at the time. It answers "what is on the playfield,
// when" from the machine rather than from a screenshot, which is what
// lets a creature be tied to a record array.
//
// `make timeline MOVIE=<path> FRAMES=<span> MAME_ROMS=<dir>`. Report
// only: nothing here can fail, so read the output rather than the exit
// status.
//
// LIVE IS `+$18 == 1`, NOT `+$18 != 0`. Before a level seeds an array
// those bytes are cell-block paint - $3F and $40 are the usual values,
// and the bird array's base sits inside sis_cells - so a `!= 0` test
// reports all 59 records live during attract and the output is
// meaningless. docs/record-format.md measured type 4 as "+$18 of 1" and
// that is the test.
//
// THE FLAVOR IS NOT READY WHEN THE RECORD GOES LIVE. +$18 and +$1F are
// written by different instructions, so a sample that catches the
// liveness write can precede the flavor write and read paint: the first
// version of this reported flavors $00, $88 and $B8, none of which is a
// real object kind. Flavor is therefore tracked as its OWN transition
// while a record is live, which both fixes the artifact and gives the
// flavor history for free.
//
// THE FRAME BOUND IS THE MOVIE'S OWN SPAN. Short and the tail reads as
// an empty playfield; `disasm replay --movie M --no-verify <roms>`
// prints "movie spans N".
//
// LENIENT ON THE ROM SET for movie_census.rhai's reason: a movie taken
// on the stock chips has to replay on ours, which differ by the ROM3
// chips in the empty sockets.

let spec = params.spec.split(":");
let MOVIE = spec[0];
let FRAMES = 13435;
let STEP = 10;
let SET = "build/romset-stock";
if spec.len() > 1 && spec[1] != "" { FRAMES = spec[1].parse_int(10); }
if spec.len() > 2 && spec[2] != "" { STEP = spec[2].parse_int(10); }
if spec.len() > 3 && spec[3] != "" { SET = spec[3]; }

// name, base, stride, count. Every one of these agrees on the first
// $1C bytes, so status is at +$18 and mode at +$1A in all of them; the
// drive records carry a flavor at +$1F that the typed arrays do not,
// which is why only they report one.
let ARRAYS = [
    ["player", 0x400018, 0xE2, 2],
    ["marble", 0x4009A4, 0x7C, 2],
    ["drive", 0x400A9C, 0x56, 25],
    ["actor", 0x401302, 0x60, 4],
    ["acid", 0x401482, 0x42, 7],
    ["t789", 0x401890, 0x28, 9],
    ["birds", 0x4019F8, 0x38, 10],
];

let m = open_lenient("marblemadness", SET);
m.load_movie_lenient(MOVIE);

let was = #{};
let flav = #{};
let lvl = -1;
let n = 0;

while m.frame_count() < FRAMES {
    m.run_frames(STEP);
    let f = m.frame_count();

    // THE LEVEL WORD IS ZERO BASED: 0 is the first level. Printed raw
    // with the human number beside it, because this script and the
    // record-format doc disagreed for a while over which was meant.
    let l = m.read(0, 0x400394) * 256 + m.read(0, 0x400395);
    if l != lvl {
        print("level " + f + " word=" + l + " (level " + (l + 1) + ")");
        lvl = l;
    }

    for a in ARRAYS {
        let nm = a[0];
        let i = 0;
        while i < a[3] {
            let rec = a[1] + i * a[2];
            let k = nm + "[" + i + "]";
            let st = m.read(0, rec + 0x18);
            let now = 0;
            if st == 1 { now = 1; }
            let prev = was[k];
            if prev == () { prev = 0; }

            if now != prev {
                let verb = "DEAD";
                if now == 1 { verb = "LIVE"; }
                print("t " + f + " w" + lvl + " " + verb + " " + k +
                      " mode=$" + m.read(0, rec + 0x1A).to_hex());
                was[k] = now;
                n += 1;
                if now == 0 { flav[k] = (); }
            }

            // Flavor only while live, and only when it changes, so a
            // late write shows up as its own line instead of
            // corrupting the LIVE one.
            if now == 1 && nm == "drive" {
                let fv = m.read(0, rec + 0x1F);
                if flav[k] != fv {
                    print("f " + f + " w" + lvl + " " + k +
                          " flavor=$" + fv.to_hex());
                    flav[k] = fv;
                    n += 1;
                }
            }
            i += 1;
        }
    }
}
print("timeline: " + n + " transitions to frame " + m.frame_count());
