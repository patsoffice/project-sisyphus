// diff_11ff8.rhai - board differential for $11FF8, the high score
// table's display, ported as sis_scores_show. Throws on mismatch.
//
// IT DRAWS THROUGH THREE OTHER ROUTINES and writes almost nothing of
// its own, so the witnesses are the TEXT IT BUILDS and the arguments
// it passes. Each pass fills the buffer sis_textdesc points at with a
// rank and three initials, asks $28F62 to place it, and asks $28E3C
// for the score beside it. Both of those are ports, so this script
// breaks on their symbols and steps over them: what it reads at each
// stop is the line the board would have drawn.
//
// THE STORED TABLE IS THE BIOS'S, not the cartridge's, and the only
// way in is through $41C8: five bytes an entry, thirty bytes into the
// block sis_bios_hictl points at, with the initials packed base-40.
// stage() writes that packing rather than the unpacked form, because
// that is what the routine reads and what sis_defscores is compared
// against.
//
// AND THE BLOCK IS MOVED SOMEWHERE THIS SCRIPT OWNS. Pointing
// sis_bios_hictl at sis_work_free's upper end keeps the operator
// block, the audit counters and the play-time histogram out of it: a
// fixture that staged the real block would be rewriting the EEPROM
// image the rest of the suite reads.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

let SYM_SHOW = m.address(0, "sis_scores_show");
let SYM_PLACE = m.address(0, "sis_num_place");
let SYM_PRINT = m.address(0, "sis_num_print");
for sym in [SYM_SHOW, SYM_PLACE, SYM_PRINT] {
    if sym == () {
        throw "11ff8: a symbol this script breaks on did not resolve, " +
            "so its vectors would stop at addresses nothing executes";
    }
}

// $1AE, the BIOS thunk every table read goes through. An address, not
// a symbol: $41C8 is Atari's and stays Atari's.
const UNPACK = 0x1AE;

const CTL = 0x401FFC;      // sis_bios_hictl
const HIREC = 0x401F7A;    // sis_bios_hirec
const MASTER = 0x400390;   // sis_master
const TEXTDESC = 0x40041C;  // sis_textdesc, text pointer at +2
const PRINTDESC = 0x400410; // sis_printdesc, col +0, row +1, text +2
const DEFS = 0x1EEA0;      // sis_defscores, ten unpacked entries

// The script's own block, in the 0x100 at the TOP of sis_work_free
// that tools/memmap.py reserves for board scripts and that
// build/memmap_free.ld bounds .bss below.
//
// IT USED TO SAY "above our BSS" AND THAT EXPIRED. The block sat at
// $401D00, which was above the witness .bss of the day and no higher
// guarantee than that. Porting $286EE put a 14-byte blit witness at
// $401D06, inside this block, and what broke was not that port but
// vector b of this script: it drew "CF7" where it wanted "C R",
// because a routine's static had landed on the staged entry. Nothing
// in the build could have warned. The reservation exists so that the
// next routine to grow .bss this far fails the LINK with a name
// instead of moving a variable under a fixture.
const BLOCK = 0x401E00;
const TEXTBUF = 0x401E80;
const PRINTBUF = 0x401EC0;

let vectors = 0;

fn want(got, expect, what) {
    if got != expect {
        throw "11ff8: " + what + ": got " + got + " want " + expect;
    }
}

// One base-40 digit, inverted from $4250's mapping.
fn enc40(c) {
    if c == 32 { return 0; }
    if c >= 65 && c <= 90 { return c - 64; }
    return c - 21;
}

fn pack3(b) {
    return (enc40(b[0]) * 40 + enc40(b[1])) * 40 + enc40(b[2]);
}

// An expected line, as the bytes the buffer holds. Rhai indexes a
// string into characters and a character converts to an integer, but
// nothing goes the other way, so every comparison here is of byte
// arrays and this is the only place a literal is spelled.
fn bytes_of(s) {
    let out = [];
    let i = 0;
    while i < s.len() {
        out.push(s[i].to_int());
        i += 1;
    }
    return out;
}

// Write one BIOS entry: a 24-bit score over three bytes, then the
// initials as one base-40 value, high byte first.
fn put_entry(m, block, i, score, initials) {
    let at = block + 30 + i * 5;
    h::poke8(m, at, (score / 65536) % 256);
    h::poke8(m, at + 1, (score / 256) % 256);
    h::poke8(m, at + 2, score % 256);
    let p = pack3(initials);
    h::poke8(m, at + 3, p / 256);
    h::poke8(m, at + 4, p % 256);
}

// The ten defaults, read out of sis_defscores rather than written
// here: a fixture that spelled them out would agree with a table that
// had drifted from the ROM.
fn defaults(m, defs) {
    let out = [];
    for i in [0, 1, 2, 3, 4, 5, 6, 7, 8, 9] {
        let rec = defs + i * 8;
        let ini = [];
        for k in [0, 1, 2] {
            ini.push(h::rd8(m, rec + 4 + k));
        }
        out.push([h::rd32(m, rec), ini]);
    }
    return out;
}

fn read_bytes(m, at) {
    let out = [];
    let i = 0;
    while i < 32 {
        let c = h::rd8(m, at + i);
        if c == 0 { break; }
        out.push(c);
        i += 1;
    }
    return out;
}

// Step over a call, answering its first `n` long arguments. THE WHOLE
// ARGUMENT LIST, not just the first: the column, the row and the mode
// are as much of what this routine does as the text is, and a walk
// that kept only the value passed four deliberate breakages.
fn step_over(m, n) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let args = [];
    let i = 0;
    while i < n {
        args.push(h::rd32(m, sp + 4 + i * 4));
        i += 1;
    }
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    return args;
}

// Stage the whole input: the block, the two descriptors' buffers, the
// operator word, and a stored table built from `rows`.
fn stage(m, block, textbuf, printbuf, master, rows) {
    let ctl = 0x401FFC;
    let textdesc = 0x40041C;
    let printdesc = 0x400410;

    h::poke32(m, ctl, block);
    h::poke32(m, textdesc + 2, textbuf);
    h::poke32(m, printdesc + 2, printbuf);
    h::poke8(m, printdesc, 0xEE);        // a sentinel the heading path
    h::poke8(m, printdesc + 1, 0xEE);    // overwrites and the other does not
    h::poke8(m, printbuf, 0);
    let j = 0;
    while j < 16 {
        h::poke8(m, textbuf + j, 0x7F);
        j += 1;
    }
    let word = 1;
    if master == 2 { word = 2; }
    h::poke16(m, 0x400390, word);
    for i in [0, 1, 2, 3, 4, 5, 6, 7, 8, 9] {
        put_entry(m, block, i, rows[i][0], rows[i][1]);
    }
    // The BIOS writes no terminator; the pad has to be zero already.
    h::poke8(m, 0x401F7A + 7, 0);
}

// Plant the call by hand: h::plant runs it to completion, and every
// vector here needs to break inside.
fn enter(m, show, slot) {
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", show);
}

// Walk one call, stepping over both drawing ports and counting the
// BIOS reads. Answers the lines, the scores and the count.
fn walk(m, place, drawnum, unpack, textbuf) {
    let lines = [];
    let places = [];
    let prints = [];
    let scores = [];
    let reads = 0;
    let guard = 0;
    while guard < 200 {
        guard += 1;
        let stopped = true;
        try {
            m.run_until(0, [place, drawnum, unpack], 400000);
        } catch {
            stopped = false;
        }
        if !stopped { break; }
        let pc = m.regs(0)["PC"];
        if pc == unpack {
            reads += 1;
            m.step();          // $1AE is one jmp; let the BIOS run
        } else if pc == place {
            let line = [];
            let i = 0;
            while i < 32 {
                let c = h::rd8(m, textbuf + i);
                if c == 0 { break; }
                line.push(c);
                i += 1;
            }
            lines.push(line);
            places.push(step_over(m, 3));
            // POISON THE BUFFER BETWEEN PASSES. Every line is seven
            // bytes long, so the terminator one pass writes sits where
            // the next one needs it and a copy that stopped before the
            // NUL would read back correct. Filling it means each pass
            // has to write its own.
            let j = 0;
            while j < 16 {
                h::poke8(m, textbuf + j, 0x7F);
                j += 1;
            }
        } else {
            let args = step_over(m, 6);
            prints.push(args);
            scores.push(args[0]);
        }
    }
    return #{ lines: lines, places: places, prints: prints,
              scores: scores, reads: reads };
}

// Every line's placement, as the two ports are asked for it. `base`
// is the first row; each line is one row further down.
fn rows_ok(r, base, what) {
    if r.places.len() != 10 || r.prints.len() != 10 {
        throw "11ff8: " + what + ": " + r.places.len() + " placements and " +
            r.prints.len() + " prints, want ten of each";
    }
    let i = 0;
    while i < 10 {
        let row = base + i;
        if r.places[i] != [0x0D, row, 0x1000] {
            throw "11ff8: " + what + ": line " + i + " placed at " +
                r.places[i] + " want [13, " + row + ", 4096]";
        }
        let want_print = [r.scores[i], 0, 0x14, row, 7, 0x1000];
        if r.prints[i] != want_print {
            throw "11ff8: " + what + ": line " + i + " printed with " +
                r.prints[i] + " want " + want_print;
        }
        i += 1;
    }
}

h::arm_trap(m);
m.run_frames(120);

let defs = defaults(m, DEFS);

// A: THE TABLE IS STILL ATARI'S. Every entry matches sis_defscores,
// so the heading is the descriptor in ROM and sis_printdesc is never
// touched. The ten lines are the defaults in order.
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, defs);
enter(m, SYM_SHOW, -1);
let a = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(h::rd8(m, PRINTDESC), 0xEE, "a the heading path leaves printdesc alone");
want(h::rd8(m, PRINTDESC + 1), 0xEE, "a and its row with it");
want(a.lines.len(), 10, "a ten lines");
want(a.lines[0], bytes_of(" #1 ") + defs[0][1], "a the first line");
want(a.lines[8], bytes_of(" #9 ") + defs[8][1], "a the ninth");
// RANK TEN HAS NO LEADING SPACE, which is what makes room for the
// second digit: $120EC skips the space only on this one.
want(a.lines[9], bytes_of("#10 ") + defs[9][1], "a the tenth");
want(a.scores[0], defs[0][0], "a the first score");
want(a.scores[9], defs[9][0], "a the tenth score");
// ONE READ FOR THE COMPARISON AND TEN FOR THE DISPLAY. The walk
// leaves on its first entry when that entry matches.
want(a.reads, 11, "a eleven BIOS reads");
// THE TABLE STARTS AT ROW $B IN ATTRACT and walks down one a line,
// with the text at column $D and the score at $14.
rows_ok(a, 0x0B, "a");
vectors += 1;
print("a ok");

// B: ENTRY 0'S SCORE DIFFERS BY ONE, so the heading is the printed
// string and the comparison walks all ten entries before giving up.
// $12048 compares the score as a long, so one point is a difference.
let rows = defs;
rows[0] = [defs[0][0] + 1, defs[0][1]];
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, rows);
enter(m, SYM_SHOW, -1);
let b = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(h::rd8(m, PRINTDESC), 0x0F, "b the heading's column");
want(h::rd8(m, PRINTDESC + 1), 9, "b and its row outside operator mode");
want(read_bytes(m, PRINTBUF), bytes_of("HIGH ROLLERS"),
     "b the heading itself");
want(b.lines[0], bytes_of(" #1 ") + defs[0][1],
     "b the entry is drawn as it stands");
want(b.scores[0], defs[0][0] + 1, "b with its changed score");
want(b.reads, 20, "b ten reads for the comparison and ten for the table");
vectors += 1;
print("b ok");

// C: AND THE INITIALS ARE THE OTHER HALF OF THE COMPARISON. $1202C
// walks three bytes, so a table whose scores all match and whose
// third character does not is still not Atari's.
let rows2 = defs;
let ini2 = defs[0][1];
ini2[2] = 0x51;           // 'Q' where the default has 'R'
rows2[0] = [defs[0][0], ini2];
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, rows2);
enter(m, SYM_SHOW, -1);
let c = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(read_bytes(m, PRINTBUF), bytes_of("HIGH ROLLERS"),
     "c one initial is a difference");
want(c.lines[0], bytes_of(" #1 C Q"), "c and the entry is drawn");
vectors += 1;
print("c ok");

// D: A DIFFERENCE PAST ENTRY 0 IS NEVER SEEN, and that is the
// routine's own quirk rather than this script's. $12006 sets the flag
// before the loop and nothing sets it again, so $12052 leaves on the
// first entry that matches: a table whose tenth entry is somebody's
// real score still gets Atari's heading. The read count is what says
// so - eleven, not twenty.
let rows3 = defs;
rows3[9] = [0x123456, bytes_of("ZZZ")];
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, rows3);
enter(m, SYM_SHOW, -1);
let d = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(read_bytes(m, PRINTBUF), [], "d entry 9 never reaches the comparison");
want(h::rd8(m, PRINTDESC), 0xEE, "d so printdesc is untouched");
want(d.reads, 11, "d and the walk left after one entry");
want(d.lines[9], bytes_of("#10 ZZZ"), "d while the table draws it");
want(d.scores[9], 0x123456, "d with its score");
vectors += 1;
print("d ok");

// E: OPERATOR MODE MOVES BOTH ROWS. The heading goes to 3 and the
// first line to $D, and the two are read in different places: a port
// that moved one and not the other passes every vector above.
stage(m, BLOCK, TEXTBUF, PRINTBUF, 2, rows);
enter(m, SYM_SHOW, -1);
let e = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(h::rd8(m, PRINTDESC + 1), 3, "e the heading's row in operator mode");
want(e.lines.len(), 10, "e still ten lines");
// AND THE TABLE MOVES TWO ROWS DOWN WITH IT, read from a different
// place in the routine than the heading's row is.
rows_ok(e, 0x0D, "e");
vectors += 1;
print("e ok");

// F: AND A PRISTINE TABLE IN OPERATOR MODE TAKES THE PRINTED HEADING,
// not the ROM descriptor: the first branch wants both.
stage(m, BLOCK, TEXTBUF, PRINTBUF, 2, defs);
enter(m, SYM_SHOW, -1);
let f = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(read_bytes(m, PRINTBUF), bytes_of("HIGH ROLLERS"),
     "f operator mode overrides the defaults");
want(h::rd8(m, PRINTDESC + 1), 3, "f at the operator row");
vectors += 1;
print("f ok");

// G: THE INSERT SHIFTS EVERY ENTRY BELOW IT. A slot of 3 draws ranks
// 5 to 10 from stored entries 3 to 8, because the new score has not
// been written to the stored table yet. Ranks 1 to 4 are unmoved.
// Ten entries nothing else could produce, so a line drawn from the
// wrong index names the index it came from.
let marked = defs;
let tags = ["AAA", "BAA", "CAA", "DAA", "EAA", "FAA", "GAA", "HAA",
            "IAA", "JAA"];
for i in [0, 1, 2, 3, 4, 5, 6, 7, 8, 9] {
    marked[i] = [(i + 1) * 100, bytes_of(tags[i])];
}
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, marked);
enter(m, SYM_SHOW, 3);
let g = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(g.scores[3], 400, "g rank 4 is the entry at its own index");
want(g.scores[4], 400, "g rank 5 repeats it");
want(g.scores[9], 900, "g and rank 10 comes from entry 8");
want(g.lines[4], bytes_of(" #5 DAA"),
     "g the initials shift with the score");
vectors += 1;
print("g ok");

// H: A SLOT OF -1 SHIFTS NOTHING, and neither does a slot of 0: the
// comparison is `i > slot`, so the entry at the slot itself is drawn
// from its own index.
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, marked);
enter(m, SYM_SHOW, -1);
let hh = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
for i in [0, 1, 2, 3, 4, 5, 6, 7, 8, 9] {
    want(hh.scores[i], (i + 1) * 100, "h nothing shifts at -1, rank " + i);
}
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, marked);
enter(m, SYM_SHOW, 0);
let i0 = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(i0.scores[0], 100, "h a slot of 0 draws entry 0 at rank 1");
want(i0.scores[1], 100, "h and repeats it at rank 2");
vectors += 1;
print("h ok");

// I: ONLY THE LAST BYTE OF THE ARGUMENT IS READ. $11FFC is a byte
// move, so $FFFFFF03 is a slot of 3 and $FFFFFFFF is the -1 that
// turns the shift off.
stage(m, BLOCK, TEXTBUF, PRINTBUF, 1, marked);
enter(m, SYM_SHOW, 0x12340003);
let i1 = walk(m, SYM_PLACE, SYM_PRINT, UNPACK, TEXTBUF);
want(i1.scores[4], 400, "i the high bytes of the slot are ignored");
vectors += 1;
print("i ok");

print("diff_11ff8: " + vectors + " vectors ok");
