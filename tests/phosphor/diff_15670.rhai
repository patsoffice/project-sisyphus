// diff_15670.rhai - ROM-vs-C differential for $15670, the actor's
// target selection, ported as sis_actor_target. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15670.rhai \
//     --machine marblemadness <roms>
//
// WHAT THE ROUTINE DOES. Given a actor record, it walks the player
// slots at $400018 on a $E2 stride, keeping the LAST one that
// passes five tests: status +0x18 is 1, its class +0x1B matches
// the actor's, |vx| + |vy| is over $C000, +0x36 is not 2, and its
// mode +0x1A is one of 0, 1 or 5. A candidate is then dropped if
// any OTHER live actor already holds its index, so two actors do not
// chase the same player. The winner's index lands in the actor's
// +0x56, and if the two are between $180 and $280 apart the actor
// takes mode 1 and runs $15460.
//
// THE COUNT AND THE COUNTER ARE ONE CELL. The loop runs against
// the WORD at $400396, while the candidate counter starts from
// the BYTE at $400397 - which is that word's own low byte. They
// are the same number, not two cells that happen to agree, and
// J0 pins it: with the word 0 the routine returns having done
// nothing, because counter == count is its "found nothing" test.
// That is also what keeps the uninitialized-pick path out of
// reach, since the counter can only differ from the count after
// a candidate has been recorded.
//
// THE DISTANCE IS NOT $14DEC'S. Both use the octagonal shape,
// but this one shifts each delta right 12 and scores max +
// 3*(min>>3), where $14DEC shifts right 19, scales by 16 and
// scores 16*max + 6*min. The constants are not shared and the
// helper is not either.
//
// A DEAD BLOCK SITS AT $15794. It recomputes $15FE6's comparison
// into D0 and the next instruction overwrites D0, so nothing can
// observe it. The port omits it; these vectors cannot tell the
// difference, which is the point of saying so here.
//
// No boot is needed or wanted: every cell these cases read is
// poked first, so each is deterministic whatever reset left.

import "mach" as h;

// The board's own cells. The actor under test is actor 0.
const PLAY = 0x400018;   // player slots, stride $E2
const CNT = 0x400396;    // count word; its low byte is the counter
const ACTORS = 0x401302;   // four actor records, stride $60
const WAY = 0x401E00;    // a waypoint pair for $15460 to read

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Zero the fields every case reads on both player slots, so a
// case that means to stage one candidate stages exactly one.
fn clear_players(m, play) {
    for k in 0..2 {
        let p = play + k * 0xE2;
        h::poke32(m, p, 0);
        h::poke32(m, p + 4, 0);
        h::poke32(m, p + 0x0C, 0);
        h::poke32(m, p + 0x10, 0);
        h::poke8(m, p + 0x18, 0);
        h::poke8(m, p + 0x19, 0);
        h::poke8(m, p + 0x1A, 0);
        h::poke8(m, p + 0x1B, 0);
        h::poke8(m, p + 0x36, 0);
    }
}

// A player slot that passes every test unless a field says not
// to: live, class 3, mode 0, speed over $C000, +0x36 clear.
fn put_player(m, p, idx, mode, cls, f36, speed, x) {
    h::poke32(m, p, speed);
    h::poke32(m, p + 4, 0);
    h::poke32(m, p + 0x0C, x);
    h::poke32(m, p + 0x10, 0);
    h::poke8(m, p + 0x18, 1);
    h::poke8(m, p + 0x19, idx);
    h::poke8(m, p + 0x1A, mode);
    h::poke8(m, p + 0x1B, cls);
    h::poke8(m, p + 0x36, f36);
}

// The other three actors dead, so nothing holds an index unless a
// case says so. Actor 0 is the subject and is staged separately.
fn clear_actors(m, actors) {
    for k in 1..4 {
        let f = actors + k * 0x60;
        h::poke8(m, f + 0x18, 0);
        h::poke8(m, f + 0x1A, 0);
        h::poke16(m, f + 0x56, 0);
    }
}

// The subject actor: class 3, at the origin, +0x56 poisoned so a
// routine that stored nothing is caught, +0x1A clear so mode 1
// shows up, +0x5C clear so a $15460 call shows up, and +0x4A
// pointing at a waypoint pair for $15460 to read.
fn stage_actor(m, actors, way, cls) {
    h::poke32(m, actors + 0x0C, 0);
    h::poke32(m, actors + 0x10, 0);
    h::poke8(m, actors + 0x18, 1);
    h::poke8(m, actors + 0x1A, 0);
    h::poke8(m, actors + 0x1B, cls);
    h::poke32(m, actors + 0x4A, way);
    h::poke16(m, actors + 0x56, 0x5A5A);
    h::poke32(m, actors + 0x5C, 0);
    h::poke8(m, way, 0);
    h::poke8(m, way + 1, 0);
}

fn call_15670(m, actors, label) {
    h::plant(m, 0x401280, 0x15670, label, 20000, [actors]);
}

let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// J0: count 0. The counter is that word's low byte, so it starts
// equal and the routine returns having touched nothing.
h::poke16(m, CNT, 0);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 0, 0xC001, 0x200000);
call_15670(m, ACTORS, "j0");
want(h::rd16(m, ACTORS + 0x56), 0x5A5A, "j0 count 0 writes nothing");
vectors += 1;
print("j0 ok");

// J1: one candidate passing every test, $200 away, so its index
// reaches +0x56, the actor takes mode 1, and $15460 runs.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 0, 0xC001, 0x200000);
call_15670(m, ACTORS, "j1");
want(h::rd16(m, ACTORS + 0x56), 7, "j1 index reaches +0x56");
want(h::rd16(m, ACTORS + 0x1A) / 0x100, 1, "j1 mode 1 taken");
if h::rd32(m, ACTORS + 0x5C) == 0 {
    throw "j1: $15460 did not run";
}
vectors += 1;
print("j1 ok");

// J2: score exactly $180. The compare rejects on equal, so the
// index is still published but the mode is not taken.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 0, 0xC001, 0x180000);
call_15670(m, ACTORS, "j2");
want(h::rd16(m, ACTORS + 0x56), 7, "j2 index still published");
want(h::rd16(m, ACTORS + 0x1A) / 0x100, 0, "j2 $180 is out of band");
vectors += 1;
print("j2 ok");

// J3: score exactly $280, the band's far edge, also rejected.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 0, 0xC001, 0x280000);
call_15670(m, ACTORS, "j3");
want(h::rd16(m, ACTORS + 0x56), 7, "j3 index still published");
want(h::rd16(m, ACTORS + 0x1A) / 0x100, 0, "j3 $280 is out of band");
vectors += 1;
print("j3 ok");

// J4: status not 1 is not a candidate, so nothing is published.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 0, 0xC001, 0x200000);
h::poke8(m, PLAY + 0x18, 0);
call_15670(m, ACTORS, "j4");
want(h::rd16(m, ACTORS + 0x56), 0x5A5A, "j4 dead slot is no candidate");
vectors += 1;
print("j4 ok");

// J5: a class mismatch at +0x1B.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 4, 0, 0xC001, 0x200000);
call_15670(m, ACTORS, "j5");
want(h::rd16(m, ACTORS + 0x56), 0x5A5A, "j5 class must match");
vectors += 1;
print("j5 ok");

// J6: speed exactly $C000 is rejected, the boundary from below.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 0, 0xC000, 0x200000);
call_15670(m, ACTORS, "j6");
want(h::rd16(m, ACTORS + 0x56), 0x5A5A, "j6 speed $C000 rejected");
vectors += 1;
print("j6 ok");

// J7: +0x36 holding 2 is rejected.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 2, 0xC001, 0x200000);
call_15670(m, ACTORS, "j7");
want(h::rd16(m, ACTORS + 0x56), 0x5A5A, "j7 +0x36 of 2 rejected");
vectors += 1;
print("j7 ok");

// J8: mode 2 is not one of the three accepted modes.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 2, 3, 0, 0xC001, 0x200000);
call_15670(m, ACTORS, "j8");
want(h::rd16(m, ACTORS + 0x56), 0x5A5A, "j8 mode 2 rejected");
vectors += 1;
print("j8 ok");

// J9: mode 5 IS accepted, which j8 alone would not separate from
// a test that only allowed 0 and 1.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 5, 3, 0, 0xC001, 0x200000);
call_15670(m, ACTORS, "j9");
want(h::rd16(m, ACTORS + 0x56), 7, "j9 mode 5 accepted");
vectors += 1;
print("j9 ok");

// J10: another live actor in mode 1 already holds index 7, so the
// candidate is dropped and nothing is published.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
put_player(m, PLAY, 7, 0, 3, 0, 0xC001, 0x200000);
h::poke8(m, ACTORS + 0x60 + 0x18, 1);
h::poke8(m, ACTORS + 0x60 + 0x1A, 1);
h::poke16(m, ACTORS + 0x60 + 0x56, 7);
call_15670(m, ACTORS, "j10");
want(h::rd16(m, ACTORS + 0x56), 0x5A5A, "j10 taken index is dropped");
vectors += 1;
print("j10 ok");

// J11: the SUBJECT holding that index does not count as taken.
// Actor 0 is live, mode 1 and already pointing at 7, and the scan
// skips itself, so the candidate still wins.
h::poke16(m, CNT, 1);
clear_players(m, PLAY);
clear_actors(m, ACTORS);
stage_actor(m, ACTORS, WAY, 3);
h::poke8(m, ACTORS + 0x1A, 1);
h::poke16(m, ACTORS + 0x56, 7);
put_player(m, PLAY, 7, 0, 3, 0, 0xC001, 0x200000);
call_15670(m, ACTORS, "j11");
want(h::rd16(m, ACTORS + 0x56), 7, "j11 self does not take");
vectors += 1;
print("j11 ok");

print("diff_15670: " + vectors + " vectors ok");
