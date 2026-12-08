// diff_caba.rhai - ROM-vs-C differential for the $1CABA
// extent rebuild. Pokes work-RAM fixtures, points the
// routine's live globals at scratch, sets pc to the
// entry with a trap return, and asserts the four output
// blocks. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_caba.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted. The stack and trap sit in work RAM at
// six digit $400xxx addresses (five digit $040xxx is program
// ROM): the pi record and T65A scratch are read-only to the
// CPU and stay in work RAM with the rest of the fixture.
// $1CABA takes no arguments: it reads
// $400696/$400698, the pi pointer at $400474, the T65A
// pointer at $40065A, and the ROM tables, then writes
// four words per iteration at $401C28 plus the ROM step
// advances (+16, -8, +16 bytes). G696=0 and G698=0x14
// give s=0 (STP0 steps). The video word at $A00066 and
// the T65A scratch cell select the w under test; the
// other iterations fall into zero fills. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

const TRAP = 0x400160;
const STK = 0x400190;
const PI = 0x400C00;
const TSCR = 0x400B00;
const DAT = 0x400D00;
const O0 = 0x401C28;
const O1 = 0x401C38;
const O2 = 0x401C30;
const O3 = 0x401C40;

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn check_clean(m) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw "exceptions during extent rebuild call";
    }
}

// Shared frame: G696=0, G698=0x14 (s=0), EXTB=0x100,
// pi at scratch with the given smax, T65A at scratch,
// video chain word fixed. Literals repeat the top
// consts: fn bodies cannot see script-level consts.
fn setup(m, smax, w0) {
    m.poke(0, 0x400160, 0x4A);
    m.poke(0, 0x400160 + 1, 0xFC);
    poke32(m, 0x400190, 0x400160);
    poke16(m, 0x400696, 0);
    poke16(m, 0x400698, 0x14);
    poke16(m, 0x400478, 0x100);
    poke32(m, 0x400474, 0x400C00);
    poke32(m, 0x400C00, 0x400D00);
    poke16(m, 0x400C00 + 0x18, smax);
    poke32(m, 0x40065A, 0x400B00);
    poke32(m, 0xA00066, 0x12345678);
    poke16(m, 0x400B00 + 0x2CE, w0);
}

fn call_caba(m) {
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x1CABA);
    m.run_until(0, 0x400160, 5);
    check_clean(m);
}

fn check_out(m, base, w0, w1, w2, w3, label) {
    let want = [w0, w1, w2, w3];
    for i in 0..4 {
        let got = rd16(m, base + i * 2);
        if got != want[i] {
            throw label + " word " + i + ": want " + want[i] +
                " got " + got;
        }
    }
}

fn check_zeros(m, label) {
    check_out(m, 0x401C28, 0, 0, 0, 0, label + " o0");
    check_out(m, 0x401C38, 0, 0, 0, 0, label + " o1");
    check_out(m, 0x401C30, 0, 0, 0, 0, label + " o2");
    check_out(m, 0x401C40, 0, 0, 0, 0, label + " o3");
}

// Zero path: smax=0 keeps every iteration in the
// s<0-or-smax<=s fill. Mirrors the C g0 vectors.
setup(m, 0, 0);
call_caba(m);
check_zeros(m, "zero");

// Constant fill: w=0xF123 gives d=0xE3 four times.
// Mirrors the C g0b first block; later iterations
// fall into zero fills.
setup(m, 1, 0xF123);
call_caba(m);
check_out(m, 0x401C28, 0xE3, 0xE3, 0xE3, 0xE3, "const o0");
check_out(m, 0x401C38, 0, 0, 0, 0, "const o1");
check_out(m, 0x401C30, 0, 0, 0, 0, "const o2");
check_out(m, 0x401C40, 0, 0, 0, 0, "const o3");

// Mid path: w=0x1000 sets only bit 12, so the first
// word takes d0=0xC0 and the rest take d0 minus the
// ED62 entry (1), giving 0xBF.
setup(m, 1, 0x1000);
call_caba(m);
check_out(m, 0x401C28, 0xC0, 0xBF, 0xBF, 0xBF, "mid o0");
check_out(m, 0x401C38, 0, 0, 0, 0, "mid o1");
check_out(m, 0x401C30, 0, 0, 0, 0, "mid o2");
check_out(m, 0x401C40, 0, 0, 0, 0, "mid o3");

// Struct path: w=0x10 reads four bytes at base+0x10,
// where base is the pointer at the pi record head.
// Zero bytes stay zero, live bytes add sv=0x80.
m.poke(0, 0x400D10, 0);
m.poke(0, 0x400D10 + 1, 5);
m.poke(0, 0x400D10 + 2, 0);
m.poke(0, 0x400D10 + 3, 7);
setup(m, 1, 0x10);
call_caba(m);
check_out(m, 0x401C28, 0, 0x85, 0, 0x87, "struct o0");
check_out(m, 0x401C38, 0, 0, 0, 0, "struct o1");
check_out(m, 0x401C30, 0, 0, 0, 0, "struct o2");
check_out(m, 0x401C40, 0, 0, 0, 0, "struct o3");

print("caba ok: zero, const, mid, struct");
