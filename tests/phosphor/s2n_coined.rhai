// s2n_coined.rhai - s2n parity checklist, coined no-input scenario.
//
// Boot, coin at frame 700, start at frame 823, then hands off: no
// further input through frame 1403. The coin plus start opens a
// deterministic sub-state 5 arc (credit display consumed, marble
// parked at spawn) that rejoins attract by frame 1150. Throws on
// mismatch so the runner exits non-zero.
//
// Usage:
//   phosphor-script run tests/phosphor/s2n_coined.rhai \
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

// Input timeline: coin tap at 700, start tap at 823. The sound
// watch arms at the start tap, so the log covers the no-input
// roll window only.
m.run_frames(700);
m.input("coin", true);
m.run_frames(3);
m.input("coin", false);
m.run_frames(120);
m.input("p1_start", true);
m.run_frames(3);
m.input("p1_start", false);
let w = m.watch(0xFE0000, "write");
m.run_frames(577);

// Frame counters.
if m.frame_count() != 1403 {
    throw "coined: frame count stuck at " + m.frame_count();
}
if m.read(0, 0x400014) != m.read(0, 0x400016) {
    throw "coined: vblank pair split";
}
if m.read(0, 0x4003F0) != 128 {
    throw "coined: pacer counter drifted";
}

// Frame triplets: sight cursor parked with live triplets,
// parity clean, player 0 live.
let cur = rd32(m, 0x40074E);
if cur != 0x400050 {
    throw "coined: sight cursor moved: " + cur;
}
let live = 0;
for i in 0..6 {
    if rd16(m, cur + i * 2) != 0 {
        live += 1;
    }
}
if live == 0 {
    throw "coined: no triplets at the sight cursor";
}
if rd16(m, 0x400988) != 0 {
    throw "coined: parity word nonzero";
}
if m.read(0, 0x400030) != 1 {
    throw "coined: player-0 status is not 1";
}

// Post-arc state: sub-state back to 0, marble parked at spawn,
// trackball mirrors quiet with no input fed.
if m.read(0, 0x400391) != 0 {
    throw "coined: start arc still open";
}
if rd16(m, 0x400024) != 140 {
    throw "coined: marble off spawn";
}
if rd16(m, 0x4000D4) != 0 {
    throw "coined: trackball mirror moved with no input";
}

// Sound command log: pinned count plus order hash.
let h = m.hits();
let snd_n = h.len();
let snd_hash = 0;
for x in h {
    snd_hash = (snd_hash * 31 + x["value"]) % 1000000007;
}
if snd_n != 596 {
    throw "coined: sound log length " + snd_n;
}
if snd_hash != 857050229 {
    throw "coined: sound log order changed";
}

// Trap word clean.
check_clean(m, "coined");

print("s2n coined ok: frames=1403 cf0=128 cursor triplets live=" + live + " parity=0 p0=1 spawn=140 snd=596/857050229");
