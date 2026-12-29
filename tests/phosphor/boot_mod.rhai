// boot_mod.rhai - OUR PATCHED IMAGE BOOTS WITHOUT FAULTING.
//
// THE GAP THIS FILLS. Every other check in the set judges a routine
// against the ROM on staged inputs, which Makefile's own note calls a
// stronger signal than "our cartridge boots" and says "does not care
// where anything is placed". That is exactly right for semantics and
// exactly wrong for one fault class: an address error that appears
// and disappears when code MOVES. check-ourboot used to cover it and
// was deleted with the old cartridge link; boot_ram.rhai still checks
// exceptions over 600 frames but runs on the STOCK set, where our
// code is not present, so it cannot see ours fault.
//
// The consequence was that a 4-byte shift of sis_tsearch took an
// address error at frame 319 of attract and the whole gate set passed.
// It surfaced only because diff_11ad8's j4 happens to boot 330 frames
// before planting, and called check_clean afterwards.
//
// Usage:
//   phosphor-script run tests/phosphor/boot_mod.rhai \
//     --machine marblemadness <roms>

let m = open_lenient("marblemadness", "build/romset-mod");
m.reset();
m.run_frames(600);
if m.frame_count() < 600 {
    throw "boot mod: frame count stuck at " + m.frame_count();
}

// Everything but the level 4 autovector is a fault we want to see.
let ex = m.exceptions(0, true, 2000);
let bad = 0;
for e in ex {
    if e.kind != "interrupt" {
        bad += 1;
        print("UNEXPECTED: " + e.line);
    }
}
if bad != 0 {
    throw "" + bad + " non-interrupt exception(s) booting our image";
}
print("boot_mod ok: 600 frames of our image, no non-interrupt exception");
