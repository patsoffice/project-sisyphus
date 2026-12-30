// diff_10fce.rhai - ROM-vs-C differential for $10FCE, the per-frame
// driver, ported as sis_10fce. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10fce.rhai \
//     --machine marblemadness <roms>
//
// WHAT THIS ROUTINE OWNS IS ITS ORDER, AND NOTHING ELSE. $10FCE has
// no branches at all: eleven jsr's in a straight line with two
// addq.b on $4003F0 between them, then rts. There is no state to
// stage and no answer to check, so the only thing a differential
// can pin - and the only thing a port can get wrong - is WHICH
// calls happen, in WHAT order, and where the two heartbeat bumps
// land among them.
//
// So the observable is control flow itself, with the technique
// diff_1101e.rhai and diff_11428.rhai already use: break at each
// callee's entry, read the return address the jsr pushed at (a7),
// then set a7 += 4 and pc to it so the callee never runs. Asserting
// those eleven return addresses in order proves the sequence with
// nothing in between - and it works whether or not the callee is
// ported, which matters here because seven of the eleven are not.
//
// WHY THE HEARTBEAT BUMPS ARE ASSERTED SEPARATELY. $4003F0 is the
// cell $28788's deadman watches: it compares it against $4003F2 and
// reboots the board through sis_deadman after 21 frames with no
// change. $10FCE bumping it TWICE per call is therefore part of the
// machine's liveness, not an incidental store, and a port that
// dropped one or moved it outside the sequence would be a reboot
// twenty-one frames later rather than a visible failure. The frame
// pacer $28DEA bumps the same cell once per wait, which is where
// the rest of the cadence comes from.
//
// ALL ELEVEN ARE OURS NOW. $13EE6 was the last one Atari still owned
// and it is sis_frame_scroll as of this change, so every row names a
// symbol and none is reached through a reverse entry. Breaking at the
// ENTRY rather than at the call is still the point: both kinds break
// the same way, which is what let the rows migrate one at a time.
//
// WHAT CHANGED WHEN THE PORT LANDED. These vectors used to assert the
// return address each jsr pushed, which named the call site exactly
// and so proved the order. Our call sites are in ROM3, so those
// addresses are gone and the witness had to be rebuilt: the run now
// breaks on ALL ELEVEN ENTRIES AT ONCE and asserts which one it
// arrived at, eleven times over. A swapped pair, a dropped call or an
// extra one lands on the wrong entry and fails on the spot, which the
// old form could not see either - it waited for each callee by name,
// so a call made twice or out of turn simply satisfied the next wait.
//
// The heartbeat is read at every stop rather than at two of them, so
// the two bumps are pinned to the gaps they sit in rather than to
// "somewhere before $17230".

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Nothing to stage but the heartbeat and the stack: the routine
// reads no cell it does not write.
fn stage(m) {
    h::budget(m, 0);
    h::arm_trap(m);
    h::poke8(m, 0x4003F0, 0x10);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x10FCE);
}

fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// THE ELEVEN, IN ORDER, WITH THE HEARTBEAT EACH ONE SHOULD SEE. The
// first bump is between $1493C and $17230 and the second between
// $12FD0 and $28624, so the byte reads $10 for the first five, $11
// for the next five and $12 at the last.
let SEQ = [
    #{ "sym": "sis_frame_scroll", "at": 0, "tag": "13EE6",
       "beat": 0x10 },
    #{ "sym": "sis_players_watch", "at": 0, "tag": "251DE", "beat": 0x10 },
    #{ "sym": "sis_hud_project_all", "at": 0, "tag": "189E2",
       "beat": 0x10 },
    #{ "sym": "sis_marble_walk", "at": 0, "tag": "158CC", "beat": 0x10 },
    #{ "sym": "sis_actor_tick_all", "at": 0, "tag": "1493C", "beat": 0x10 },
    #{ "sym": "sis_acid_step_all", "at": 0, "tag": "17230",
       "beat": 0x11 },
    #{ "sym": "sis_mini_tick", "at": 0, "tag": "1912C", "beat": 0x11 },
    #{ "sym": "sis_bird_tick", "at": 0, "tag": "19BAA", "beat": 0x11 },
    #{ "sym": "sis_enemy_tick", "at": 0, "tag": "1844A", "beat": 0x11 },
    #{ "sym": "sis_drive_tick", "at": 0, "tag": "12FD0", "beat": 0x11 },
    #{ "sym": "sis_score_upload", "at": 0, "tag": "28624", "beat": 0x12 },
];

// Resolve all eleven to their ROM3 addresses. $13EE6 joined them
// last: once a callee is ours, sis_frame_drive calls the C
// directly and the ROM entry is never reached from here, so the row
// has to name the symbol or the order becomes unprovable. A symbol that does
// not resolve would make its row unreachable and the whole order
// unprovable, so an unresolved one throws rather than being skipped.
let stops = [];
for i in 0..SEQ.len() {
    let row = SEQ[i];
    if row.sym != "" {
        let a = m.address(0, row.sym);
        if a == () || a == 0 {
            throw "10fce: " + row.sym + " did not resolve in rom3.elf";
        }
        SEQ[i].at = a;
    }
    stops.push(SEQ[i].at);
}

stage(m);

// ELEVEN STOPS, EACH ONE CHECKED AGAINST THE WHOLE SET. Landing on
// the wrong entry is what a reordered, dropped or doubled call looks
// like from here.
for i in 0..SEQ.len() {
    let row = SEQ[i];

    m.run_until(0, stops, 2000);
    let at = m.pc(0);
    if at != row.at {
        let saw = "$" + at.to_hex();
        for j in 0..SEQ.len() {
            if SEQ[j].at == at {
                saw = "$" + SEQ[j].tag;
            }
        }
        throw "10fce call " + (i + 1) + " is " + saw + ", want $" + row.tag;
    }
    want(m.read(0, 0x4003F0), row.beat,
         "10fce the heartbeat at call " + (i + 1) + " ($" + row.tag + ")");
    step_over(m);
    vectors += 2;
}

// AND NO TWELFTH. Stepping over the eleventh puts the pc on the
// plant's own return address, because the last call is a tail jump and
// pops nothing of its own; where it does not, the run continues against
// the same eleven stops plus the trap, and arriving at any of them
// again is a call this routine does not make.
let at = m.pc(0);
if at != 0x400160 {
    let after = stops;
    after.push(0x400160);
    m.run_until(0, after, 4000);
    at = m.pc(0);
}
want(at, 0x400160, "10fce returns after eleven calls and makes no twelfth");
want(m.read(0, 0x4003F0), 0x12, "10fce bumps the heartbeat twice and no more");
vectors += 2;

// THE STACK BALANCE IS NOT ASSERTED HERE and was, before the port.
// Atari's body ends in an rts, so the stack pointer coming back to the
// plant's frame meant something; ours ends in a jmp to $28624, and
// stepping over that pops the plant's return rather than a frame of
// its own. An assertion on $401284 would be restating the pop this
// script just made.

print("diff_10fce ok: " + vectors + " vectors");
