// diff_11b18.rhai - ROM-vs-C differential for $11B18, the high score
// initials entry. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11b18.rhai \
//     --machine marblemadness <roms>
//
// NOTHING REACHES IT WITHOUT A PLACING SCORE, which is why there is no
// board oracle for this routine and why the fixture forces the answer
// that decides everything: BIOS $1C6 is handed the score and reports
// the rank, or TEN for a score that does not place, and $11B18 returns
// 0 without drawing anything on ten. Breaking at $1C6 and setting D0 is
// how each rank's arm gets reached at all.
//
// THE CALLEES ARE STEPPED OVER AND THE LOOP IS DRIVEN. Entry runs until
// the cursor passes the third letter or the clock expires, and since
// the frame wait is stepped over the clock never ticks: the button
// latch is poked instead, once per pass, so three passes fill the name
// and the loop ends. A fixture that let the wait run would sit for 45
// seconds of emulated time per vector.
//
// TWO CALLEES ARE DELIBERATELY NOT STOPPED AT. BIOS $224 and $1216A run
// for real on both legs, because our side does not call either: $224 is
// MODELED as bios_vaddr in src/bios.h and $1216A is sis_labs. Stopping
// at an address only one leg reaches would report a difference that is
// the port working as intended.

import "mach" as h;

fn leg(ported) {
    open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    })
}

fn stops_of(m, ported) {
    let k = #{};
    for row in [["scatter", "sis_attract_spawn", 0x18CD2],
                ["snd", "sis_sound_request", 0x158AC],
                ["scores", "sis_scores_show", 0x11FF8],
                ["str", "sis_print_string", 0x286B0],
                ["glyph", "sis_glyph_place", 0x28FA0],
                ["num", "sis_num_print", 0x28EB2],
                ["wait", "sis_frame_wait", 0x28DEA],
                ["effort", "sis_effort_pick", 0x180BE]] {
        if ported {
            let at = m.address(0, row[1]);
            if at == () || at == 0 {
                throw "11b18: build/rom3.elf has no " + row[1];
            }
            k[row[0]] = at;
        } else {
            k[row[0]] = row[2];
        }
    }
    // The four BIOS entries are below CARTRIDGE_BASE and identical on
    // both sides: our C calls them through romcall.h thunks.
    k["rank"] = 0x1C6;
    k["reg"] = 0x142;
    k["insert"] = 0x1B4;
    k["retire"] = 0x118;
    k["entry"] = if ported { m.address(0, "sis_initials_enter") } else { 0x11B18 };
    k
}

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

const REC = 0x400018;

fn stage(m, nslots, score, initials, index, tbx, tby) {
    h::budget(m, 5);
    for j in 0..0xE2 {
        h::poke8(m, global::REC + j, 0);
    }
    h::poke16(m, 0x400396, nslots);
    h::poke8(m, global::REC + 0x19, index);
    h::poke32(m, global::REC + 0xBC, score);
    let i = 0;
    for c in initials {
        h::poke8(m, global::REC + 0xC0 + i, c);
        i += 1;
    }
    h::poke8(m, global::REC + 0xC0 + i, 0);
    h::poke8(m, global::REC + 0xC6, tby);
    h::poke8(m, global::REC + 0xC7, tbx);
    h::poke8(m, 0x4003E8, 0);
    h::poke8(m, 0x4003F0, 0);
    h::poke8(m, 0x4003AC, 0);
    h::poke8(m, 0x4006A8, 0);
    h::poke8(m, 0x4006AA, 0);
    // The text descriptor's scratch buffer. $11B18 writes the display
    // string through it and never reads the pointer back.
    h::poke32(m, 0x40041E, 0x401B00);
}

// Run the routine, forcing the rank and driving the entry loop.
fn trace_calls(m, k, rank, presses) {
    h::arm_trap(m);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, global::REC);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", k.entry);

    let log = [];
    let stops = [k.scatter, k.snd, k.scores, k.str, k.glyph, k.num,
                 k.wait, k.effort, k.rank, k.reg, k.insert, k.retire,
                 0x400160];
    let pressed = 0;
    let guard = 0;
    while guard < 400 {
        m.run_until(0, stops, 400000);
        let pc = m.regs(0)["PC"];
        if pc == 0x400160 { break; }
        let sp = m.regs(0)["A7"];
        if pc == k.rank {
            log.push("rank? " + h::rd32(m, sp + 4).to_hex());
            m.set_reg(0, "d0", rank);
        } else if pc == k.scatter {
            log.push("scatter " + h::rd32(m, sp + 4) + " " + h::rd32(m, sp + 8));
        } else if pc == k.snd {
            log.push("snd " + h::rd32(m, sp + 4).to_hex());
        } else if pc == k.scores {
            log.push("scores " + h::rd32(m, sp + 4).to_hex());
        } else if pc == k.str {
            log.push("str " + h::rd32(m, sp + 4).to_hex() +
                     " c" + h::rd32(m, sp + 8) + " r" + h::rd32(m, sp + 12) +
                     " m" + h::rd32(m, sp + 16).to_hex());
        } else if pc == k.glyph {
            // The one character staged in the buffer is what this draws.
            log.push("glyph c" + h::rd32(m, sp + 4) + " r" + h::rd32(m, sp + 8) +
                     " m" + h::rd32(m, sp + 12).to_hex() +
                     " '" + m.read(0, 0x401B00) + "'");
        } else if pc == k.num {
            log.push("num " + h::rd32(m, sp + 4).to_hex() +
                     " f" + h::rd32(m, sp + 8) + " c" + h::rd32(m, sp + 12) +
                     " r" + h::rd32(m, sp + 16) + " w" + h::rd32(m, sp + 20));
        } else if pc == k.reg {
            log.push("reg " + h::rd32(m, sp + 4).to_hex() +
                     " " + h::rd32(m, sp + 8).to_hex());
        } else if pc == k.insert {
            log.push("insert r" + h::rd32(m, sp + 4) +
                     " '" + m.read(0, h::rd32(m, sp + 8) + 4) + "'");
        } else if pc == k.retire {
            log.push("retire " + h::rd32(m, sp + 4).to_hex());
        } else if pc == k.effort {
            log.push("effort");
        } else if pc == k.wait {
            log.push("wait");
            // ONE BUTTON RELEASE PER PASS, up to the count asked for.
            // The latch records releases, not presses, and $11B18 tests
            // it with `& 3`, so bit 0 alone advances the cursor.
            if pressed < presses {
                h::poke8(m, 0x4003AC, 1);
                pressed += 1;
            }
        }
        m.set_reg(0, "pc", h::rd32(m, sp));
        m.set_reg(0, "a7", sp + 4);
        guard += 1;
    }
    if guard >= 400 {
        throw "11b18: ran past 400 calls without returning";
    }
    log
}

fn show(log) {
    let s = "";
    for x in log { s += "\n    " + x; }
    s
}

fn same(got, exp, what) {
    if got.len() != exp.len() {
        throw what + ": " + got.len() + " calls, want " + exp.len() + show(got);
    }
    for i in 0..got.len() {
        if got[i] != exp[i] {
            throw what + " call " + i + ": got '" + got[i] + "' want '" +
                  exp[i] + "'" + show(got);
        }
    }
}

fn run(m, k, d) {
    let vectors = 0;

    // ---------------- J0: a score that does not place ----------------
    // TEN IS THE WHOLE GATE. The routine asks once, sees ten, and
    // returns 0 having drawn nothing and touched nothing: the log holds
    // the question and no answer. A port testing for a NEGATIVE rank -
    // which is what $1B4 answers for the same condition - would draw
    // the entire screen here.
    stage(m, 1, 0x1234, [0x41, 0x42, 0x43], 0, 0, 0);
    let j0 = trace_calls(m, k, 10, 0);
    same(j0, ["rank? 1234"], "j0 a score that does not place");
    want(m.regs(0)["D0"], 0, "j0 answers 0");
    want(m.read(0, global::REC + 0xC0), 0x41, "j0 leaves the initials alone");
    want(m.read(0, 0x4003F0), 0, "j0 does not bump the heartbeat");
    vectors += 4;
    print("j0 ok");

    // ---------------- J1: rank 0, one player ----------------
    // THE WHOLE SEQUENCE, and the order in it is the routine. The
    // scatter and the score line go up first, the two descriptors are
    // registered, then one glyph per cursor position is drawn
    // SELECTED at attribute $1400 and redrawn DESELECTED at $1000 when
    // the cursor leaves it. A port that drew only the new position
    // would leave every letter highlighted.
    //
    // 'A' IS 65 AND ' ' IS 32 in the log, because the character staged
    // in the text buffer is read back as a number.
    stage(m, 1, 0x1234, [0x41, 0x42, 0x43], 0, 0, 0);
    let j1 = trace_calls(m, k, 0, 3);
    same(j1, [
        "rank? 1234",
        "scatter 6 0",
        "scores 0",
        // " #1 ABC": the leading space is what rank 9 drops.
        "glyph c6 r6 m1000 '32'",
        "num 1234 f0 c19 r6 w7",
        "reg " + d.a.to_hex() + " 1400",
        "reg " + d.b.to_hex() + " 1400",
        "glyph c13 r6 m1400 '65'",
        "wait",
        "effort",
        "glyph c13 r6 m1000 '65'",
        "glyph c15 r6 m1400 '66'",
        "wait",
        "effort",
        "glyph c15 r6 m1000 '66'",
        "glyph c17 r6 m1400 '67'",
        "wait",
        "effort",
        "glyph c17 r6 m1000 '67'",
        "insert r0 '65'",
        "retire " + d.a.to_hex(),
        "retire " + d.b.to_hex(),
        "scores ffffffff",
    ], "j1 rank 0 one player");
    want(m.regs(0)["D0"], 1, "j1 answers 1");
    // THE INITIALS GO BACK INTO THE RECORD, which is the only lasting
    // effect the caller sees besides the answer.
    want(m.read(0, global::REC + 0xC0), 0x41, "j1 writes the initials back");
    want(m.read(0, 0x4003F0), 1, "j1 bumps the heartbeat");
    // AND THE CLOCK IS LEFT STOPPED, the same $FF in sixths $16A20 uses.
    want(m.read(0, 0x4003A2), 0xFF, "j1 stops the clock on the way out");
    vectors += 5;
    print("j1 ok");

    // ---------------- J2: rank 9 drops the space ----------------
    // THE ONE RANK THAT IS TWO DIGITS. Every other rank writes a space,
    // a '#' and `rank + '1'`; rank 9 writes '#', '1' and '0' with NO
    // leading space, so the field stays four characters wide. The log
    // sees it as the buffer's first byte: 35 is '#' where J1 saw 32.
    //
    // TWO PLAYERS ALSO ADDS THE SIDE LABEL at column $C row 4, and its
    // attribute is the SLOT's, so slot 1 is $2400. It arrives as
    // sis_overstr + $10, reached through sis_sidelabel, and RESOLVES
    // PER LEG like the two descriptors do: Atari's $22E9E against our
    // own copy's entry 4. The ENTRY is what this asserts, and that is
    // the same on both legs.
    stage(m, 2, 0x1234, [0x41, 0x42, 0x43], 1, 0, 0);
    let j2 = trace_calls(m, k, 9, 3);
    same(j2, [
        "rank? 1234",
        "scatter 6 1",
        "scores 9",
        "str " + d.side.to_hex() + " c12 r4 m2400",
        "glyph c6 r6 m1000 '35'",
        "num 1234 f0 c19 r6 w7",
        "reg " + d.a.to_hex() + " 1400",
        "reg " + d.b.to_hex() + " 1400",
        "glyph c13 r6 m1400 '65'",
        "wait",
        "glyph c13 r6 m1000 '65'",
        "glyph c15 r6 m1400 '66'",
        "wait",
        "glyph c15 r6 m1000 '66'",
        "glyph c17 r6 m1400 '67'",
        "wait",
        "glyph c17 r6 m1000 '67'",
        "insert r9 '65'",
        "retire " + d.a.to_hex(),
        "retire " + d.b.to_hex(),
        "scores ffffffff",
    ], "j2 rank 9 two players");
    vectors += 1;
    print("j2 ok");

    // ---------------- J3: the attract cue ----------------
    // ONE SOUND, GATED ON A CELL NOBODY HERE SETS. $4003E8 nonzero adds
    // cue $1A between the scatter and the score panel, and it is the
    // only call in the routine that is conditional on anything but the
    // player count.
    stage(m, 1, 0x1234, [0x41, 0x42, 0x43], 0, 0, 0);
    h::poke8(m, 0x4003E8, 1);
    let j3 = trace_calls(m, k, 0, 3);
    want(j3[1], "scatter 6 0", "j3 the scatter still comes first");
    want(j3[2], "snd 1a", "j3 then the cue");
    want(j3[3], "scores 0", "j3 and then the score panel");
    vectors += 3;
    print("j3 ok");

    vectors
}

// THE TWO LEGS REGISTER DIFFERENT ADDRESSES, and that is the point
// rather than a problem: Atari's code hands the blitter Atari's
// descriptors, ours hands it ours. What this differential pins is the
// SEQUENCE, so the expected log names whichever pair the leg under test
// should be using. Spelling Atari's two here for the stock leg is the
// reason diff_11b18 appears in memmap.py's RHAI_CONVERTED_OK.
for ported in [false, true] {
    let m = leg(ported);
    if ported { m.load_elf("build/rom3.elf"); }
    let d = if ported {
        #{
            a: m.address(0, "sis_advancedesc"),
            b: m.address(0, "sis_ranksdesc"),
            side: m.address(0, "sis_overstr") + 0x10,
        }
    } else {
        #{ a: 0x22B76, b: 0x228EE, side: 0x22E8E + 0x10 }
    };
    vectors += run(m, stops_of(m, ported), d);
}

print("diff_11b18: " + vectors + " vectors ok");
