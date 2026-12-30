// diff_26b10.rhai - ROM-vs-C differential for the $26B10
// table tail. Calls the entry, then asserts the 32-word
// copy from $1FBD0 to $B00000. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26b10.rhai \
//     --machine marblemadness <roms>
//
// No boot is needed or wanted: T0 reads the live ROM table with
// no staging, and T1 re-pokes every source word it reads (plain
// poke patches ROM silently, per the README; T0 runs first so it
// still sees live bytes). The routine touches no work RAM besides
// the stack and trap cells, which sit at $401280/$400160. $26B10
// takes no arguments.
//
// IT RUNS BOTH LEGS NOW, the routine being ported as
// sis_paltab_load. It used to take whatever --machine bound, which
// is the stock set, so both cases compared Atari's copy with a
// reading of Atari's copy.
//
// T2 IS NEW AND IS THE BOUND. T0 and T1 check that 32 words arrive
// and say nothing about the 33rd, so a loop running to 33 or to 64
// passed both. The sentinel below is what fails then.
//
// THE SOURCE IS NO LONGER THE SAME ADDRESS ON BOTH LEGS. $26B10 reads
// the carried sis_paltab now, so a poke into $1FBD0 is invisible to
// the ported leg and T1 failed outright. Each leg resolves the table
// its own loop reads, and T0's expectation moved to a key taken from
// the stock image, which is what makes T0 check the TRANSCRIPTION:
// comparing the copy against the source the same leg read would hold
// however wrong the carried words were.

import "mach" as h;

fn ppoke16(m, addr, v) {
    m.poke(0, addr, (v >> 8) & 0xFF);
    m.poke(0, addr + 1, v & 0xFF);
}

// Call the $26B10 entry.
fn call_26b10(m) {
    h::plant(m, 0x401280, 0x26B10, "26b10", 300, []);
}

fn leg(ported) {
    let m = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { m.load_elf("build/rom3.elf"); }
    h::arm_trap(m);
    m
}

// Atari's own 32 words, read off the stock set.
let key = [];
{
    let s = open_lenient("marblemadness", "build/romset-stock");
    for k in 0..32 {
        key.push(h::rd16(s, 0x1FBD0 + k * 2));
    }
}

let names = ["rom", "ours"];
for i in 0..2 {
    let m = leg(i == 1);
    let who = names[i];

    // The table this leg's loop reads: Atari's, or our carried one.
    // T1 pokes it, so a wrong address here would patch bytes nothing
    // reads and the pattern would never arrive.
    let srcaddr = 0x1FBD0;
    if i == 1 {
        let a = ();
        try { a = m.address(0, "sis_paltab"); } catch { a = (); }
        if a == () {
            throw "no symbol sis_paltab in build/rom3.elf: $26B10 "
                + "reads the carried table, and without its address "
                + "T1 would poke Atari's and pass blind";
        }
        srcaddr = a;
    }

    // T0: the 32 words that arrive are Atari's, which on the ported
    // leg is the carried array's transcription as well.
    call_26b10(m);
    for k in 0..32 {
        let got = h::rd16(m, 0xB00000 + k * 2);
        if got != key[k] {
            throw who + " t0: want $" + key[k].to_hex() + " at word "
                  + k + ", got $" + got.to_hex();
        }
    }

    // T2: the words past the table are not written. Four sentinels
    // from $B00040, which is where a 33rd word would land, and one at
    // $B0007E, where a 64-word loop would end.
    for k in 32..36 {
        ppoke16(m, 0xB00000 + k * 2, 0x5A5A);
    }
    ppoke16(m, 0xB0007E, 0x5A5A);

    // T1: a poked source pattern copies through, which is what
    // separates a loop that reads its table from one that emits the
    // words as constants - and the carried array IS 32 constants.
    for k in 0..32 {
        ppoke16(m, srcaddr + k * 2, 0x4000 + k);
    }
    call_26b10(m);
    for k in 0..32 {
        if h::rd16(m, 0xB00000 + k * 2) != 0x4000 + k {
            throw who + " t1: want pattern word through at " + k;
        }
    }
    for k in 32..36 {
        if h::rd16(m, 0xB00000 + k * 2) != 0x5A5A {
            throw who + " t2: word " + k + " was written, the copy "
                  + "runs past 32";
        }
    }
    if h::rd16(m, 0xB0007E) != 0x5A5A {
        throw who + " t2: $B0007E was written, the copy runs to 64";
    }
}

print("26b10 ok: both legs, 32 words through and the 33rd untouched");
