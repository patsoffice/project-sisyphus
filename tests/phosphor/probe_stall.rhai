// probe_stall.rhai - what stops when the motion stops.
//
//   phosphor-script run tests/phosphor/probe_stall.rhai \
//     --machine marblemadness ~/ws/mame-runtime/roms \
//     --define movie=/tmp/ps-stopped-motion --define from=5900 \
//     --define to=5990
//
// THE SYMPTOM SEPARATES THE SUSPECTS. Sprites and the playfield stop
// while input is still taken and the music keeps playing, so the
// question is which of the three things that could stop has:
//
//   the INTERRUPT - $10116 bumps $400014 and $400016 on every one, so
//     a frozen counter means the handler is not running at all.
//   the MAIN LOOP - it is what reads the trackball and rebuilds the
//     display, so a live counter with a still screen puts the fault
//     here.
//   the STACK - $401F00 down. sis_work_free is $401C4C to $401F00, so
//     a run-down stack reaches our own .data and then the record
//     block, and a corrupted record block stops motion while the
//     handler and the 6502 carry on.
//
// The third is why this exists: delivery moved into sis_sound, which
// is called from inside $29CCE and $160F6, and bios_perform opens
// `link %a6,#-4` and pushes ten registers on every call. If a deep
// chain now runs the stack into the records, this is where it shows.

const PLAYER = 0x400018;
const VBL_A = 0x400014;
const VBL_B = 0x400016;
const STACK_TOP = 0x401F00;
// sis_work_free's base: the stack reaching here is already into our
// own writable state, and anything below it is the record block.
const WORK_FREE = 0x401C4C;

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

let MOVIE = "";
try { if params.movie != () { MOVIE = "" + params.movie; } } catch { }
let FROM = 5900;
try { if params.from != () { FROM = parse_int("" + params.from); } } catch { }
let TO = 5990;
try { if params.to != () { TO = parse_int("" + params.to); } } catch { }

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
if MOVIE != "" { m.load_movie_lenient(MOVIE); }
m.run_frames(FROM);

print("frame  pos_x     vel_x     vel_y     vel_z     st md 36 58 5a       lvl clk");
let low = STACK_TOP;
let f = FROM;
while f < TO {
    m.run_frames(1);
    f += 1;
    let sp = m.regs(0)["A7"];
    if sp < low { low = sp; }
    print("  " + f +
          "  $" + rd(m, PLAYER + 0x0C, 4).to_hex() +
          "  $" + rd(m, PLAYER + 0x00, 4).to_hex() +
          "  $" + rd(m, PLAYER + 0x04, 4).to_hex() +
          "  $" + rd(m, PLAYER + 0x08, 4).to_hex() +
          "  " + rd(m, PLAYER + 0x18, 1).to_hex() +
          "  " + rd(m, PLAYER + 0x1A, 1).to_hex() +
          "  " + rd(m, PLAYER + 0x36, 1).to_hex() +
          "  " + rd(m, PLAYER + 0x58, 1).to_hex() +
          "  $" + rd(m, PLAYER + 0x5A, 4).to_hex() +
          "   " + rd(m, 0x400394, 2) +
          "  $" + rd(m, 0x4003EA, 2).to_hex());
}

print("");
print("stack low-water $" + low.to_hex() + ", sis_work_free starts $" +
      WORK_FREE.to_hex());
if low < WORK_FREE {
    print("THE STACK REACHED OUR OWN STATE - below $" +
          WORK_FREE.to_hex() + " is .data, and below that the records.");
}
