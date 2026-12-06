// level_vectors.rhai - check Marble Love level vectors against
// the live program ROM: the six pointer-table longs at $2BE00
// plus the level 1 header fields that sit outside the Slapstic
// bank window. Throws on the first mismatch; prints one
// summary line on success.
//
// Usage:
//   phosphor-script run tests/phosphor/level_vectors.rhai \
//     --machine marblemadness ~/ws/mame-runtime/roms
//
// The machine `m` is pre-bound by --machine. The 68010 program
// maps at CPU address 0, so program-ROM offsets read directly
// with no boot needed: this is a static check, no frames run.
// The banked header fields (+0x00, +0x04, +0x26) are not
// asserted: the live view follows the Slapstic bank FSM, not
// the flat image.

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

let ptrs = [0x2BEE2, 0x2C54C, 0x2CD9E, 0x2D648, 0x2DE1E, 0x2E790];
for i in 0..6 {
    let got = rd32(m, 0x2BE00 + i * 4);
    if got != ptrs[i] {
        throw "ptr table +" + (i * 4) + ": want " + ptrs[i] + " got " + got;
    }
}

let h1 = ptrs[0];
let fields = [
    [0x08, 32, 0x02C1EA], [0x0C, 32, 0x02C26E],
    [0x10, 16, 0xC0F0], [0x12, 16, 0x0168],
    [0x14, 16, 0x1111], [0x16, 16, 0x1012],
    [0x18, 16, 0x00A0], [0x1A, 16, 0x0042],
    [0x1C, 32, 0x02BFD2], [0x20, 32, 0x02BFA2],
    [0x24, 16, 0x00A0],
];
for f in fields {
    let addr = h1 + f[0];
    let got = if f[1] == 32 { rd32(m, addr) } else { rd16(m, addr) };
    if got != f[2] {
        throw "level1 +0x" + f[0] + ": want " + f[2] + " got " + got;
    }
}

print("level vectors ok: 6 pointers, 11 header fields");
