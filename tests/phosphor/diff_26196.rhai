// diff_26196.rhai - ROM-vs-C differential for the $26196 cap
// picker, ported as sis_speed_step. Stages a record's mode and
// velocity pair, calls the entry, then asserts the clamp that
// the cap it chose produces. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26196.rhai \
//     --machine marblemadness <roms>
//
// WHAT IT DOES IS CHOOSE, SO WHAT IS READ IS THE CHOICE. The
// routine itself writes nothing: it picks $40000 or $50000 by
// the record's mode and hands both to $261BC, whose clamp is
// the only observable. Each case below therefore stages a
// velocity high enough that the two caps give DIFFERENT
// clamped pairs, and asserts the one the mode should have
// picked. A magnitude between the caps would be clamped by one
// and not the other, which is a weaker reading of the same
// thing; these are above both.
//
// The expected pairs are derived from $261BC's arithmetic, the
// same way diff_261bc.rhai's are. An actor record is used
// rather than a player slot so that the odometer does not
// enter: this entry has nothing to do with it, and $261BC's
// own row covers it.
//
// No boot is needed: every cell read is poked first.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");

let rec = 0x401302;

fn stage(m, rec, mode, vx, vy) {
    h::poke32(m, rec, vx);
    h::poke32(m, rec + 4, vy);
    h::poke8(m, rec + 0x1A, mode);
}

fn want(m, rec, name, vx, vy) {
    if h::rd32(m, rec) != vx {
        throw name + ": want vx $" + vx.to_hex() + ", got $"
            + h::rd32(m, rec).to_hex();
    }
    if h::rd32(m, rec + 4) != vy {
        throw name + ": want vy $" + vy.to_hex() + ", got $"
            + h::rd32(m, rec + 4).to_hex();
    }
}

h::arm_trap(m);

// T1: MODE 0 TAKES $40000. A velocity of $300000 on x alone is
// well over both caps, so the clamped value names which was
// used: $40000 gives $3FFC0.
stage(m, rec, 0, 0x00300000, 0x00000000);
h::plant(m, 0x401280, 0x26196, "26196", 300, [rec]);
want(m, rec, "t1", 0x0003FFC0, 0x00000000);
print("t1 ok");

// T2: MODE 1 TAKES $50000, which clamps the same velocity to
// $4FF80 instead. T1 and T2 together are the whole routine.
stage(m, rec, 1, 0x00300000, 0x00000000);
h::plant(m, 0x401280, 0x26196, "26196", 300, [rec]);
want(m, rec, "t2", 0x0004FF80, 0x00000000);
print("t2 ok");

// T3: AND SO DOES MODE $FF. $2619A is `tst.b`, not a compare
// against 1, so every mode but zero takes the higher cap. A
// port written as `mode == 1 ? high : low` passes T1 and T2
// and fails here.
stage(m, rec, 0xFF, 0x00300000, 0x00000000);
h::plant(m, 0x401280, 0x26196, "26196", 300, [rec]);
want(m, rec, "t3", 0x0004FF80, 0x00000000);
print("t3 ok");

// T4: THE RECORD POINTER REACHES $261BC UNCHANGED, which the y
// axis is what reads: a wrapper that passed a different record,
// or dropped the second argument so that $261BC read a stale
// stack slot, would not scale this pair the same way. Mode 2
// takes the higher cap.
stage(m, rec, 2, 0x00100000, 0x00300000);
h::plant(m, 0x401280, 0x26196, "26196", 300, [rec]);
want(m, rec, "t4", 0x0001AA80, 0x0004FF80);
print("t4 ok");

print("26196 ok: 4 vectors");
