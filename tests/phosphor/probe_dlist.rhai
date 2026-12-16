// probe_dlist.rhai - how many entries does the display queue carry in
// attract? $1A7A8 sorts it, and a sort over a ONE-ENTRY list is the
// same list whatever the comparison does, so this decides whether a
// substituted row for that routine could bite at all.
//
//   phosphor-script run tests/phosphor/probe_dlist.rhai \
//     --machine marblemadness <roms>
//
// The queue is sis_dlist at $4003BC, terminated by $FF. Sampled every
// 60 frames from before the first entry to well past it.

let m = open_lenient("marblemadness", "build/romset-stock");

fn qlen(m) {
    let n = 0;
    while n < 32 {
        if m.read(0, 0x4003BC + n) == 0xFF { break; }
        n += 1;
    }
    n
}

m.run_frames(240);
let f = 240;
let widest = 0;
while f <= 1800 {
    let n = qlen(m);
    if n > widest { widest = n; }
    // THE BYTES THEMSELVES, not just the depth. A three-entry list
    // already in order sorts to itself, so a substituted row would
    // pass whatever the compare did. What makes the row bite is the
    // list being REORDERED, which only the bytes can show.
    if n > 0 && n < 32 {
        let b = [];
        let i = 0;
        while i < n { b.push(m.read(0, 0x4003BC + i)); i += 1; }
        print("frame " + f + ": " + n + " -> " + b);
    }
    m.run_frames(60);
    f += 60;
}
print("widest queue seen in attract: " + widest);
