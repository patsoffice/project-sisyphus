// diff_15884.rhai - ROM-vs-C differential for the $15884 death
// jingle, ported as sis_diesound. Watches the sound latch,
// calls the entry, then asserts which ids reached it. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15884.rhai \
//     --machine marblemadness <roms>
//
// The entry triggers $3A, then triggers $3B unless the level
// word at $400394 is 2. Each trigger goes through $158AC, which
// the disable byte at $4003B8 gates, and then BIOS $4C6E, which
// writes the id as a word to the latch at $FE0000.
//
// The latch is write-only, so these assertions come from a
// write-watch on it rather than from reading it back.
//
// What is not observable, and why the level condition is not
// asserted here: writing the latch makes the sound processor
// busy, and $4C6E gives up after 256 polls. So the second
// trigger never lands whether the level test allows it or not,
// and neither does any later trigger in the same run. The level
// word's effect stays host-tested; sis_diesound's own comment
// records that the ROM compares the whole word rather than its
// high byte.
//
// What is observable is worth having: the gate suppresses the
// jingle entirely, and when it is open the id that reaches the
// hardware is $3A.

import "mach" as h;

const DISABLE = 0x4003B8;
const LEVEL = 0x400394;
const LATCH = 0xFE0000;

fn run(m, label, dis, level) {
    m.clear_watchpoints();
    m.watch(0xFE0000, "write");
    h::poke8(m, 0x4003B8, dis);
    h::poke16(m, 0x400394, level);
    h::plant(m, 0x401280, 0x15884, label, 300, []);
    m.hits()
}

fn check(m, label, dis, level, nwrites) {
    let hs = run(m, label, dis, level);
    if hs.len() != nwrites {
        throw label + ": want " + nwrites + " latch writes, got " +
            hs.len();
    }
    if nwrites > 0 {
        if hs[0]["addr"] != 0xFE0000 {
            throw label + ": wrote " + hs[0]["addr"] + ", not the latch";
        }
        if hs[0]["value"] != 0x3A {
            throw label + ": first id want 58 got " + hs[0]["value"];
        }
    }
    if h::rd16(m, 0x400394) != level {
        throw label + ": the entry wrote its own level word";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $15884 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// Order matters here, and that is itself a ROM fact worth
// recording: writing the latch leaves the sound processor busy,
// and $4C6E gives up after 256 polls, so only the first trigger
// in a run ever lands. The open case therefore goes first and
// the gated cases, which write nothing, follow.

// D0: open gate. One write lands, carrying $3A.
check(m, "15884-open", 0, 0, 1);

// D1: the disable byte suppresses the jingle entirely, whatever
// the level word says.
check(m, "15884-shut", 1, 0, 0);
check(m, "15884-shut-level2", 1, 2, 0);

// D2: any non-zero byte shuts it, not just 1.
check(m, "15884-shut-ff", 0xFF, 0, 0);
check(m, "15884-shut-80", 0x80, 2, 0);

print("15884 ok: the gate and the first id, 5 vectors");
