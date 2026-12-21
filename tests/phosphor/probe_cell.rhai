// probe_cell.rhai - who writes a record's cells, in what order.
//
//   phosphor-script run tests/phosphor/probe_cell.rhai \
//     --machine marblemadness ~/ws/mame-runtime/roms \
//     --define movie=/tmp/ps-stopped-motion --define from=5700 \
//     --define frames=280
//
// WHAT IT IS FOR. A sampled cell cannot tell "nobody wrote this" from
// "something wrote the same value back", and those have different
// causes. Watching with the writing PC answers both, and watching
// several cells of one record shows the ORDER - which is what a state
// machine's fault usually is.
//
// IT IS WIRED TO DRIVE RECORD 0 AT $400A9C as it stands, because that
// is the record it was written for: the level-4 freeze, where $12DFA
// planted a flavour-$0A vacuum whose script stopped on a zero
// countdown. The trace it printed read, in order - transplant sets
// script_src, mode 3 and status; $13068's mode-3 arm reloads the
// pointer and runs the script; the script spawns the flavour and sets
// countdown 0 and mode 0; and then nothing, ever again. Repoint the
// constants below at whatever record is in question.

const REC = 0x400A9C;
const MODE = 0x400AB6;          /* REC + $1A */
const FLAVOUR = 0x400ABB;       /* REC + $1F */
const STATUS = 0x400AB4;        /* REC + $18 */

fn owner(syms, addrs, pc) {
    if pc < 0x10000 { return "BIOS $" + pc.to_hex(); }
    let best = 0;
    for a in addrs {
        if a <= pc && a > best { best = a; }
    }
    let n = syms[best.to_string()];
    if n == () { "$" + pc.to_hex() } else { n + "+$" + (pc - best).to_hex() }
}

fn index(mach) {
    let syms = #{};
    let addrs = [];
    for s in mach.symbols() {
        // ROM3 lives at $30000 and the cartridge below it; sis_cartdir_end
        // is an ABSOLUTE marker at $100C0 and would swallow every
        // cartridge PC, so absolutes are dropped by taking text only.
        if s.addr >= 0x30000 && s.addr <= 0x3FFFF {
            syms[s.addr.to_string()] = s.name;
            addrs.push(s.addr);
        }
    }
    [syms, addrs]
}

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

let MOVIE = "";
try { if params.movie != () { MOVIE = "" + params.movie; } } catch { }
let FROM = 5700;
try { if params.from != () { FROM = parse_int("" + params.from); } } catch { }
let FRAMES = 280;
try { if params.frames != () { FRAMES = parse_int("" + params.frames); } }
catch { }

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
let ix = index(m);

m.watch(MODE, "write");
m.watch(FLAVOUR, "write");
m.watch(STATUS, "write");
// AND THE SCRIPT CURSOR, which is the question the mode raises: the
// opcode at sis_script+$1EE clears the mode AND advances the cursor by
// two, so if the script is still being ticked the cursor keeps moving
// and some later opcode should set the mode again. A frozen cursor
// means nobody is running this record's script at all, which is a
// different fault from a script that runs and does nothing.
let c = 0;
while c < 4 { m.watch(0x400ADA + c, "write"); c += 1; }   /* REC + $3E */
// THE INSTRUCTION POINTER AND THE COUNTDOWN, which are what actually
// decide the wedge. The stream at $1DB80 decodes to `3 15` then a
// cursor set then `2` then `3 0`, so a zero countdown is in the script
// by design - and $13068's mode-0 arm only resumes on a countdown that
// DECREMENTS to zero. Who writes the pointer, and in what order
// against the mode, is the whole question.
let p = 0;
while p < 4 { m.watch(0x400AD2 + p, "write"); p += 1; }   /* REC + $36 */
m.watch(0x400AB8, "write");                               /* REC + $1C */
m.watch(0x400AB9, "write");
// AND script_src, the cell $13068's mode-3 arm reloads the pointer
// from. It held $1DB6A, and the script there decodes to "spawn a
// flavour-$0A object, set the animation head, then countdown 0 / mode
// 0" - a faithful permanent stop. So whether the wedge is a bug turns
// on whether $1DB6A is the right script_src for this record.
let s = 0;
while s < 4 { m.watch(0x400AD6 + s, "write"); s += 1; }   /* REC + $3A */

if MOVIE != "" { m.load_movie_lenient(MOVIE); }
m.run_frames(FROM);
m.hits();

print("record 0 at $" + REC.to_hex() + " on entry to the window:");
print("  status " + rd(m, STATUS, 1) + "  mode " + rd(m, MODE, 1) +
      "  flavour $" + rd(m, FLAVOUR, 1).to_hex());
print("");
print("writes over " + FRAMES + " frames from " + FROM + ":");

let f = 0;
while f < FRAMES {
    m.run_frames(1);
    f += 1;
    for e in m.hits() {
        let cell = if e.addr == MODE { "mode   " }
                   else if e.addr == FLAVOUR { "flavour" }
                   else if e.addr == STATUS { "status " }
                   else if e.addr >= 0x400AD2 && e.addr < 0x400AD6 { "IP     " }
                   else if e.addr >= 0x400AB8 && e.addr < 0x400ABA { "countdn" }
                   else if e.addr >= 0x400AD6 && e.addr < 0x400ADA { "scr_src" }
                   else { "cursor " };
        print("  frame " + (FROM + f) + "  " + cell +
              " <- by " + owner(ix[0], ix[1], e.pc) +
              "   [IP now $" + rd(m, 0x400AD2, 4).to_hex() +
              " cd $" + rd(m, 0x400AB8, 2).to_hex() +
              " md " + rd(m, MODE, 1) + "]");
    }
}
print("");
print("record 0 at the end: status " + rd(m, STATUS, 1) +
      "  mode " + rd(m, MODE, 1) +
      "  flavour $" + rd(m, FLAVOUR, 1).to_hex());
