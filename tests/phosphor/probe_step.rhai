// probe_step.rhai - the two facts ab_cycles.rhai's decomposition rests
// on, measured rather than assumed.
//
//   phosphor-script run tests/phosphor/probe_step.rhai \
//     --machine marblemadness <mame-roms>
//
// ONE: what does m.step() advance? It advances a CYCLE, and the PC is a
// PREFETCH POINTER - it shows the next instruction's address one cycle
// into the current one, then holds for the rest of it. So a boundary
// taken at the first step holding an address charges that instruction's
// remaining cycles to the wrong side.
//
// TWO: WHEN is the long at A7 the shim's own return address? If it can
// be read, the body can be ended at it and the shim's TEARDOWN - the
// stack fixup and rts after the port returns, which a collapse removes
// along with the marshalling - separates from the port's own cycles.
// The answer is the transfer instruction's LAST cycle: the jsr has
// pushed by then and the port has not started. One cycle later is too
// late, and this prints both so the difference is visible rather than
// argued: a port that opens with a push has already moved the stack.

fn rd_l(m, at) {
    let v = 0;
    let i = 0;
    while i < 4 { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

// Walk one call from `at`, reporting where the boundaries land.
fn walk(m, at, port, label) {
    m.run_until(0, [at], 60);
    let ret = rd_l(m, m.regs(0)["A7"]);
    print(label + ": entry $" + at.to_hex() + ", port $" + port.to_hex() +
          ", outer return $" + ret.to_hex());
    let n = 0;
    let arrived = false;
    let w = -1;
    let at_tail = 0;
    while m.regs(0)["PC"] != ret && n < 40000 {
        m.step();
        n += 1;
        let pc = m.regs(0)["PC"];
        if w < 0 {
            if pc == port {
                arrived = true;
                // The transfer instruction's last cycle wins, because
                // this is overwritten on every step of its tail.
                at_tail = rd_l(m, m.regs(0)["A7"]);
            } else if arrived {
                w = n - 1;
                print("  marshalling " + w + " cycles, body starts at " + n);
                print("    A7 long at the transfer's last cycle: $" +
                      at_tail.to_hex() + "   <-- what the gate reads");
                print("    A7 long one cycle later:              $" +
                      rd_l(m, m.regs(0)["A7"]).to_hex() +
                      "   <-- what it read first");
            }
        }
    }
    print("  total " + n + " cycles to the outer return" +
          (if n >= 40000 { " (CAPPED - not a total)" } else { "" }));
}

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
m.run_frames(550);

// A BARE JUMP: the port returns straight to the ROM, so the long at A7
// should be the outer return and the teardown should be nothing.
walk(m, m.address(0, "rom3_1b5a6"), m.address(0, "sis_abs32"), "1B5A6 jmp");

// A STRUCT-ONLY FORWARD: `pea; jsr; addql; rts`, so the long at A7
// should be an address INSIDE the shim - the addql - and the teardown
// is real.
let m2 = open_lenient("marblemadness", "build/romset-mod");
m2.load_elf("build/rom3.elf");
m2.run_frames(300);
walk(m2, m2.address(0, "rom3_26b88"), m2.address(0, "sis_26b88"),
     "26B88 jsr");

// A PORT THAT OPENS WITH A PUSH, which is where the two readings part
// company: sis_1aa38 saves a register first, so one cycle after its
// first instruction begins the stack has already moved and the long
// there is not a return address at all. $1AA38, $1A9CC and $18FD0 all
// threw the gate's guard on this before the read was moved earlier.
let m3 = open_lenient("marblemadness", "build/romset-mod");
m3.load_elf("build/rom3.elf");
m3.run_frames(300);
walk(m3, m3.address(0, "rom3_1aa38"), m3.address(0, "sis_1aa38"),
     "1AA38 jsr, port pushes");
