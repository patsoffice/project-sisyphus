// diff_1d06a.rhai - ROM-vs-C differential for the $1D06A pen
// emitter, ported as sis_emitpen. Calls the entry across its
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
// tables on each run.
//
// The walk: an argument under $0D is remapped through the byte
// table at $24E1A, otherwise it loses 6. The remapped value
// picks a pen column at $24C98 + (((v - 7) & 3) + 7) * 4, a
// state row at $24C7A + (v >> 2), and an output triplet at
// $40076E + (v >> 2) * 6. Then up to four steps: a negative
// state byte stops at once, states 0 to 3 each choose a third
// table for the triplet's last word, and any other state writes
// one triplet from a different pair of tables and stops.

import "mach" as h;

const OUT = 0x40076E;
const STATE = 0x24C7A;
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
const REMAP = 0x24E1A;

fn s8(v) {
    if v > 0x7F { return v - 0x100; }
    v
}

// The expected triplet writes, as a list of [addr, word] pairs
// in the order the entry makes them.
fn expect(m, arg) {
    let v = arg;
    if v < 0x0D {
        v = s8(m.read(0, 0x24E1A + v));
    } else {
        v = v - 6;
    }
    let col = 0x24C98 + ((((v - 7) & 3) + 7) * 4);
    let out = 0x40076E + ((v >> 2) & 0xFFFF) * 6;
    let st = 0x24C7A + (v >> 2);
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
    // Nothing outside the written triplets moved.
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

print("1d06a ok: " + n + " arguments");
