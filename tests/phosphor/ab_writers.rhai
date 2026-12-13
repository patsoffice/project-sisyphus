// ab_writers.rhai - which ROM routine writes a cell that we never do.
//
// Usage:
//   phosphor-script run tests/phosphor/ab_writers.rhai \
//     --machine marblemadness <roms>
//
// The TARGETED half of the A/B. ab_ram.rhai compares work RAM at one
// frame and answers "82% agrees", which says we differ without saying
// where. This watches a short list of cells on BOTH machines and
// reports, per cell, which routine wrote it - resolved to a function
// name through build/marble.elf on the ROM side and build/game.elf on
// ours. A cell the ROM fills from a routine we never run names the
// routine, not the symptom.
//
// Reading it: a line under REAL with no counterpart under OURS is the
// finding. BIOS writers appear on both sides and are noise - they are
// the $6F2 and $854 clear-down at boot.
//
// Why so few cells: watchpoints cost emulation speed, and a focused
// list beats a broad one here. Change CELLS to aim it somewhere else;
// ab_ram's per-region table is how you pick where to aim.
//
// Known result, 2026-12-13, with the FSM block below: every write we
// are missing comes from $117B2, $11452, $10504 or $28788, and the
// first of those is the root - $117B2 writes $400390, $400392 and
// $400394 once each at boot and then sets the $40039A latch EVERY
// FRAME, 707 times over this window. $28788 clears that latch 712
// times. Our main() does not run $117B2's loop, so the latch is never
// set, so sis_28788's $2879E block never runs, so $4003AE never picks
// up `flip` and the builder renders to one page forever. One missing
// handshake under a pile of symptoms.

const FRAMES = 1800;
const CELLS = [0x400390, 0x400392, 0x400394, 0x400396, 0x40039A,
               0x4003E2, 0x4003E4];

// THE TWO SIDES SPELL ONE ROUTINE DIFFERENTLY. marble.elf calls it
// FUN_0001464a and ours calls it sis_1464a, so a name comparison
// reports the same writer as both missing and ours-only. Canonicalize
// to the ROM address carried in the name: everything after the last
// underscore, when that is hex. The ~112 role-named ports
// (sis_freescan and friends) have no address to recover and stay
// under their own name, which is the same limit ab-ram.md records for
// the call-trace idea.
// Scanned RIGHT TO LEFT across every underscore-separated segment,
// not just the last one: $117B2's port is split into sis_117b2_boot
// and sis_117b2_frame because the ROM routine never returns, and a
// last-segment-only test reads "boot" and gives up - which reported
// our own new writer as both MISSING and OURS ONLY. A segment counts
// only if it is 4 to 8 hex digits AND lands in the cartridge, so
// "boot", "abs32" and "pending" all fall through to the name.
fn canon(name) {
    let parts = name.split("_");
    let i = parts.len() - 1;
    while i >= 0 {
        let seg = parts[i];
        if seg.len() >= 4 && seg.len() <= 8 {
            let ok = true;
            for c in seg.split("") {
                if "0123456789abcdefABCDEF".index_of(c) < 0 { ok = false; }
            }
            if ok {
                let v = parse_int(seg, 16);
                if v >= 0x10000 && v <= 0x2FFFF { return "$" + v.to_hex(); }
            }
        }
        i -= 1;
    }
    name
}

// Resolve a PC to the cartridge function containing it: the greatest
// symbol at or below it. Both ELFs are flat lists of entry points, so
// this is the whole of it.
fn owner(syms, addrs, pc) {
    if pc < 0x10000 || pc > 0x2FFFF {
        return "BIOS $" + pc.to_hex();
    }
    let best = 0;
    for a in addrs {
        if a <= pc && a > best { best = a; }
    }
    let n = syms[best.to_string()];
    if n == () { "$" + pc.to_hex() } else { n }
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

fn survey(mach, cells, frames) {
    let ix = index(mach);
    for c in cells { mach.watch(c, "write"); }
    mach.run_frames(frames);
    let per = #{};
    for e in mach.hits() {
        let k = e.addr.to_hex() + "|" + canon(owner(ix[0], ix[1], e.pc));
        per[k] = if per[k] == () { 1 } else { per[k] + 1 };
    }
    per
}

let real = open("marblemadness", "/home/pjl/ws/mame-runtime/roms");
real.load_elf("build/marble.elf");
let ours = open_lenient("marblemadness", "build/romset");
ours.load_elf("build/game.elf");

let rw = survey(real, CELLS, FRAMES);
let ow = survey(ours, CELLS, FRAMES);
if real.frame_count() != ours.frame_count() {
    throw "the two machines ended on different frames, so the write " +
          "counts below are not comparable";
}
print("both machines ran " + real.frame_count() + " frames");
print("");

// Per cell, the real machine's writers and then ours. The routines
// named under REAL and absent under OURS are the worklist.
let missing = 0;
for c in CELLS {
    let tag = c.to_hex() + "|";
    print("$" + c.to_hex() + ":");
    let rk = rw.keys();
    rk.sort();
    for k in rk {
        if k.starts_with(tag) {
            let who = k.sub_string(tag.len());
            let mine = ow[k];
            if mine == () {
                if who.starts_with("BIOS") {
                    print("    REAL " + who + " x" + rw[k] +
                          "   (boot clear-down, not a finding)");
                } else {
                    print("    REAL " + who + " x" + rw[k] + "   MISSING HERE");
                    missing += 1;
                }
            } else {
                print("    both " + who + "  real x" + rw[k] +
                      "  ours x" + mine);
            }
        }
    }
    let ok = ow.keys();
    ok.sort();
    for k in ok {
        if k.starts_with(tag) && rw[k] == () {
            print("    OURS ONLY " + k.sub_string(tag.len()) + " x" + ow[k]);
        }
    }
}

print("");
print("ab_writers: " + missing + " ROM writer(s) with no counterpart " +
      "on our side, over " + CELLS.len() + " cells");
