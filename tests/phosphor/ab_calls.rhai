// Where do our cartridge and Atari's part company?
//
// ab_ram.rhai compares the state two machines leave behind and
// ab_writers.rhai compares who wrote each cell. Neither says which
// CALL came first, which is what a structural divergence looks like:
// the real ROM runs a routine we never enter, or enters ours in a
// different order.
//
// The obstacle has always been naming. Our ports are symbols in
// build/game.elf at OUR link addresses; the ROM's are FUN_ tags at
// its own. Half our ports are role-named - sis_hitbox, sis_orient -
// so the symbol cannot supply the ROM address either.
// tools/callmap.py solves that from the doc comments and checks
// itself against the half that ARE named for their entry. With that
// map, a PC on either machine reduces to the same key and the two
// call sequences are directly comparable.
import "../../build/callmap" as cm;

// Walk the breakpoint set, recording each entry as its ROM address.
// `keys` maps a breakpoint address to the canonical ROM address;
// they are the same list on the real machine and a translation on
// ours.
fn trace(mach, bps, keys, frames, cap, label) {
    let seq = [];
    let shown = [];
    let at = [];
    let start = mach.frame_count();
    while mach.frame_count() < start + frames && seq.len() < cap {
        mach.run_until(0, bps, frames);
        let pc = mach.regs(0)["PC"];
        let hit = ();
        for row in keys { if row[0] == pc { hit = row[1]; } }
        if hit == () { break; }
        // The canonical key drives the comparison; the address
        // actually hit drives the report. Printing the key would
        // hide an alias behind its primary, which is how four hits
        // at $2FFB8 came to read as $2FF28. ($2FFB8 is sis_access_idx,
        // a guarded window read - nothing on this machine banks.)
        seq.push(hit);
        shown.push(pc);
        at.push(mach.frame_count());
        // Step off the entry: cycles, until the PC actually moves.
        let g = 0;
        while g < 600 { mach.step(); if mach.regs(0)["PC"] != pc { break; } g += 1; }
    }
    print(label + ": " + seq.len() + " cartridge entries, frames " +
          at[0] + "-" + at[at.len() - 1]);
    [seq, at, shown]
}

fn hexes(seq, lo, n) {
    let out = [];
    let i = lo;
    while i < seq.len() && i < lo + n { out.push("$" + seq[i].to_hex()); i += 1; }
    out
}

let real = open("marblemadness", "/home/pjl/ws/mame-runtime/roms");
let ours = open_lenient("marblemadness", "build/romset");
ours.load_elf("build/game.elf");

// Our side: resolve each port's link address. A row whose symbol is
// absent - inlined, or never linked in - is dropped from BOTH sides,
// so the two breakpoint sets stay in correspondence.
let ourkeys = [];
let realkeys = [];
let missing = 0;
let absent = [];
for row in cm::callmap() {
    let a = ();
    try { a = ours.address(0, row[0]); } catch { a = (); }
    if a == () { missing += 1; absent.push(row[0] + " $" + row[1].to_hex()); }
    else {
        ourkeys.push([a, row[1]]);
        realkeys.push([row[1], row[1]]);
    }
}
// A ROM entry that shares a port with another entry still has to be
// a breakpoint on the real side, or a call there reads as a gap.
// It canonicalises onto the primary, which is what our one function
// answers for.
for row in cm::aliases() {
    let known = false;
    for r in realkeys { if r[1] == row[1] { known = true; } }
    if known { realkeys.push([row[0], row[1]]); }
}
let ourbps = [];
let realbps = [];
for r in ourkeys { ourbps.push(r[0]); }
for r in realkeys { realbps.push(r[0]); }
print("map: " + ourkeys.len() + " ports traceable, " + missing + " symbols absent");
if missing > 0 { print("map: absent - " + absent); }

let ra = trace(real, realbps, realkeys, 400, 120, "real");
let rb = trace(ours, ourbps, ourkeys, 400, 120, "ours");
let a = ra[0]; let afr = ra[1]; let ahit = ra[2];
let b = rb[0]; let bfr = rb[1]; let bhit = rb[2];

let n = if a.len() < b.len() { a.len() } else { b.len() };
let d = -1;
let i = 0;
while i < n { if a[i] != b[i] { d = i; break; } i += 1; }
if d < 0 {
    print("agree over the shorter run of " + n + " entries");
} else {
    print("FIRST DIVERGENCE at entry " + d +
          ": real frame " + afr[d] + ", ours frame " + bfr[d]);
    // REAL side shows the raw PC - on that machine it IS the ROM
    // address, so an alias cannot hide behind its primary. OUR side
    // must show the canonical key: a raw PC there is our own link
    // address and says nothing about which ROM routine it answers.
    print("  real: " + hexes(ahit, d, 6));
    print("  ours: " + hexes(b, d, 6));
    if d > 0 { print("  common prefix: " + hexes(ahit, 0, d)); }
}

// The ordered diff says WHERE they part; the set difference says
// WHAT is missing, which survives a reordering and is the more
// useful of the two while the sequences are still far apart.
fn only(x, y) {
    let out = [];
    for v in x {
        let seen = false;
        for w in y { if v == w { seen = true; } }
        let dup = false;
        for w in out { if v == w { dup = true; } }
        if !seen && !dup { out.push(v); }
    }
    let shown = [];
    for v in out { shown.push("$" + v.to_hex()); }
    shown
}
print("real head: " + hexes(ahit, 0, 22));
print("real frame: " + hexes(afr, 0, 22));
print("ours head: " + hexes(b, 0, 22));
print("ours frame: " + hexes(bfr, 0, 22));
// Both sides are ROM addresses here. The two surviving aliases
// ($1216A, $182BA) can show on the real side under their own address
// and on ours under the primary; that reads as a difference and is
// the honest way round.
print("only real runs: " + only(ahit, b));
print("only ours runs: " + only(b, ahit));
