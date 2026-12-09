// boot_ram.rhai - RAM asserts over the boot and vector scopes.
//
// boot_600f.rhai pins PC advance and the frame count while
// level_vectors.rhai pins the ROM pointer table, but neither
// asserts work RAM. This script runs one 600-frame attract
// boot and asserts the RAM signature both scopes leave:
// the re-init words, the flavor flags, the level binding,
// the object-list state, and the cart word. Throws on
// mismatch so the runner exits non-zero.
//
// Usage:
//   phosphor-script run tests/phosphor/boot_ram.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. Fresh boot;
// attract mode runs with no inputs, so frame 600 is
// deterministic. Addresses are the work-RAM sites from
// docs/decomp-inventory.md.

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

m.run_frames(600);
if m.frame_count() != 600 {
    throw "boot ram: frame count stuck at " + m.frame_count();
}
if m.exceptions(-1, false, 32).len() != 0 {
    throw "boot ram: exceptions taken during boot run";
}

// Re-init words: the $100E0 countdown never re-arms in the
// attract window, so count, flag, and mute all read 0.
if rd16(m, 0x4003B6) != 0 {
    throw "boot ram: init count nonzero";
}
if m.read(0, 0x4003B2) != 0 {
    throw "boot ram: init flag nonzero";
}
if rd16(m, 0x4003B8) != 0 {
    throw "boot ram: mute word nonzero";
}

// Flavor flags: neither title branch runs in attract mode.
if m.read(0, 0x4003EA) != 0 {
    throw "boot ram: flavor flag set";
}
if m.read(0, 0x4003EE) != 0 {
    throw "boot ram: flavor select set";
}

// Level binding: the $1A236 equivalent binds the level 1
// header pointer, and the cart word reads 0 with no cart.
if rd32(m, 0x400474) != 0x0002BEE2 {
    throw "boot ram: level binding wrong: " + rd32(m, 0x400474);
}
if rd16(m, 0x401F42) != 0 {
    throw "boot ram: cart word nonzero";
}

// Object-list state: the $28CA6 path does not own the frame
// in attract mode, so the handoff flag and the list head
// read 0.
if m.read(0, 0x40039A) != 0 {
    throw "boot ram: handoff flag set";
}
if m.read(0, 0x4003BC) != 0 {
    throw "boot ram: object list head nonzero";
}

// Table pointers: the $28580 reset plants four constants.
if rd32(m, 0x400412) != 0x4006AC {
    throw "boot ram: table pointer 0 wrong";
}
if rd32(m, 0x40041E) != 0x4006D0 {
    throw "boot ram: table pointer 1 wrong";
}
if rd32(m, 0x40042A) != 0x4006E2 {
    throw "boot ram: table pointer 2 wrong";
}
if rd32(m, 0x400436) != 0x4006F4 {
    throw "boot ram: table pointer 3 wrong";
}

// One ROM spot check tying the vector scope together.
if rd32(m, 0x2BE00) != 0x0002BEE2 {
    throw "boot ram: pointer table head wrong";
}

print("boot ram ok: frames=600 init=0 flavor=0 bind=2BEE2 cart=0 list=0 ptrs=4");
