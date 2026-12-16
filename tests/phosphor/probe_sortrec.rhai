// probe_sortrec.rhai - do the two builds agree on the RECORDS the
// sort compares, at the frame where their verdicts diverge?
//
//   phosphor-script run tests/phosphor/probe_sortrec.rhai \
//     --machine marblemadness <roms>
//
// $1A7A8's row witnesses the queue at $4003BC before and after, which
// is what shows a permutation. It does NOT witness what the compare
// actually reads: each queue byte indexes $1F0E2 for a record address,
// and $1A80A reads box words out of THAT. Two indirections, which a
// fixed [address, length] witness cannot follow.
//
// So a phase difference in the records looks exactly like a wrong
// sort: same queue in, different order out. This reads the records on
// both sets at the same frame and says which it is.

const IDMAP = 0x1F0E2;
const QUEUE = 0x4003BC;

fn rd32(m, at) {
    let v = 0;
    let i = 0;
    while i < 4 { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

// The addresses are inlined rather than taken from the consts above:
// a top-level `const` is not visible inside a rhai `fn`, which is the
// same note ab_cycles.rhai carries about its ceiling.
fn survey(m, label) {
    let q = [];
    let i = 0;
    while i < 4 { q.push(m.read(0, 0x4003BC + i)); i += 1; }
    print(label + " queue " + q);
    let n = 0;
    while n < 3 {
        let rec = rd32(m, 0x1F0E2 + n * 4);
        let w = [];
        let k = 0;
        // The first eight words of the record, which is where $1A80A's
        // box coordinates live.
        while k < 8 { w.push(m.read(0, rec + k * 2) * 256 + m.read(0, rec + k * 2 + 1)); k += 1; }
        print("  id " + n + " -> rec $" + rec.to_hex() + " " + w);
        n += 1;
    }
}

let a = open_lenient("marblemadness", "build/romset-stock");
a.run_frames(1318);
survey(a, "STOCK");

let b = open_lenient("marblemadness", "build/romset-mod");
b.run_frames(1318);
survey(b, "MOD  ");
