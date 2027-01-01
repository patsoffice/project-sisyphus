// cart_data.rhai - THE CARTRIDGE MUST NOT LEAVE BLANK WHAT ATARI FILLS.
//
// THE GAP THIS FILLS, and the whole gate set had it. check-phosphor's
// pattern rule takes ROMSET_STOCK and ROMSET_MOD as its prerequisites,
// so build/romset is loaded by exactly one script in the set,
// ab_ram.rhai, and that one cannot fail for this class. It judges by a
// percentage floor (82 measured against a floor of 78), so a handful of
// cells our side never fills is absorbed into the aggregate; its own
// header calls such a cell "a worklist and not a correctness fault". It
// also EXCLUDES $401C28-$401FFF from the verdict, which is where
// sis_heightgrid begins.
//
// On 2027-01-01 that hid a real fault for as long as the cartridge has
// existed. sis_rlinks at $40076E was never written once in 400 frames of
// attract, because drive.c's sis_drive_project posts SIS_OFF(rec->anim)
// into sis_draw_frame and upload.c reads that bare address back through
// at_u32. That round trip can only ever work in ROM3, where Atari's
// image really is present at the address SIS_OFF names; the cartridge
// has nothing there at any address. With sis_rlinks all zero,
// sis_refill_grid chases a link, gets zero, and clears every corner of
// sis_heightgrid instead of writing a height; sis_ground then hands the
// marble no ground, and sis_frame_scroll arms 146 frames early at double
// the step. Six links, and the only visible symptom was the scroll.
//
// WHY STOCK IS THE REFERENCE AND NOT ROMSET-MOD. Mod is the better
// clock, lands within two frames of Atari, and runs the same C, so it is
// the right thing to diff against while DIAGNOSING. It is the wrong
// thing to build a permanent gate on: ROM3 is a temporary harness and
// this check has to outlive it. Stock is Atari's own machine and will
// still be here. The cost of that choice is paid for by the next
// paragraph.
//
// THE VERDICT IS BLANK-VERSUS-FILLED, NOT EQUALITY, which is what makes
// stock usable. Comparing VALUES against stock is ambiguous between "we
// are wrong" and "we are elsewhere in the frame", and that ambiguity is
// exactly why ab_ram.rhai had to hide behind a floor. Asking only
// whether a byte Atari wrote non-zero is still zero on our side does not
// care about phase: a cell we never write at all in 420 frames is a
// fault whatever the clock is doing. A byte both sides wrote to
// different non-zero values is reported and NOT failed, because that one
// is the ambiguous kind.
//
// AND THE ANTI-VACUITY GUARD IS THE POINT, not decoration. If stock's
// own copy of a region is all zero then the comparison proves nothing,
// so this throws rather than passing. Without it, a region that went
// quiet on both sides would turn this check green forever.
//
// This script opens both machines itself, so it takes NO --machine and
// no ROM path: it needs build/romset and build/romset-stock and nothing
// from a MAME install.
//
// Usage:
//   phosphor-script run tests/phosphor/cart_data.rhai

// Frame 420 is past both builds' terrain build, which runs at 369 in the
// cartridge and 370 in romset-mod, and past the first sis_refill_grid
// calls at 372 and 373. The margin is deliberate: the clocks drift by a
// frame or two over this span and the cells below settle well before it.
const FRAME = 420;

// The cells are named, not a RAM sweep. A sweep is what ab_ram.rhai
// already does and what produced an aggregate nobody could fail. These
// are the specific cells whose emptiness has a traced consequence, so a
// failure here names the routine to go and read.
fn cells() {
    [
        // Shared scratch that $1CABA follows links through. On the path
        // that matters here, upload.c's tail copy is the only writer.
        ["sis_rlinks      $40076E", 0x40076E, 0x202],
        // The height field's 2x2 tile neighborhood, four corner heights
        // per tile. All zero means every corner took the clear arm.
        ["sis_heightgrid  $401C28", 0x401C28, 0x20]
    ]
}

let ours = open_lenient("marblemadness", "build/romset");
ours.load_elf("build/game.elf");
// No load_elf for stock: it is Atari's code and our symbols would lie
// about it.
let real = open_lenient("marblemadness", "build/romset-stock");

real.run_frames(FRAME - real.frame_count());
ours.run_frames(FRAME - ours.frame_count());
if real.frame_count() != ours.frame_count() {
    throw "the two machines are at different frames (" +
          real.frame_count() + " and " + ours.frame_count() +
          "), so every difference below would be a timing artifact";
}
print("romset-stock and romset both at frame " + ours.frame_count());
print("");
print("cell                      bytes  live-stock  blank-ours  other-diff");

let faults = [];
let vacuous = [];
for c in cells() {
    let lo = c[1];
    let n = c[2];
    let live = 0;
    let blank = 0;
    let other = 0;
    for i in 0..n {
        let a = lo + i;
        let r = real.read(0, a);
        let o = ours.read(0, a);
        if r != 0 {
            live += 1;
            if o == 0 {
                blank += 1;
                if faults.len() < 24 {
                    faults.push([c[0], a, r]);
                }
            } else if r != o {
                other += 1;
            }
        }
    }
    print(c[0] + "  " + n + "  " + live + "  " + blank + "  " + other);
    if live == 0 {
        vacuous.push(c[0]);
    }
}

print("");
for f in faults {
    print("BLANK IN OURS: " + f[0] + " at $" + f[1].to_hex() +
          ", Atari holds $" + f[2].to_hex());
}

if vacuous.len() != 0 {
    throw "romset-stock left " + vacuous.len() + " of these cell(s) all " +
          "zero, so the comparison proves nothing about the cartridge: " +
          vacuous;
}
if faults.len() != 0 {
    throw "the cartridge left " + faults.len() + " byte(s) blank that " +
          "Atari filled; a cell we never write at all is a fault whatever " +
          "the clock is doing, so look for a bare address our code reaches " +
          "data through";
}
print("cart_data: ok, the cartridge fills every cell Atari fills");
