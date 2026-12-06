// sight_1800f.rhai - check the attract-mode sight signature at
// frame 1800: triplets present at the sight cursor, parity 0,
// player-0 status 1, and no exceptions. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/sight_1800f.rhai \
//     --machine marblemadness ~/ws/mame-runtime/roms
//
// The machine `m` is pre-bound by --machine. Attract mode runs
// with no inputs, so frame 1800 is deterministic. Addresses
// are the work-RAM sites from docs/decomp-inventory.md: the
// $40074E triplet cursor, the $400988 parity word, and the
// player-0 status byte at slot $400018 + $18.

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

m.run_frames(1800);
if m.frame_count() != 1800 {
    throw "frame count stuck at " + m.frame_count();
}
if m.exceptions(-1, false, 32).len() != 0 {
    throw "exceptions taken during attract run";
}

let cur = rd32(m, 0x40074E);
if cur != 0x400050 {
    throw "sight cursor moved: " + cur;
}
let live = 0;
for i in 0..6 {
    if rd16(m, cur + i * 2) != 0 {
        live += 1;
    }
}
if live == 0 {
    throw "no triplets at the sight cursor";
}
if rd16(m, 0x400988) != 0 {
    throw "parity word nonzero";
}
if m.read(0, 0x400030) != 1 {
    throw "player-0 status is not 1";
}

print("sight ok: cursor triplets present parity=0 p0=1 frames=1800");
