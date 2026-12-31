// diff_14c46.rhai - ROM-vs-C differential for the $14C46
// actor placer, ported as sis_actor_spawn. Stages the level cell, the actor records, and
// the insert tables, calls the entry, then asserts the
// planted slot cells and the sweep effects. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14c46.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte, long, and table link the routine reads. The level
// and entry tables stay live ROM: level 0 opens with a -1
// entry and plants nothing, while level 1 entry 2 (0x06,
// 0x22, $2267A) straddles the (0, 6) band pair. The R1
// plant runs the publish, ground, pack, sight, and spawn
// leaves on live tables; only the slot cells the routine
// writes as constants or from ROM bytes are asserted, plus
// the queue splice. The sight walk reads live ROM tables;
// the pack and ground longs stay unasserted. $14C46 takes
// the band pair as two stack longs.

import "mach" as h;

// Clear all four actor records, clearing the holder longs so
// the matcher misses.
fn clear_actors(m) {
    for k in 0..4 {
        let s = 0x401302 + k * 0x60;
        h::poke8(m, s + 0x18, 0);
        h::poke32(m, s + 0x4E, 0);
    }
}

// Call the $14C46 entry with the band pair.
fn call_14c46(m, c1, c2, budget) {
    h::plant(m, 0x401280, 0x14C46, "14c46", budget, [c1, c2]);
}

let m = open_lenient("marblemadness", "build/romset-mod");
// FOR sis_anim_rest, which the spawn plants in both fields. It was a
// hex literal here and a #define in src/sequence.h; the port names our
// own array now, so this has to name the same object.
m.load_elf("build/rom3.elf");

// THE CHAIN IS OURS NOW, so the record's +$4A and +$4E hold the
// address of sis_munchpath2 in ROM3 and not Atari's $2267A. The symbol
// is what the row asks for: a literal here would be asserting where
// Atari put the stops, which is tools/romdata.py's claim and not this
// one. The arrays were file-local until the chains were carried, which
// is why this had nothing to name.
let SYM_PATH2 = m.address(0, "sis_munchpath2");
if SYM_PATH2 == () {
    // NOT A GUARD AGAINST THE ARRAY GOING STATIC: romdata.h declares
    // it extern, so `static` is a compile error long before this runs.
    // What is left is the link, which uses --gc-sections and drops a
    // carried array nothing references.
    throw "sis_munchpath2 is not in build/rom3.elf, so --gc-sections " +
          "dropped it and this row would compare against nothing";
}

h::arm_trap(m);

// R0: level 0 opens with -1, nothing plants.
clear_actors(m);
h::poke16(m, 0x400394, 0);
call_14c46(m, 0x16, 0x10, 60);
for k in 0..4 {
    if m.read(0, 0x401302 + k * 0x60 + 0x18) != 0 {
        throw "r0: want slot kept dead";
    }
}
print("r0 ok");

// R1: level 1 plants entry 2 into the last actor slot.
clear_actors(m);
h::poke8(m, 0x401422 + 0x19, 0);
h::poke16(m, 0x400394, 1);
h::poke32(m, 0x400474, 0x400500);
h::poke16(m, 0x400500 + 0x18, 0);
h::poke32(m, 0x401302 + 0x58, 0x400500);
h::poke32(m, 0x400500, 0xFFFFFFFF);
m.write_bytes(0, 0x4003BC, [0xFF]);
h::poke8(m, 0x4001DC, 0);
call_14c46(m, 0x00, 0x06, 600);
let s = 0x401422;
if h::rd32(m, s + 0x4A) != SYM_PATH2 {
    throw "r1: want entry pointer planted, got " +
          h::rd32(m, s + 0x4A).to_hex() + " want " + SYM_PATH2.to_hex();
}
if h::rd32(m, s + 0x4E) != SYM_PATH2 {
    throw "r1: want holder pointer planted, got " +
          h::rd32(m, s + 0x4E).to_hex() + " want " + SYM_PATH2.to_hex();
}
if m.read(0, s + 0x1B) != 4 {
    throw "r1: want entry flavor planted";
}
if h::rd16(m, s + 0x52) != 6 {
    throw "r1: want low bound planted";
}
if h::rd16(m, s + 0x54) != 0x22 {
    throw "r1: want high bound planted";
}
if h::rd32(m, s + 0x0C) != 0x1EC0000 {
    throw "r1: want x position";
}
if h::rd32(m, s + 0x10) != 0x19C0000 {
    throw "r1: want y position";
}
if m.read(0, s + 0x18) != 1 {
    throw "r1: want slot live";
}
if m.read(0, s + 0x1A) != 0 {
    throw "r1: want slot mode clear";
}
if h::rd32(m, s + 0x04) != 0 {
    throw "r1: want velocity cleared";
}
if h::rd32(m, s + 0x00) != 0 {
    throw "r1: want velocity cleared lo";
}
if m.read(0, s + 0x26) != 1 {
    throw "r1: want mark set";
}
if m.read(0, s + 0x24) != 0 {
    throw "r1: want flag clear";
}
if m.read(0, s + 0x25) != 2 {
    throw "r1: want flavor set";
}
if h::rd32(m, s + 0x5C) != m.address(0, "sis_anim_rest") {
    throw "r1: want sequence pointer hi";
}
if h::rd32(m, s + 0x58) != m.address(0, "sis_anim_rest") {
    throw "r1: want sequence pointer lo";
}
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "r1: want other slots kept dead";
}
if m.read(0, 0x4001DC) != 4 {
    throw "r1: want spawn flavor inserted";
}
if m.read(0, 0x4001DD) != 0 {
    throw "r1: want spawn index inserted";
}
if m.read(0, 0x4003BC) != 0 {
    throw "r1: want queue advanced";
}
print("r1 ok");

// R2: empty level breaks to a sweep kill.
clear_actors(m);
h::poke16(m, 0x400394, 0);
h::poke8(m, 0x401302 + 0x18, 1);
h::poke16(m, 0x401302 + 0x52, 0x20);
h::poke16(m, 0x401302 + 0x54, 0x00);
h::poke8(m, 0x401302 + 0x19, 0x42);
h::poke8(m, 0x401362 + 0x18, 1);
h::poke16(m, 0x401362 + 0x52, 0x77);
h::poke8(m, 0x401362 + 0x19, 8);
let ke = h::rd32(m, 0x1F0E2);
h::poke8(m, ke, 4);
h::poke8(m, ke + 1, 0x42);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_14c46(m, 0x20, 0x00, 60);
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "r2: want stale slot cleared";
}
if m.read(0, ke) != 0 {
    throw "r2: want entry zeroed";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r2: want queue shifted";
}
if m.read(0, 0x401362 + 0x18) != 1 {
    throw "r2: want other slot kept";
}
print("r2 ok");
