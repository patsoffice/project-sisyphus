// diff_1344c.rhai - ROM-vs-C differential for the $1344C upload
// request. Stages the request record, its params block, its data
// block and its tail table, runs the entry, then asserts the
// painted playfield rows, the tail copy and the cleared request
// cell. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1344c.rhai \
//     --machine marblemadness <roms>
//
// This is the differential project-sisyphus-y30z says was
// missing. Its absence is why three divergences lived under a
// green host suite: the host fixture was written from the same
// reading as the port, so it could not disagree with it.
//
// The raw path's header is two BYTES, not two words. $13490
// reads the width with move.b (A2),D3b and the span with
// move.b (A5),D4b where A5 is A2 + 1, then addq.l #2,A2 puts the
// data at A2 + 2. W0 below stages a width whose byte and word
// readings differ sharply, so a port reading words cannot pass.
//
// The row offset is 16-bit. $134B2 moves the shifted scroll
// delta into D6w and the rest of the arithmetic is word wide.
//
// Scope: the entry opens and closes with the SAME bank call, $2FFB8,
// off two different cells - sis_access_fixed_arg at $13466 and
// sis_access_idx_arg at $1364E. This header used to name $2FF40 as
// the second; the disassembly has `jsr $0002ffb8.l` at both sites and
// $2FF40 appears nowhere in the routine. Those calls touch
// $080000-$087FFF. That window
// reads $FFFF throughout in this machine, and
// docs/hw-seam-audits.md forbids any ported module from reading
// it, so the raw path (which copies from the request's own data
// block, not the window) is what this pins. The $19 path reads
// the window and is left to the bead.

import "mach" as h;

const REQ = 0x400970;
const PARAMS = 0x400974;
const SCROLL = 0x40097C;
const HDRPTR = 0x400474;
const PAGE = 0x400000;
const COPYP = 0x40076E;
const PLAY = 0xA00000;
const PLAYW = 0x1000;
const SENT = 0x1111;

const REC = 0x400A00;
const PAR = 0x400A80;
const DATA = 0x400B00;
const TAIL = 0x400D20;
const HDR = 0x400D60;

// width and span are bytes at the head of the data block, and
// the words follow at +2.
fn stage(m, width, span, col, rowoff, scroll, lvlscroll, page) {
    h::poke32(m, 0x400970, 0x400A00);
    h::poke32(m, 0x400A00, 0x400B00);
    h::poke32(m, 0x400A00 + 4, 0x400D20);
    h::poke32(m, 0x400974, 0x400A80);
    h::poke8(m, 0x400A80 + 0x1E, 1);
    h::poke8(m, 0x400A80 + 0x1F, 0);
    h::poke16(m, 0x400A80 + 0x26, col);
    h::poke16(m, 0x400A80 + 0x28, rowoff);
    h::poke32(m, 0x40097C, scroll);
    h::poke32(m, 0x400474, 0x400D60);
    h::poke16(m, 0x400D60 + 0x10, lvlscroll);
    h::poke16(m, 0x400000, page);

    h::poke8(m, 0x400B00, width);
    h::poke8(m, 0x400B00 + 1, span);
    // 256 words is past the widest case's need (165) and stops
    // short of the tail at $400D20.
    for i in 0..256 {
        h::poke16(m, 0x400B00 + 2 + i * 2, 0x100 + i);
    }

    // Tail: destination index, count, then the words.
    h::poke16(m, 0x400D20, 4);
    h::poke16(m, 0x400D20 + 2, 3);
    h::poke16(m, 0x400D20 + 4, 0xAA01);
    h::poke16(m, 0x400D20 + 6, 0xAA02);
    h::poke16(m, 0x400D20 + 8, 0xAA03);
    for i in 0..16 {
        h::poke16(m, 0x40076E + i * 2, 0x1111);
    }

    for i in 0..4096 {
        h::poke16(m, 0xA00000 + i * 2, 0x1111);
    }
    h::poke16(m, 0x400664, 0);
    h::poke16(m, 0x400662, 0);
}

fn check(m, label, width, span, col, rowoff, scroll, lvlscroll, page) {
    stage(m, width, span, col, rowoff, scroll, lvlscroll, page);
    h::plant(m, 0x401280, 0x1344C, label, 600, []);

    // The ROM's own arithmetic, in 16-bit where it is.
    let s1 = ((scroll - lvlscroll) >> 3) - rowoff - 1;
    let s8 = if s1 < 0 { 0 } else { s1 };
    let s2 = if s1 < 0 { -s1 } else { 0 };
    if s8 >= span || s2 >= 0x21 {
        throw label + ": fixture does not pass the entry gate";
    }
    // $134DE reads the page cell as a word and shifts it right
    // by three, so the staged value is eight times the rows it
    // moves.
    let pg = page >> 3;
    let dest = 3 + (s2 - 1 + pg) * 64 + col;
    if dest < 0 {
        dest += 0x1000;
    }
    let span2 = span - s1;
    if span2 > 0x21 {
        span2 = 0x21;
    }
    let rows = s1 + span2 - s8;

    // Source words start past the two header bytes, then skip
    // s8 whole rows.
    let src = width * s8;
    let painted = #{};
    for r in 0..rows {
        let at = dest;
        for k in 0..width {
            let want = 0x100 + src + r * width + k;
            let got = h::rd16(m, 0xA00000 + (at + k) * 2);
            if got != want {
                throw label + ": row " + r + " word " + k + " at " +
                    (at + k) + " want " + want + " got " + got;
            }
            painted[(at + k).to_string()] = true;
        }
        dest += 64;
        if dest >= 0x1000 {
            dest -= 0x1000;
        }
    }
    for i in 0..4096 {
        if painted.contains(i.to_string()) {
            continue;
        }
        if h::rd16(m, 0xA00000 + i * 2) != 0x1111 {
            throw label + ": painted word " + i + " outside its rows";
        }
    }

    // The tail table copy, at copyp + index.
    if h::rd16(m, 0x40076E + 4 * 2) != 0xAA01 ||
        h::rd16(m, 0x40076E + 5 * 2) != 0xAA02 ||
        h::rd16(m, 0x40076E + 6 * 2) != 0xAA03 {
        throw label + ": tail copy wrong";
    }
    if h::rd16(m, 0x40076E + 3 * 2) != 0x1111 ||
        h::rd16(m, 0x40076E + 7 * 2) != 0x1111 {
        throw label + ": tail copy ran past its count";
    }

    if h::rd32(m, 0x400970) != 0 {
        throw label + ": request cell not cleared";
    }
    let first = 3 + (s2 - 1 + pg) * 64 + col;
    if first < 0 {
        first += 0x1000;
    }
    print(label + " ok: " + rows + " rows of " + width + " from " + first);
}

// OPEN THE PATCHED SET EXPLICITLY. $1344C is substituted now, and the
// set --machine loads is Atari's own, so without this line every
// vector below plants into the ROM and reports a port check it never
// made. tools/audit.py keeps it true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// W0: width 2, span $21. Read as bytes those are 2 and 33; read
// as one word the pair is $0221, so a port reading words paints
// 545 words a row and fails at once.
check(m, "1344c-raw", 2, 0x21, 1, 0, 0x100, 0x80, 0);

// W1: a wider row, to pin that the source walk steps by width.
check(m, "1344c-wide", 5, 0x21, 2, 0, 0x100, 0x80, 0);

// W2: a row offset, which moves both the first row and how far
// into the data block the source starts.
check(m, "1344c-rowoff", 3, 0x21, 1, 4, 0x100, 0x80, 0);

// W3: a page word of 8, which the entry shifts to 1 and
// which then moves the first row by one whole row.
check(m, "1344c-page", 2, 0x21, 1, 0, 0x100, 0x80, 8);

print("1344c ok: byte header, source walk, row offset, page");
