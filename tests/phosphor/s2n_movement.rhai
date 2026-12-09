// s2n_movement.rhai - s2n parity checklist, scripted movement.
//
// Same open as s2n_coined (coin at 700, start at 823, both past
// the ~320-frame self-test that eats early inputs), then the
// oracle level-1 trackball pattern after the start arc closes:
// -Y for 60 frames, +X/-Y for 60, -Y for 60, release to 1699.
// The arc is game setup (state 5 into state 0); state 0 with a
// live mode-1 marble IS level-1 play: the vblank sampler feeds
// hardware deltas into the slot cells every frame and the live
// drive branch consumes them into velocity. The $4000D4 mirror
// stays quiet on the 1-player path, which the pins record.
//
// Usage:
//   phosphor-script run tests/phosphor/s2n_movement.rhai \
//     --machine marblemadness <roms>
//
// Fresh boot per script; pins recorded in docs/s2n-baseline.md.

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during run";
    }
}

// Input timeline: coin tap at 700, start tap at 823, drive
// program over frames 1200-1380, release to 1699.
m.run_frames(700);
m.input("coin", true);
m.run_frames(3);
m.input("coin", false);
m.run_frames(120);
m.input("p1_start", true);
m.run_frames(3);
m.input("p1_start", false);
m.run_frames(374);

// Entry gate: the start arc has closed into live play.
if m.read(0, 0x400391) != 0 {
    throw "movement: start arc still open at drive start";
}
if m.read(0, 0x400030) != 1 {
    throw "movement: marble not live at drive start";
}

// Oracle pattern: -Y, then +X/-Y, then -Y again.
let i = 0;
while i < 60 {
    m.input_relative("p1_trackball_y", -10.0);
    m.run_frames(1);
    i = i + 1;
}
i = 0;
while i < 60 {
    m.input_relative("p1_trackball_x", 5.0);
    m.input_relative("p1_trackball_y", -10.0);
    m.run_frames(1);
    i = i + 1;
}
i = 0;
while i < 60 {
    m.input_relative("p1_trackball_y", -10.0);
    m.run_frames(1);
    i = i + 1;
}
// The sound watch arms when the drive ends, so the log covers
// the release window only.
let w = m.watch(0xFE0000, "write");
m.run_frames(319);

// Frame counters.
if m.frame_count() != 1699 {
    throw "movement: frame count stuck at " + m.frame_count();
}
if m.read(0, 0x400014) != m.read(0, 0x400016) {
    throw "movement: vblank pair split";
}
if m.read(0, 0x4003F0) != 100 {
    throw "movement: pacer counter drifted";
}

// Frame triplets: sight cursor parked with live triplets,
// parity clean, player 0 live.
let cur = rd32(m, 0x40074E);
if cur != 0x400050 {
    throw "movement: sight cursor moved: " + cur;
}
let live = 0;
for j in 0..6 {
    if rd16(m, cur + j * 2) != 0 {
        live += 1;
    }
}
if live == 0 {
    throw "movement: no triplets at the sight cursor";
}
if rd16(m, 0x400988) != 0 {
    throw "movement: parity word nonzero";
}
if m.read(0, 0x400030) != 1 {
    throw "movement: player-0 status is not 1";
}

// Driven settle: far from the 9175040 spawn point with spent
// velocity; the game is still in live play.
if rd32(m, 0x400024) != 5505024 {
    throw "movement: marble x off settle point";
}
if rd32(m, 0x400028) != 11796480 {
    throw "movement: marble y off settle point";
}
if rd32(m, 0x400018) != 0 {
    throw "movement: settle velocity x changed";
}
if rd32(m, 0x40001C) != 0 {
    throw "movement: settle velocity y changed";
}
if m.read(0, 0x400030) != 1 {
    throw "movement: marble not live at settle";
}
if m.read(0, 0x400390) != 0 {
    throw "movement: left live play";
}
if rd16(m, 0x4000D4) != 0 {
    throw "movement: trackball mirror moved";
}

// Sound command log: pinned count plus order hash.
let h = m.hits();
let snd_n = h.len();
let snd_hash = 0;
for x in h {
    snd_hash = (snd_hash * 31 + x["value"]) % 1000000007;
}
if snd_n != 339 {
    throw "movement: sound log length " + snd_n;
}
if snd_hash != 418341693 {
    throw "movement: sound log order changed";
}

// Trap word clean.
check_clean(m, "movement");

print("s2n movement ok: frames=1699 cf0=100 cursor triplets live=" + live + " parity=0 p0=1 settle=5505024/11796480 snd=339/418341693");
