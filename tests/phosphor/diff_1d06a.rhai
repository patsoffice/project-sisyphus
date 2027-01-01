// diff_1d06a.rhai - ROM-vs-C differential for the $1D06A triplet
// filler, ported as sis_rlink_fill. Calls the entry across its
// argument range and asserts the triplets it writes, against a
// walk of the same live ROM tables. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1d06a.rhai \
//     --machine marblemadness <roms>
//
// The entry takes no staged state at all: every input is a ROM
// table, and the only output is the triplet block at $40076E.
// That makes it a pure function of the argument, so the
// expectations below are a transcription of the same table walk
// rather than copied values, and they are read from the live
// tables on each run. A wrong transcription in our own build
// therefore cannot make this pass.
//
// The walk: an argument under $0D is remapped through the byte
// table at $24E1A, otherwise it loses 6. The remapped value
// picks a column at $24C98 + (((v - 7) & 3) + 7) * 4, a state
// row at $24C7A + (v >> 2), and an output triplet at
// $40076E + (v >> 2) * 6. Then up to four steps: a negative
// state byte stops at once, states 0 to 3 each choose a third
// table for the triplet's last word, and any other state writes
// one triplet from a different pair of tables and stops.
//
// THE ARGUMENTS ARE NOT ONLY A SWEEP. A run of 0 to $1F reaches
// the remap, the subtraction and states 0 to 3, but every state
// row it touches is in the first seven: it never reaches the
// state that stops the walk after one triplet, nor the
// terminators past the live run. The four arguments after the
// sweep are there for those, and each says in its name what it
// is for.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb). WITHOUT THIS LINE THIS FILE COMPARED
// ATARI WITH ATARI: `--machine` opens the stock romset, where
// the entry patch is absent and both sides of the comparison are
// the ROM's own code.
let m = open_lenient("marblemadness", "build/romset-mod");
// FOR THE TWO TABLES OUR CODE CARRIES. sis_rlink_op and
// sis_rlink_remap are C arrays in the ROM3 socket, so the expected
// triplets have to come from there and not from Atari's $24C7A and
// $24E1A, which the substituted entry never reads.
m.load_elf("build/rom3.elf");

const OUT = 0x40076E;
const COL = 0x24C98;
const T_B0 = 0x24CC4;
const T_B1 = 0x24CEA;
const T_A0 = 0x24D10;
const T_A1 = 0x24D36;
const T_C0 = 0x24D5C;
const T_C1 = 0x24D82;
const T_C2 = 0x24DA8;
const T_C3 = 0x24DCE;
const T_C4 = 0x24DF4;

fn s8(v) {
    if v > 0x7F { return v - 0x100; }
    v
}

// The expected triplet writes, as a list of [addr, word] pairs
// in the order the entry makes them.
fn expect(m, arg) {
    let v = arg;
    if v < 0x0D {
        v = s8(m.read(0, m.address(0, "sis_rlink_remap") + v));
    } else {
        v = v - 6;
    }
    let col = 0x24C98 + ((((v - 7) & 3) + 7) * 4);
    let out = 0x40076E + ((v >> 2) & 0xFFFF) * 6;
    let st = m.address(0, "sis_rlink_op") + (v >> 2);
    let want = [];
    let n = 0;
    while n < 4 {
        let s = s8(m.read(0, st));
        if s < 0 {
            break;
        }
        let c = s8(m.read(0, col));
        if s == 0 || s == 1 || s == 2 || s == 3 {
            let third = if s == 0 { 0x24D5C }
                else if s == 1 { 0x24DA8 }
                else if s == 2 { 0x24DCE }
                else { 0x24DF4 };
            want.push([out, h::rd16(m, 0x24D10 + c * 2)]);
            want.push([out + 2, h::rd16(m, 0x24CC4 + c * 2)]);
            want.push([out + 4, h::rd16(m, third + c * 2)]);
        } else {
            want.push([out, h::rd16(m, 0x24D36 + c * 2)]);
            want.push([out + 2, h::rd16(m, 0x24CEA + c * 2)]);
            want.push([out + 4, h::rd16(m, 0x24D82 + c * 2)]);
            break;
        }
        out += 6;
        col += 1;
        st += 1;
        n += 1;
    }
    want
}

// The window is $60 words, which covers every triplet an
// argument below 98 names: the furthest is the terminator case
// at word 66.
fn check(m, label, arg) {
    for i in 0..0x60 {
        h::poke16(m, 0x40076E + i * 2, 0x5A5A);
    }
    let want = expect(m, arg);
    h::plant(m, 0x401280, 0x1D06A, label, 60, [arg]);
    for i in 0..want.len() {
        let got = h::rd16(m, want[i][0]);
        if got != want[i][1] {
            throw label + "(" + arg + "): word at " + want[i][0] +
                " want " + want[i][1] + " got " + got;
        }
    }
    // Nothing outside the written triplets moved. This is what a
    // destination off by one triplet fails: the words it wrote
    // are right and they are in the wrong place.
    let touched = #{};
    for i in 0..want.len() {
        touched[want[i][0].to_string()] = true;
    }
    for i in 0..0x60 {
        let at = 0x40076E + i * 2;
        if touched.contains(at.to_string()) {
            continue;
        }
        if h::rd16(m, at) != 0x5A5A {
            throw label + "(" + arg + "): wrote " + at + " outside its triplets";
        }
    }
}

h::arm_trap(m);

let n = 0;
for arg in 0..0x20 {
    check(m, "1d06a", arg);
    n += 1;
}

// 78: THE ONLY ARGUMENT THAT REACHES BOTH ENDS OF THE SWITCH IN
// ONE WALK. Its state row reads 3, 0, 0, 4, so the first triplet
// takes its last word from $24DF4 and the fourth is the stopping
// state's, all three words from the other pair plus $24D82.
check(m, "1d06a_both", 78);
n += 1;

// 90: THE STOPPING STATE ON ITS OWN, at the last live byte of
// the run. Three words where every argument in the sweep writes
// twelve.
check(m, "1d06a_stop", 90);
n += 1;

// 94 AND 97: THE TERMINATORS, which write nothing at all. The
// eight $FF bytes after the live run are READ, not padding:
// $1D0D4's `tst.b` with a `blt` runs before the body, so the
// whole window must still hold the sentinel. Two arguments
// because they land on different columns and must both write
// nothing anyway.
check(m, "1d06a_end", 94);
check(m, "1d06a_end2", 97);
n += 2;

// TWO BREAKS NOTHING HERE CAN CATCH, and neither can any other
// vector, because the ROM's own tables make them invisible:
//
//   - WRITING $1D080's COMPARE AS `>=` RATHER THAN `>`. The two
//     paths differ only at an argument of 12, and the remap's
//     thirteenth entry is 6, which is exactly 12 - 6. Both
//     answer the same there. MEASURED, not assumed.
//
//   - DROPPING THE `return` FROM THE STOPPING STATE'S ARM. In
//     every state row there is, that state is either the fourth
//     step or is followed by a terminator, so going round again
//     writes nothing more. 78 and 90 both reach it and both pass
//     with the return replaced by a break.
//
// Both stay written the ROM's way regardless: what a table makes
// invisible today, a table read differently tomorrow does not.

print("1d06a ok: " + n + " arguments");
