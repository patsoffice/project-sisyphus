// diff_scroll.rhai - ROM-vs-C differential for the
// $1B9CC scroll pack. Pokes a scratch slot plus the live
// globals, calls the ROM entry with a trap return, and
// asserts the packed long at +0x1E and the history
// shift. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_scroll.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted. The slot, stack, and trap all sit
// below $40200. $1B9CC takes (slot.l, flag) on the
// stack; flag 0 skips the $FFFF plant. The call runs
// the $1BAB2 publish inline, which stays calm here
// (G696/G698 recompute to 0), so no rebuild fires. The
// second case sets +0x0C bit 0 with a fast +0x58 class
// to take the +2 velocity bump.
//
// Two runner facts shape this script. CPU reads observe
// pre-run state, so every value the nested calls pop or
// re-read (slot arg, both jsr returns, published
// globals) is pre-poked exactly. And the history stores
// land in a region the read path does not reflect, so
// the pack and shift are asserted through write-watch
// hits, which record every word transfer with its
// address, value, and writing pc in cycle order. A
// fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.

const SLOT = 0x40080;
const TRAP = 0x40160;
const STK = 0x40190;

fn poke16(m, addr, v) {
    m.poke(0, addr, (v >> 8) & 0xFF);
    m.poke(0, addr + 1, v & 0xFF);
}

fn poke32(m, addr, v) {
    m.poke(0, addr, (v >> 24) & 0xFF);
    m.poke(0, addr + 1, (v >> 16) & 0xFF);
    m.poke(0, addr + 2, (v >> 8) & 0xFF);
    m.poke(0, addr + 3, v & 0xFF);
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw "exceptions during scroll pack call";
    }
}

// Shared frame: trap cell, (slot, flag) stack pair,
// H97E base, the stack image the nested calls consume,
// and the published globals. Literals repeat the top
// consts: fn bodies cannot see script-level consts.
fn setup(m, x0c, x14, x58, base) {
    m.poke(0, 0x40160, 0x4A);
    m.poke(0, 0x40160 + 1, 0xFC);
    poke32(m, 0x40190, 0x40160);
    poke32(m, 0x40190 + 4, 0x40080);
    poke32(m, 0x40190 + 8, 0);
    poke32(m, 0x40178, 0x40080);
    poke32(m, 0x40174, 0x1B9F8);
    poke32(m, 0x40168, 0x1BAEA);
    poke16(m, 0x400690, x0c);
    poke16(m, 0x400692, 0);
    poke16(m, 0x400694, x14);
    poke16(m, 0x40080 + 0x0C, x0c);
    poke16(m, 0x40080 + 0x10, 0);
    poke16(m, 0x40080 + 0x14, x14);
    m.poke(0, 0x40080 + 0x58, x58);
    poke32(m, 0x40080, base);
    poke32(m, 0x40080 + 0x1E, 0x11111111);
    poke32(m, 0x40080 + 0x22, 0x22222222);
    poke32(m, 0x40080 + 0x26, 0x33333333);
    poke16(m, 0x40097E, 0x40);
}

fn call_scroll(m) {
    m.set_reg(0, "a7", 0x40190);
    m.set_reg(0, "pc", 0x1B9CC);
    m.run_until(0, 0x40160, 5);
    check_clean(m);
}

// Six word hits in cycle order: the +0x26 and +0x22
// shift copies from the $1BA9C loop, then the +0x1E
// pack store from $1BAA8. High word first.
fn check_hits(m, base, e_hi, e_lo, label) {
    let h = m.hits();
    let n = base;
    if h.len() != n + 6 {
        throw label + ": want 6 hits, got " + h.len();
    }
    if h[n]["addr"] != 0x40080 + 0x26 || h[n]["value"] != 0x2222 ||
        h[n]["pc"] != 0x1BA9C {
        throw label + ": +26 shift wrong";
    }
    if h[n + 1]["addr"] != 0x40080 + 0x28 ||
        h[n + 1]["value"] != 0x2222 || h[n + 1]["pc"] != 0x1BA9C {
        throw label + ": +28 shift wrong";
    }
    if h[n + 2]["addr"] != 0x40080 + 0x22 ||
        h[n + 2]["value"] != 0x1111 || h[n + 2]["pc"] != 0x1BA9C {
        throw label + ": +22 shift wrong";
    }
    if h[n + 3]["addr"] != 0x40080 + 0x24 ||
        h[n + 3]["value"] != 0x1111 || h[n + 3]["pc"] != 0x1BA9C {
        throw label + ": +24 shift wrong";
    }
    if h[n + 4]["addr"] != 0x40080 + 0x1E ||
        h[n + 4]["value"] != e_hi || h[n + 4]["pc"] != 0x1BAA8 {
        throw label + ": +1E pack high wrong";
    }
    if h[n + 5]["addr"] != 0x40080 + 0x20 ||
        h[n + 5]["value"] != e_lo || h[n + 5]["pc"] != 0x1BAA8 {
        throw label + ": +1E pack low wrong";
    }
}

fn check_calm(m, label) {
    if rd32(m, 0x400696) != 0 {
        throw label + ": publish not calm";
    }
}

// Plain pack: no bump, d4=0x88, d2=0xA4.
m.clear_watchpoints();
m.watch(0x40080 + 0x1E, "write");
m.watch(0x40080 + 0x20, "write");
m.watch(0x40080 + 0x22, "write");
m.watch(0x40080 + 0x24, "write");
m.watch(0x40080 + 0x26, "write");
m.watch(0x40080 + 0x28, "write");
setup(m, 0, 0x10, 0, 0);
call_scroll(m);
check_hits(m, 0, 0x88, 0xA4, "plain");
check_calm(m, "plain");

// Velocity bump: +0x0C bit 0 set with a fast +0x58
// class and base 0x5000 adds 2, giving 0x008700A6.
let n1 = m.hits().len();
setup(m, 1, 0x10, 0x30, 0x5000);
call_scroll(m);
check_hits(m, n1, 0x87, 0xA6, "bump");
check_calm(m, "bump");

print("scroll ok: plain pack, velocity bump");
