// watch_latch.rhai - who writes the sound latch, and from where.
//
//   phosphor-script run tests/phosphor/watch_latch.rhai \
//     --machine marblemadness ~/ws/mame-runtime/roms \
//     --define movie=/tmp/ps_sound_bug --define frames=1400
//
// WHY THIS IS NOT A COMPARISON. sis_snd_latch at $401C48 is OUR cell:
// Atari's $158AC hands the sound id to BIOS slot $23C in a register and
// writes no RAM at all, so there is nothing on the ROM side to pair
// with. ab_sub's $15884 row was withdrawn for exactly that reason -
// it reported control $0 against substituted $3B with identical reads,
// which is the two designs differing, not the port.
//
// SO THE QUESTION IS ONE-SIDED AND STILL ANSWERABLE: on our build, WHO
// writes that byte? Every legitimate write comes from sis_sound, which
// is reached from the sound call sites. A write from anywhere else is a
// stray, and the byte's neighbours are why that matters - $401C48 is
// the first byte above the record block, sis_rcaba writes sixteen words
// ending at $401C47, and sis_work_free starts at $401C4C. Four bytes of
// clearance, with our own .data and the substitution witness's .bss
// just past them.
//
// THE WINDOW BELOW IT IS WATCHED TOO, for the same reason. A routine
// walking one word past its span writes $401C48; walking two writes
// $401C4A. Watching $401C44 through $401C4B shows the approach as well
// as the overrun, so a stray write can be told from a legitimate one by
// where it lands rather than only by who made it.

const LATCH = 0x401C48;
// $401C44 is the last long sis_rcaba writes, $401C4C the start of
// sis_work_free. This spans the boundary and nothing else.
const LO = 0x401C44;
const LEN = 8;

fn owner(syms, addrs, pc) {
    if pc < 0x10000 || pc > 0x2FFFF {
        return "BIOS/other $" + pc.to_hex();
    }
    let best = 0;
    for a in addrs {
        if a <= pc && a > best { best = a; }
    }
    let n = syms[best.to_string()];
    if n == () {
        "$" + pc.to_hex()
    } else {
        n + " (+$" + (pc - best).to_hex() + ")"
    }
}

fn index(mach) {
    let syms = #{};
    let addrs = [];
    for s in mach.symbols() {
        if s.addr >= 0x10000 && s.addr <= 0x2FFFF {
            syms[s.addr.to_string()] = s.name;
            addrs.push(s.addr);
        }
    }
    [syms, addrs]
}

let MOVIE = "";
try { if params.movie != () { MOVIE = "" + params.movie; } } catch { }
let FRAMES = 1400;
try { if params.frames != () { FRAMES = parse_int("" + params.frames); } }
catch { }

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
let ix = index(m);

// ARM BEFORE THE MOVIE, which load_movie's own contract requires: it
// clears the replay log and leaves watches armed, so the order is arm,
// load, run.
let i = 0;
while i < LEN {
    m.watch(LO + i, "write");
    i += 1;
}

// AND THE TRAMPOLINE ITSELF, AS A DELIVERY COUNTER. A jsr through
// $23C FETCHES the 6-byte `JMP xxx.L` there, so a read watch on it
// counts calls without needing a PC breakpoint. Every staged id should
// have one: a latch write with no fetch beside it is a silent sound,
// which is the bug this run is checking for.
let j = 0;
while j < 6 {
    m.watch(0x23C + j, "read");
    j += 1;
}

if MOVIE != "" {
    m.load_movie_lenient(MOVIE);
}
m.run_frames(FRAMES);

print("watch_latch: ran " + m.frame_count() + " frames of " +
      (if MOVIE == "" { "attract" } else { MOVIE }));
print("watching $" + LO.to_hex() + " +" + LEN +
      "  (sis_snd_latch is $" + LATCH.to_hex() + ")");
print("");

// ONCE, BECAUSE hits() DRAINS. Reading it a second time answered an
// empty list and the assertion below passed on 0 against 0, which is
// the most dangerous way for a check to be wrong - it was green while
// measuring nothing.
let all = m.hits();

let per = #{};
let first = #{};
let total = 0;
for e in all {
    let k = "$" + e.addr.to_hex() + "  " + owner(ix[0], ix[1], e.pc);
    if per[k] == () { per[k] = 0; first[k] = e.frame; }
    per[k] += 1;
    total += 1;
}

if total == 0 {
    print("NO WRITES AT ALL in this window. If the sound is wrong, the");
    print("latch is not being corrupted on this path.");
} else {
    print("cell / writer                                  hits");
    for k in per.keys() {
        print("  " + k + "   " + per[k]);
    }
}
print("");

// THE INVARIANT: EVERY STAGED SOUND IS DELIVERED. sis_sound writes the
// latch and then calls the trampoline, so on a build where those two
// are together the counts match. They did NOT match before the
// delivery moved out of rom3_158ac and into sis_sound: 75 staged
// against 69 fetched on this recording, the six being sounds raised by
// our own C, which never reaches a shim. That is the regression this
// asserts against.
//
// THE POWER-ON CLEAR IS EXCLUDED BY PC. The BIOS wipes work RAM from
// $6F2 and $854 on its way up and writes the latch once in passing;
// that is not a sound and has no delivery to pair with. Counting by
// writer rather than by cell is what keeps it out.
let staged = 0;
let fetched = 0;
for e in all {
    if e.addr == LATCH && e.pc >= 0x10000 {
        staged += 1;
    }
    if e.addr == 0x23C && e.pc >= 0x10000 {
        fetched += 1;
    }
}

print("staged by the cartridge: " + staged);
print("delivered through $23C:  " + fetched);
if staged != fetched {
    throw "SOUNDS ARE BEING DROPPED: " + staged + " staged into the " +
          "latch but only " + fetched + " reached BIOS slot $23C. A " +
          "sound raised from our own C must deliver where it is " +
          "raised - src/slots.c's sis_sound is the only place that " +
          "can, because a shim is only reached from the ROM entry.";
}
print("");
print("watch_latch: " + total + " write(s), " + staged +
      " sound(s), all delivered");
