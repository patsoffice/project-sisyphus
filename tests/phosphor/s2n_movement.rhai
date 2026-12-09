// s2n_movement.rhai - s2n parity checklist, scripted movement.
//
// Same open as s2n_coined, plus a fixed trackball program: +X 8.0
// and -Y 3.0 per frame for 120 frames starting at frame 900, then
// hands off through frame 1477. The drive lands inside the start
// arc transition and perturbs the settle point by a pixel with a
// nonzero leftover velocity; the trackball mirrors stay quiet
// because the game never polls them in the observed state (open
// gameplay-entry question, not a checklist failure). Throws on
// mismatch so the runner exits non-zero.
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

// Input timeline: coin tap at 700, start tap at 823, trackball
// program over frames 900-1020, release, run to 1477.
m.run_frames(700);
m.input("coin", true);
m.run_frames(3);
m.input("coin", false);
m.run_frames(120);
m.input("p1_start", true);
m.run_frames(3);
m.input("p1_start", false);
m.run_frames(74);
let i = 0;
while i < 120 {
    m.input_relative("p1_trackball_x", 8.0);
    m.input_relative("p1_trackball_y", -3.0);
    m.run_frames(1);
    i = i + 1;
}
// The sound watch arms when the drive ends, so the log covers
// the release window only.
let w = m.watch(0xFE0000, "write");
m.run_frames(457);

// Frame counters.
if m.frame_count() != 1477 {
    throw "movement: frame count stuck at " + m.frame_count();
}
if m.read(0, 0x400014) != m.read(0, 0x400016) {
    throw "movement: vblank pair split";
}
if m.read(0, 0x4003F0) != 57 {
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

// Post-drive settle: one pixel off spawn with leftover
// velocity; mirrors quiet (game never polls in this state).
if rd16(m, 0x400024) != 141 {
    throw "movement: marble off settle point";
}
if rd32(m, 0x400018) != 44891 {
    throw "movement: settle velocity changed";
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
if snd_n != 479 {
    throw "movement: sound log length " + snd_n;
}
if snd_hash != 49441095 {
    throw "movement: sound log order changed";
}

// Trap word clean.
check_clean(m, "movement");

print("s2n movement ok: frames=1477 cf0=57 cursor triplets live=" + live + " parity=0 p0=1 settle=141 snd=479/49441095");
