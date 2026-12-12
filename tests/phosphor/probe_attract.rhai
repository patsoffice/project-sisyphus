// probe_attract.rhai - which of the master FSM's context graph does
// ATTRACT actually exercise on the real board?
//
// A measuring tool, asserts nothing. The question it answers: wiring
// $1101E into main() needs its context filled in, and the transitive
// closure of that context is 75 structs and ~800 fields, most of it
// behind $10504's round-setup chain. If attract never runs $10504,
// the wiring needed to make the master machine DRIVE is a small
// fraction of that, and the rest can wait for a coin.
//
// Phase 1 arms the interesting entries and reports the first fire of
// each. Phase 2 samples the master word over attract.
//
// RESULT WHEN WRITTEN, and the reason step 1 of the roadmap is
// bigger than it looked. Attract DOES run the round setup:
//
//   $11452 setup fsm      frame 306   master=$1
//   $10504 round setup    frame 371   master=$1
//   $1101E master         frame 378   master=$1
//   $28232 attract disp   frame 378
//   $10FCE per-frame      frame 378
//   $16A20               never, through frame 2418
//
// $10504 fires BEFORE $1101E, so it is not the master machine that
// reaches it - $11452 calls it whenever the master word is 1
// (machine.c:336), and the master word is 1 for the whole of
// attract while the setup word rotates 0 -> 2. So the round-prep
// chain, and the terrain, physics and respawn leaves under it, are
// live in attract and cannot be deferred until a coin.
//
// The closure from sis_1101e is 75 structs and about 800 address
// fields, 26 of those structs with no documented addresses at all.
// $16A20 never firing matches machine.h's note that state 4 is the
// one genuinely blocked arm.

import "mach" as h;

let watch = [0x1101E, 0x10504, 0x16A20, 0x28232, 0x11452, 0x10FCE];
let names = ["1101E master", "10504 round setup", "16A20", "28232 attract disp",
             "11452 setup fsm", "10FCE per-frame"];
let todo = [];
for a in watch { todo.push(a); }
let cap = 2400;

print("## phase 1: first fire, cap " + cap + " frames, no coins");
loop {
    if todo.len() == 0 { print("## all fired"); break; }
    if m.frame_count() > cap { break; }
    let ok = true;
    try { m.run_until(0, todo, 60); } catch (err) { ok = false; }
    if !ok { continue; }
    let p = m.pc(0);
    let found = false;
    for a in todo { if a == p { found = true; } }
    if !found {
        print("## stopped at $" + p.to_hex() + " frame " + m.frame_count()
              + " with no match - fault or watchdog");
        break;
    }
    let label = "";
    let i = 0;
    for a in watch { if a == p { label = names[i]; } i += 1; }
    print("FIRE $" + p.to_hex() + " (" + label + ") frame " + m.frame_count()
          + "  master=$" + h::rd16(m, 0x400390).to_hex()
          + " setup=$" + h::rd16(m, 0x400392).to_hex());
    let next = [];
    for a in todo { if a != p { next.push(a); } }
    todo = next;
}
let miss = "";
let i = 0;
for a in watch {
    let still = false;
    for b in todo { if b == a { still = true; } }
    if still { miss += " $" + a.to_hex() + "(" + names[i] + ")"; }
    i += 1;
}
print("## never fired by frame " + m.frame_count() + ":" + miss);

// Phase 1 runs to the cap, so phase 2 needs headroom of its own
// rather than the same number.
let cap2 = m.frame_count() + 600;
print("## phase 2: master/setup word for another 600 frames");
let seen = "";
let last = -1;
let lasts = -1;
while m.frame_count() < cap2 {
    m.run_frames(10);
    let w = h::rd16(m, 0x400390);
    let s = h::rd16(m, 0x400392);
    if w != last || s != lasts {
        print("  frame " + m.frame_count() + "  master=$" + w.to_hex()
              + " setup=$" + s.to_hex());
        last = w;
        lasts = s;
    }
}
print("## done at frame " + m.frame_count());
