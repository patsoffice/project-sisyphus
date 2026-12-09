// s2n_attract.rhai - s2n parity checklist, attract scenario.
//
// s2n means start-to-N: boot the real set, run to frame N with no
// inputs, and check the four parity items: frame counters, frame
// triplets, the sound command log, and a clean trap word.
// Throws on mismatch so the runner exits non-zero.
//
// Usage:
//   phosphor-script run tests/phosphor/s2n_attract.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. Fresh boot per script:
// reset skips self-test and shifts later timing, so phases never
// share one machine. Attract mode runs with no inputs, so frame
// 1800 is deterministic. The triplet asserts repeat the
// sight_1800f signature; the counter and sound pins are the
// recorded baseline (see docs/s2n-baseline.md).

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

// Frame counters: the script frame count plus the work-RAM
// counters. $400014/$400016 are the VBLANK byte pair the main
// loop resets each pass, so they agree at a frame boundary;
// $4003F0 is the pacer pass counter, pinned exact. The sound
// watch arms before the run; hits are drained after.
let w = m.watch(0xFE0000, "write");
m.run_frames(1800);
if m.frame_count() != 1800 {
    throw "attract: frame count stuck at " + m.frame_count();
}
let c14 = m.read(0, 0x400014);
let c16 = m.read(0, 0x400016);
if c14 != c16 {
    throw "attract: vblank pair split: " + c14 + "/" + c16;
}
if m.read(0, 0x4003F0) != 162 {
    throw "attract: pacer counter drifted";
}

// Frame triplets: the established sight signature at frame 1800.
let cur = rd32(m, 0x40074E);
if cur != 0x400050 {
    throw "attract: sight cursor moved: " + cur;
}
let live = 0;
for i in 0..6 {
    if rd16(m, cur + i * 2) != 0 {
        live += 1;
    }
}
if live == 0 {
    throw "attract: no triplets at the sight cursor";
}
if rd16(m, 0x400988) != 0 {
    throw "attract: parity word nonzero";
}
if m.read(0, 0x400030) != 1 {
    throw "attract: player-0 status is not 1";
}

// Sound command log: every $FE0000 latch write from boot,
// pinned as count plus order hash.
let h = m.hits();
let snd_n = h.len();
let snd_hash = 0;
for x in h {
    snd_hash = (snd_hash * 31 + x["value"]) % 1000000007;
}
if snd_n != 1663 {
    throw "attract: sound log length " + snd_n;
}
if snd_hash != 822828744 {
    throw "attract: sound log order changed";
}

// Trap word clean: no fault mid-run.
check_clean(m, "attract");

print("s2n attract ok: frames=1800 cf0=162 cursor triplets live=" + live + " parity=0 p0=1 snd=1663/822828744");
