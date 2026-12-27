// diff_10392.rhai - ROM-vs-C differential for $10392, which frees
// and numbers every mob record, ported as sis_records_free.
// Stages garbage in every cell the routine
// writes, across all six arm-record arrays, calls the entry,
// then asserts the cleared status bytes, the stamped index
// bytes, the sixth array's extra clears, and that the record
// one stride past each array is untouched. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10392.rhai \
//     --machine marblemadness <roms>
//
// No boot is needed:
// $10392 reads nothing at all - it only writes - so reset RAM
// plus the staged garbage is a complete fixture. It takes no
// arguments.
//
// NOTE (layout): on the cartridge the six arrays are CONTIGUOUS,
// and each count is exactly the number of records that fit before
// the next array begins:
//
//   $4009A4 + 2  * $7C = $400A9C   effe -> f016
//   $400A9C + 25 * $56 = $401302   f016 -> f006
//   $401302 + 4  * $60 = $401482   f006 -> f07a
//   $401482 + 7  * $42 = $401650   f07a -> the type-$29 table
//   $401890 + 9  * $28 = $4019F8   f096 -> f0ba
//   $4019F8 + 10 * $38 = $401C28   f0ba -> past them all
//
// which is independent confirmation of all twelve constants: a
// wrong stride or count would not land on the next base. It also
// means "the record one past the end" is usually the next array's
// first record, legitimately reset by its own pass, so only f07a
// and f0ba have genuine free space after them to assert against.
//
// NOTE (coverage): the six strides and counts are the whole
// content of this routine, and they are exactly the strides of
// the six tables $26F3E dispatches through ($1F0BA, $1F096,
// $1F07A, $1F006, $1EFFE and $1F016). The index byte is stamped
// BEFORE the pointer advances ($10448 against $10446), which is
// what makes record i carry index i rather than i-1, and the
// sixth pass clears two longs and a byte the others leave alone.
// The C suite pins the same facts in host tests off
// setup_model.py's reset10392; this pins them against the ROM.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $10392 is substituted, so the
// entry patch has to be in the image under test; the dormant version
// of this script took the machine `m` from --machine, which is the
// stock set and compares Atari's code with itself.
let m = open_lenient("marblemadness", "build/romset-mod");

// base, stride, count - the cartridge addresses, read off
// $10392, $103B0, $103CE, $103EC, $1040A and $10428, with the
// strides from the moveq at $103A0, $103BE, $103DC, $103FA,
// $10418 and $10444 and the counts from each cmpi.b.
fn passes() {
    [["f0ba", 0x4019F8, 0x38, 10],
     ["f096", 0x401890, 0x28, 9],
     ["f07a", 0x401482, 0x42, 7],
     ["f006", 0x401302, 0x60, 4],
     ["effe", 0x4009A4, 0x7C, 2],
     ["f016", 0x400A9C, 0x56, 25]]
}

// Garbage in every cell the routine writes, plus the record one
// stride past each array so an overrun is visible. Every one of
// these addresses lies inside the 8 KB work RAM at $400000.
fn dirty(m) {
    for p in passes() {
        for i in 0..(p[3] + 1) {
            let r = p[1] + i * p[2];
            m.write_bytes(0, r + 0x18, [0x5A, 0x5A]);
            m.write_bytes(0, r + 0x1F, [0x5A]);
            h::poke32(m, r + 0x0C, 0xA5A5A5A5);
            h::poke32(m, r + 0x10, 0xA5A5A5A5);
        }
    }
}

let vectors = 0;

h::budget(m, 1);
dirty(m);
h::arm_trap(m);
h::plant(m, 0x401280, 0x10392, "10392", 30, []);

for p in passes() {
    let name = p[0];
    for i in 0..p[3] {
        let r = p[1] + i * p[2];
        if m.read(0, r + 0x18) != 0 {
            throw name + "[" + i + "]: status byte not cleared";
        }
        if m.read(0, r + 0x19) != i {
            throw name + "[" + i + "]: index is " +
                m.read(0, r + 0x19) + " want " + i +
                " - the stamp happens before the advance";
        }
        if name == "f016" {
            if h::rd32(m, r + 0x0C) != 0 {
                throw name + "[" + i + "]: +$0C long not cleared";
            }
            if h::rd32(m, r + 0x10) != 0 {
                throw name + "[" + i + "]: +$10 long not cleared";
            }
            if m.read(0, r + 0x1F) != 0 {
                throw name + "[" + i + "]: +$1F byte not cleared";
            }
        } else {
            // Only the sixth pass clears these three.
            if h::rd32(m, r + 0x0C) != 0xA5A5A5A5 {
                throw name + "[" + i + "]: +$0C was cleared, and " +
                    "only the $1F016 pass does that";
            }
            if m.read(0, r + 0x1F) != 0x5A {
                throw name + "[" + i + "]: +$1F was cleared, and " +
                    "only the $1F016 pass does that";
            }
        }
        vectors += 1;
    }
    // One stride past the last record, which pins the count from
    // above. Three cases, all from the layout note:
    //
    //  - f07a and f0ba have genuine free space after them, so the
    //    cell must still hold its staged garbage.
    //  - f096, f006 and f016 abut an array whose pass runs
    //    EARLIER ($10392 does f0ba, f096, f07a, f006, effe, f016
    //    in that order), so the cell holds that array's own index
    //    0. An over-long pass here would have left its own index
    //    n behind instead, with nothing to overwrite it.
    //  - effe abuts f016, whose pass runs LATER and rewrites the
    //    cell either way, so its count is pinned only from below
    //    by the two records inspected above.
    let past = p[1] + p[3] * p[2];
    if name == "f07a" || name == "f0ba" {
        if m.read(0, past + 0x18) != 0x5A {
            throw name + ": the record past the end was cleared, " +
                "so the count is too high";
        }
        if m.read(0, past + 0x19) != 0x5A {
            throw name + ": the record past the end was stamped, " +
                "so the count is too high";
        }
        vectors += 2;
    } else if name != "effe" {
        if m.read(0, past + 0x19) != 0 {
            throw name + ": the record past the end carries index " +
                m.read(0, past + 0x19) + ", not the 0 its own " +
                "array's pass wrote - so " + name + "'s count is " +
                "too high";
        }
        vectors += 1;
    }
}

h::check_clean(m, "10392");
print("10392 ok: " + vectors + " vectors across all six " +
      "mob-record arrays, their strides, their counts, the " +
      "stamp-before-advance order, and the sixth array's extras");
