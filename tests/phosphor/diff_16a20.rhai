// diff_16a20.rhai - ROM-vs-C differential for $16A20, the sequence
// between two rounds: it stops every clock, shows GAME OVER or OUT OF
// TIME for the players who are out, waits, and counts READY SET GO in
// for the one who is carrying on. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_16a20.rhai \
//     --machine marblemadness <roms>
//
// WHAT IT CHECKS IS THE CALL SEQUENCE, and that is not a weaker claim
// than checking pixels: $16A20 writes almost nothing itself. Its whole
// body is eight callees and the arguments it hands them, so the
// sequence of (callee, arguments) IS the routine. Three cells and two
// record bytes are the only state it touches directly.
//
// NO PIXELS AND NO WAITING, for the same reason. Every callee is
// stepped over rather than run - the stack frame is popped and the PC
// set to the return address - so the 180-frame hold and the three
// 60-frame counts cost nothing and $286B0 never paints. A fixture that
// let them run would spend 420 frames per vector and `run_until` throws
// past 60.
//
// THE PANELS ARE TEXT TABLE ADDRESSES, NOT STRINGS. $286B0 takes the
// ADDRESS OF A POINTER and dereferences it, so what the log below
// records is a cell address: $22E8E is "   OUT OF TIME  ", $22E92 is
// "    GAME OVER   ", $22E96 the blank spacing line, $22EA6, $22EAA and
// $22EAE are READY, SET and GO!, and $1EEF0 holds the two side labels
// behind one more indirection.

import "mach" as h;

// TWO LEGS SINCE $16A20 WAS SUBSTITUTED. Our sis_round_over calls its
// callees by SYMBOL, so a breakpoint on a callee's ROM entry is never
// reached on the ported leg and the routine runs to the trap with an
// empty log. Every stop below resolves per leg for that reason. The
// BIOS entry is the exception and stays numeric: $1BA is below
// CARTRIDGE_BASE, is not substituted, and is the same address on both.
fn leg(ported) {
    open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    })
}

fn strp(m, ported, sym, base, n) {
    let at = if ported { m.address(0, sym) } else { base };
    if at == () || at == 0 {
        throw "16a20: build/rom3.elf has no " + sym +
              ", so this fixture cannot name its entries";
    }
    (at + n * 4).to_hex()
}

fn stops_of(m, ported) {
    let k = #{};
    for row in [["snd", "sis_sound_request", 0x158AC],
                ["str", "sis_print_string", 0x286B0],
                ["hold", "sis_frame_hold", 0x28DB8],
                ["aclear", "sis_alpha_clear_rows", 0x16E8E],
                ["tick", "sis_15884", 0x15884],
                ["respawn", "sis_rspawn", 0x25BAE],
                ["mobrm", "sis_mob_remove", 0x18F46]] {
        if ported {
            let at = m.address(0, row[1]);
            if at == () || at == 0 {
                throw "16a20: build/rom3.elf has no " + row[1] +
                      ", so this fixture cannot step over it";
            }
            k[row[0]] = at;
        } else {
            k[row[0]] = row[2];
        }
    }
    k["bios"] = 0x1BA;
    k["entry"] = if ported { m.address(0, "sis_round_over") } else { 0x16A20 };
    // THE PANEL POINTERS RESOLVE PER LEG TOO, because sis_overstr and
    // sis_readystr are carried: Atari's code pushes the address of an
    // entry in its own ROM and ours pushes &sis_overstr[n] in the ROM3
    // window, so a literal here would compare two things that can never
    // be equal. WHAT THE FIXTURE IS ASSERTING IS THE ENTRY INDEX, which
    // is the same number on both legs, so naming the entry is not a
    // weaker check than naming the address - it is the check that was
    // meant.
    k["out"] = strp(m, ported, "sis_overstr", 0x22E8E, 0);
    k["over"] = strp(m, ported, "sis_overstr", 0x22E8E, 1);
    k["blank"] = strp(m, ported, "sis_overstr", 0x22E8E, 2);
    k["left"] = strp(m, ported, "sis_overstr", 0x22E8E, 3);
    k["right"] = strp(m, ported, "sis_overstr", 0x22E8E, 4);
    k["ready"] = strp(m, ported, "sis_readystr", 0x22EA6, 0);
    k["set"] = strp(m, ported, "sis_readystr", 0x22EA6, 1);
    k["goword"] = strp(m, ported, "sis_readystr", 0x22EA6, 2);
    k
}

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// One slot record is $E2 bytes and the array starts at $400018.
const SLOT0 = 0x400018;
const STRIDE = 0xE2;

fn stage(m, nslots, level, slots) {
    h::budget(m, 5);
    // CLEAR THE WHOLE RECORD, not the fields this fixture sets. A
    // record left holding another vector's class byte takes the final
    // pass down the drop arm instead of the continue arm, and nothing
    // in the log says which field did it.
    for k in 0..(global::STRIDE * 2) {
        h::poke8(m, global::SLOT0 + k, 0);
    }
    h::poke16(m, 0x400396, nslots);
    h::poke16(m, 0x400394, level);
    h::poke16(m, 0x400390, 0x5A5A);
    h::poke8(m, 0x400654, 0);
    h::poke8(m, 0x400656, 0);

    let i = 0;
    for s in slots {
        let at = global::SLOT0 + i * global::STRIDE;
        h::poke8(m, at + 0x18, s.status);
        h::poke8(m, at + 0x19, s.index);
        h::poke8(m, at + 0x1A, s.mode);
        h::poke8(m, at + 0x36, s.support);
        h::poke8(m, at + 0x58, s.cls);
        h::poke8(m, at + 0x6D, 0x11);
        h::poke8(m, at + 0x6E, s.sixths);
        i += 1;
    }
}

// Run $16A20 to completion, stepping over every callee and returning
// the log of what it called with what. The trap at $400160 is the
// return address, so the run ends when the routine returns.
fn trace_calls(m, k) {
    h::arm_trap(m);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", k.entry);

    let log = [];
    let stops = [k.snd, k.str, k.hold, k.aclear, k.tick,
                 k.respawn, k.mobrm, k.bios, 0x400160];
    let guard = 0;
    while guard < 200 {
        m.run_until(0, stops, 200000);
        let pc = m.regs(0)["PC"];
        if pc == 0x400160 { break; }
        let sp = m.regs(0)["A7"];
        if pc == k.snd {
            log.push("snd " + h::rd32(m, sp + 4).to_hex());
        } else if pc == k.str {
            log.push("str " + h::rd32(m, sp + 4).to_hex() +
                     " c" + h::rd32(m, sp + 8) +
                     " r" + h::rd32(m, sp + 12).to_hex() +
                     " m" + h::rd32(m, sp + 16).to_hex());
        } else if pc == k.hold {
            log.push("hold " + h::rd32(m, sp + 4));
        } else if pc == k.aclear {
            log.push("aclear " + h::rd32(m, sp + 4).to_hex());
        } else if pc == k.tick {
            log.push("tick");
        } else if pc == k.respawn {
            log.push("respawn " + h::rd32(m, sp + 4).to_hex() +
                     " " + h::rd32(m, sp + 8));
        } else if pc == k.mobrm {
            log.push("mobrm " + h::rd32(m, sp + 4) +
                     " " + h::rd32(m, sp + 8));
        } else if pc == k.bios {
            log.push("bios " + h::rd32(m, sp + 4));
        }
        // Step over: pop the return address and the call is done.
        m.set_reg(0, "pc", h::rd32(m, sp));
        m.set_reg(0, "a7", sp + 4);
        guard += 1;
    }
    if guard >= 200 {
        throw "16a20: ran past 200 calls without returning";
    }
    log
}

fn slot(status, index, mode, support, cls, sixths) {
    #{ "status": status, "index": index, "mode": mode,
       "support": support, "cls": cls, "sixths": sixths }
}

fn show(log) {
    let s = "";
    for x in log { s += "\n    " + x; }
    s
}

fn same(got, exp, what) {
    if got.len() != exp.len() {
        throw what + ": " + got.len() + " calls, want " + exp.len() +
              show(got);
    }
    for i in 0..got.len() {
        if got[i] != exp[i] {
            throw what + " call " + i + ": got '" + got[i] +
                  "' want '" + exp[i] + "'" + show(got);
        }
    }
}

fn run(m, k) {
    let vectors = 0;

    // ---------------- J0: one player, out of time ----------------
    // A LONE PLAYER WITH NOBODY LEFT. status 2 is the slot that is out, so
    // the survivor count stays 0: the BIOS entry is told 0, the level cue
    // plays, and the panel goes up at column $0D - sis_hudcol index 0,
    // which is `slot + nslots - 1` with both at their smallest.
    stage(m, 1, 2, [slot(2, 0, 0, 0, 0, 0x22)]);
    let j0 = trace_calls(m, k);
    same(j0, [
        "bios 0",
        "snd d",
        "snd 3f",
        "tick",
        "str " + k.blank + " c13 r18 m2000",
        "str " + k.out + " c13 r19 m2000",
        "str " + k.blank + " c13 r1a m2000",
        "str " + k.over + " c13 r1b m2000",
        "str " + k.blank + " c13 r1c m2000",
        "hold 180",
        "aclear 14",
    ], "j0 one player out of time");
    // THE CLOCK IS STOPPED AND THE OLD VALUE KEPT. $FF in sixths is how the
    // timer stops; +$6D is the one-deep history that lets the survivor's
    // clock come back, and a port that stopped the clock without saving
    // would pass every call above and fail here.
    want(m.read(0, 0x400018 + 0x6E), 0xFF, "j0 stops the clock");
    want(m.read(0, 0x400018 + 0x6D), 0x22, "j0 keeps the stopped value");
    want(h::rd16(m, 0x400390), 0x5A5A, "j0 leaves $400390 alone");
    vectors += 4;
    print("j0 ok");

    // ---------------- J1: the two cued levels ----------------
    // LEVELS 3 AND 4 ARE NOT IN sis_levelcue, and that is the whole point
    // of the arm: each plays a PAIR of cues instead of the table's single
    // one, and the pairs are in different orders ($0F then $11, $17 then
    // $15). A port that read the table for every level fails here, and one
    // that swapped either pair fails here and nowhere else.
    // THE TABLE IS INDEXED BY THE LEVEL ITSELF, entry N for level N, which
    // is one past where the bonus panel's reader starts: sis_levelcue holds
    // 9, 11, 13, 18, 23, 25 and 28, so level 1 takes 11 and level 5 takes
    // 25. Reading it as `level - 1` would give 9 and 23 and pass nothing.
    for row in [[3, ["snd f", "snd 11"]], [4, ["snd 17", "snd 15"]],
                [1, ["snd b"]], [5, ["snd 19"]], [6, ["snd 1c"]]] {
        stage(m, 1, row[0], [slot(2, 0, 0, 0, 0, 0)]);
        let got = trace_calls(m, k);
        let exp = ["bios 0"];
        for c in row[1] { exp.push(c); }
        exp.push("snd 3f");
        exp.push("tick");
        exp.push("str " + k.blank + " c13 r18 m2000");
        exp.push("str " + k.out + " c13 r19 m2000");
        exp.push("str " + k.blank + " c13 r1a m2000");
        exp.push("str " + k.over + " c13 r1b m2000");
        exp.push("str " + k.blank + " c13 r1c m2000");
        exp.push("hold 180");
        exp.push("aclear 14");
        same(got, exp, "j1 level " + row[0]);
        vectors += 1;
    }
    print("j1 ok");

    // ---------------- J2: a survivor silences the cue ----------------
    // ONE PLAYER STILL IN. status 1 counts as a survivor, so no level cue
    // plays at all and the BIOS entry is handed the survivor's own index
    // PLUS ONE. $3F still plays: it is outside the arm.
    stage(m, 1, 2, [slot(1, 0, 0, 0, 0, 0x22)]);
    let j2 = trace_calls(m, k);
    // THE HOLD AND THE CLEAR COME FIRST, between the panel loop and the
    // countdown loop, not after either. A survivor's slot paints no panel
    // at all, so the only thing before the wait is the $3F cue - and the
    // wait still happens, because it belongs to the routine and not to the
    // panel.
    //
    // THE SIDE LABEL ARRIVES AS $22E9A, which is sis_overstr + $0C. $16D14
    // pushes the CONTENTS of sis_sidelabel[slot], and that long is a
    // pointer to the descriptor rather than the descriptor: the chain is
    // sidelabel -> overstr + $0C -> "   LEFT PLAYER  ". A port that pushed
    // the sidelabel cell's own address would print whatever $22E9A's bytes
    // decode as.
    same(j2, [
        "bios 1",
        "snd 3f",
        "hold 180",
        "aclear 14",
        "str " + k.blank + " c13 r18 m2000",
        "str " + k.left + " c13 r19 m2000",
        "str " + k.blank + " c13 r1a m2000",
        "str " + k.ready + " c13 r1b m2000",
        "str " + k.blank + " c13 r1c m2000",
        "hold 60",
        "str " + k.set + " c13 r1b m2000",
        "hold 60",
        "str " + k.goword + " c13 r1b m2000",
        "hold 60",
        "aclear 14",
    ], "j2 one player ready set go");
    // THE SURVIVOR'S CLOCK COMES BACK, which is what +$6D was saved for.
    want(m.read(0, 0x400018 + 0x6E), 0x22, "j2 restores the clock");
    want(h::rd16(m, 0x400390), 0, "j2 clears $400390");
    vectors += 3;
    print("j2 ok");

    // ---------------- J3: two players, both out ----------------
    // TWO PLAYERS IS A DIFFERENT PANEL, not the same one twice. The count
    // moves sis_hudcol's index off 0, so the columns become $04 and $16;
    // the slot picks the mode, $2000 for slot 0 and $2400 for slot 1; and
    // TWO EXTRA ROWS APPEAR at $16 and $17, the blank and the side label,
    // which a lone player never gets. Level 4 also makes this the vector
    // that bumps $400654.
    stage(m, 2, 4, [slot(2, 0, 0, 0, 0, 0x22), slot(2, 1, 0, 0, 0, 0x33)]);
    let j3 = trace_calls(m, k);
    same(j3, [
        "bios 0",
        "snd 17",
        "snd 15",
        "snd 3f",
        "tick",
        "str " + k.blank + " c4 r16 m2000",
        "str " + k.left + " c4 r17 m2000",
        "str " + k.blank + " c4 r18 m2000",
        "str " + k.out + " c4 r19 m2000",
        "str " + k.blank + " c4 r1a m2000",
        "str " + k.over + " c4 r1b m2000",
        "str " + k.blank + " c4 r1c m2000",
        "tick",
        "str " + k.blank + " c22 r16 m2400",
        "str " + k.right + " c22 r17 m2400",
        "str " + k.blank + " c22 r18 m2400",
        "str " + k.out + " c22 r19 m2400",
        "str " + k.blank + " c22 r1a m2400",
        "str " + k.over + " c22 r1b m2400",
        "str " + k.blank + " c22 r1c m2400",
        "hold 180",
        "aclear 14",
    ], "j3 two players both out");
    // ONE COUNTER PER LEVEL AND ONLY ONE. Level 4 feeds $400654 and level 5
    // feeds $400656; a port that bumped both, or bumped once for the pass
    // rather than once per slot, fails here.
    want(m.read(0, 0x400654), 2, "j3 counts both slots at level 4");
    want(m.read(0, 0x400656), 0, "j3 leaves level 5's counter alone");
    // BOTH CLOCKS STOP, each keeping its own value.
    want(m.read(0, 0x400018 + 0x6D), 0x22, "j3 keeps slot 0's clock");
    want(m.read(0, 0x400018 + global::STRIDE + 0x6D), 0x33, "j3 keeps slot 1's");
    vectors += 5;
    print("j3 ok");

    // ---------------- J4: the two conditional cues ----------------
    // SUPPORT STATE 2 AND CLASS $10 EACH ADD A CUE, independently and in
    // that order, between the tick and the panel. Both are tested with an
    // EQUALITY against one value, so a port using a bit test would fire
    // them for neighbors they do not cover.
    stage(m, 1, 1, [slot(2, 0, 0, 2, 0x10, 0)]);
    let j4 = trace_calls(m, k);
    same(j4, [
        "bios 0",
        "snd b",
        "snd 3f",
        "tick",
        "snd 46",
        "snd 44",
        "str " + k.blank + " c13 r18 m2000",
        "str " + k.out + " c13 r19 m2000",
        "str " + k.blank + " c13 r1a m2000",
        "str " + k.over + " c13 r1b m2000",
        "str " + k.blank + " c13 r1c m2000",
        "hold 180",
        "aclear 14",
    ], "j4 both conditional cues");
    vectors += 1;
    // AND NEITHER FIRES ONE OFF. $11 is not $10 and 1 is not 2.
    stage(m, 1, 1, [slot(2, 0, 0, 1, 0x11, 0)]);
    let j4b = trace_calls(m, k);
    same(j4b, [
        "bios 0",
        "snd b",
        "snd 3f",
        "tick",
        "str " + k.blank + " c13 r18 m2000",
        "str " + k.out + " c13 r19 m2000",
        "str " + k.blank + " c13 r1a m2000",
        "str " + k.over + " c13 r1b m2000",
        "str " + k.blank + " c13 r1c m2000",
        "hold 180",
        "aclear 14",
    ], "j4b neighboring values fire nothing");
    vectors += 1;
    print("j4 ok");

    // ---------------- J5: the survivor continues ----------------
    // THE LAST PASS ONLY EXISTS FOR TWO PLAYERS WITH ONE LEFT, and it
    // decides what becomes of the one who is out: a clean record is handed
    // to $25BAE to carry on, anything else is dropped. Here slot 1 is clean
    // - mode 0, class 0, support 0 - so it continues, and the RECORD
    // ADDRESS is what gets pushed.
    stage(m, 2, 1, [slot(1, 0, 0, 0, 0, 0x22), slot(2, 1, 0, 0, 0, 0x33)]);
    let j5 = trace_calls(m, k);
    same(j5, [
        "bios 1",
        "snd 3f",
        "tick",
        "str " + k.blank + " c22 r16 m2400",
        "str " + k.right + " c22 r17 m2400",
        "str " + k.blank + " c22 r18 m2400",
        "str " + k.out + " c22 r19 m2400",
        "str " + k.blank + " c22 r1a m2400",
        "str " + k.over + " c22 r1b m2400",
        "str " + k.blank + " c22 r1c m2400",
        "hold 180",
        "aclear 14",
        "str " + k.blank + " c4 r18 m2000",
        "str " + k.left + " c4 r19 m2000",
        "str " + k.blank + " c4 r1a m2000",
        "str " + k.ready + " c4 r1b m2000",
        "str " + k.blank + " c4 r1c m2000",
        "hold 60",
        "str " + k.set + " c4 r1b m2000",
        "hold 60",
        "str " + k.goword + " c4 r1b m2000",
        "hold 60",
        "aclear 14",
        "respawn 4000fa 2",
    ], "j5 the survivor continues");
    // ONLY THE SURVIVOR'S CLOCK COMES BACK. Slot 1 is out and stays stopped.
    want(m.read(0, 0x400018 + 0x6E), 0x22, "j5 restores slot 0's clock");
    want(m.read(0, 0x400018 + global::STRIDE + 0x6E), 0xFF, "j5 leaves slot 1 stopped");
    want(m.read(0, 0x400018 + global::STRIDE + 0x18), 2, "j5 keeps the continuing status");
    vectors += 4;
    print("j5 ok");

    // ---------------- J6: and the one who is dropped ----------------
    // A CLASS THE CONTINUE ARM DOES NOT ALLOW. $20 is neither 0 nor $10, so
    // the record is cleared and its motion object removed instead, and the
    // two arms are exclusive: a port testing the class with a bit mask
    // would take the continue arm here.
    stage(m, 2, 1, [slot(1, 0, 0, 0, 0, 0x22), slot(2, 1, 0, 0, 0x20, 0x33)]);
    let j6 = trace_calls(m, k);
    want(j6[j6.len() - 1], "mobrm 1 1", "j6 drops the record instead");
    want(m.read(0, 0x400018 + global::STRIDE + 0x18), 0, "j6 clears the status");
    vectors += 2;
    // MODE AND SUPPORT ARE THE OTHER TWO GATES, each enough on its own.
    for bad in [["mode", 0x1A], ["support", 0x36]] {
        stage(m, 2, 1, [slot(1, 0, 0, 0, 0, 0x22), slot(2, 1, 0, 0, 0, 0x33)]);
        h::poke8(m, 0x400018 + global::STRIDE + bad[1], 1);
        let g = trace_calls(m, k);
        want(g[g.len() - 1], "mobrm 1 1", "j6 " + bad[0] + " drops too");
        vectors += 1;
    }
    print("j6 ok");

    vectors
}

for ported in [false, true] {
    let m = leg(ported);
    if ported { m.load_elf("build/rom3.elf"); }
    vectors += run(m, stops_of(m, ported));
}

print("diff_16a20: " + vectors + " vectors ok");
