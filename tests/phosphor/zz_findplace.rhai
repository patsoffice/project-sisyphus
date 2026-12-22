// zz_findplace.rhai - find the same PLACE in the level, not the same
// frame.
//
//   phosphor-script run tests/phosphor/zz_findplace.rhai \
//     --machine marblemadness ~/ws/mame-runtime/roms \
//     --define movie=/tmp/ps_level4_hang_again --define from=7000 \
//     --define to=13000 --define step=20 --define set=build/romset-stock \
//     --define elf=
//
// The two builds diverge, so a frame number means different moments in
// each - stock is on level 2 at frame 7700 where ours is on level 3.
// Comparing them frame-by-frame is what made the earlier stock run only
// suggestive. The level word plus the marble's x is a PLACE, and that
// is comparable.
//
// Ours pins at level 3, pos_x $3206481, with four flavor-$0C drive
// records going live on the same frame. This walks a run coarsely and
// prints the level, the marble's x and the live drive count, so the
// frame where the other build is at that place can be found and then
// stepped through finely.

const DRIVE = 0x400A9C;
const STRIDE = 0x56;
const NREC = 25;
const PLAYER = 0x400018;

let MOVIE = "";
try { if params.movie != () { MOVIE = "" + params.movie; } } catch { }
let FROM = 7000;
try { if params.from != () { FROM = parse_int("" + params.from); } } catch { }
let TO = 13000;
try { if params.to != () { TO = parse_int("" + params.to); } } catch { }
let STEP = 20;
try { if params.step != () { STEP = parse_int("" + params.step); } } catch { }
let SET = "build/romset-stock";
try { if params.set != () { SET = "" + params.set; } } catch { }
let ELF = "";
try { if params.elf != () { ELF = "" + params.elf; } } catch { }
let ONLY = -1;
try { if params.only != () { ONLY = parse_int("" + params.only); } } catch { }

let m = open_lenient("marblemadness", SET);
if ELF != "" { m.load_elf(ELF); }
if MOVIE != "" { m.load_movie_lenient(MOVIE); }
m.run_frames(FROM);

print("set " + SET + (if ELF == "" { " (no elf)" } else { " elf " + ELF }));
print("frame  lvl  pos_x      live  flavors");
let f = FROM;
while f < TO {
    m.run_frames(STEP);
    f += STEP;
    let lvl = m.read16_be(0, 0x400394);
    if ONLY < 0 || lvl == ONLY {
        let live = "";
        let n = 0;
        let i = 0;
        while i < NREC {
            let r = DRIVE + i * STRIDE;
            if m.read(0, r + 0x18) != 0 {
                live += " $" + m.read(0, r + 0x1F).to_hex();
                n += 1;
            }
            i += 1;
        }
        print("  " + f + "  " + lvl +
              "  $" + m.read32_be(0, PLAYER + 0x0C).to_hex() +
              "  " + n + " " + live);
    }
}
