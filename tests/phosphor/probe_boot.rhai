// probe_boot.rhai - which UNPORTED cartridge routines does a real
// boot actually execute, and in what order?
//
// NOT a check and deliberately not in PHOSPHOR_CHECKS: it asserts
// nothing, takes about 40 seconds, and its address list is a snapshot
// of what was unported when it was written. It is a measuring tool.
// Regenerate the list from tools/coverage.py's ported set when the
// port has moved on.
//
// Why it exists: the static call graph cannot answer the question.
// The cartridge entry reaches the cold-boot init and the master FSM
// through the low jump table's jsr (a4), so $1101E and $1464A look
// unreachable from $100A8 and a static closure puts them nowhere. The
// board knows. This arms every unported routine as a breakpoint from
// reset, drops each as it fires, and prints the order with the frame.
//
// Two API facts shape the loop. run_until returns the FRAME it
// stopped at rather than the address, so the stop position has to
// come from pc(0). And it THROWS when its budget expires with no hit,
// so every quiet stretch must be caught and stepped over - the first
// 244 frames are BIOS self-test with no cartridge calls at all.
//
// Result when written, against 76 unported routines: 54 execute
// before attract settles, in four clear phases - $1ACE0 and $2FFB8 at
// frame 27 from the BIOS self-test, the cartridge boot at frame 245,
// the setup machine and terrain chain at 306-316, and the master FSM
// with its first level state at 374-378. The other 22 never fire, and
// a companion run that coins up and plays level 1 for 2,500 frames
// reached only one more. See project-sisyphus-s2n.

let todo = [0x100E0, 0x1010A, 0x10110, 0x10116, 0x10146, 0x10FCE, 0x1101E, 0x11452, 0x11654, 0x117B2, 0x118D2, 0x11AD8, 0x11B18, 0x1216A, 0x12186, 0x1281C, 0x1286E, 0x13ADE, 0x13D38, 0x13EE6, 0x1464A, 0x1493C, 0x14966, 0x14DEC, 0x15148, 0x15670, 0x16A20, 0x16EC6, 0x17230, 0x1725A, 0x176D2, 0x177F8, 0x17F66, 0x180BE, 0x1815A, 0x1844A, 0x18972, 0x189E2, 0x18A88, 0x18DCA, 0x1912C, 0x1A236, 0x1A286, 0x1A444, 0x1AA38, 0x1ABD4, 0x1AC18, 0x1ACE0, 0x1AD54, 0x1C014, 0x1C61E, 0x251DE, 0x253EC, 0x25B40, 0x264AA, 0x26B88, 0x26BEE, 0x26C78, 0x26D4E, 0x26D8A, 0x2822E, 0x28232, 0x28468, 0x28788, 0x288F8, 0x2893C, 0x28972, 0x28A96, 0x28C38, 0x28D02, 0x28E00, 0x28FDE, 0x2BC5C, 0x2FF28, 0x2FF40, 0x2FFB8];
let total = todo.len();
let cap = 2400;
print("armed " + total + " unported cartridge routines, cap " + cap + " frames");

loop {
    if todo.len() == 0 { print("## all reached"); break; }
    if m.frame_count() > cap { print("## frame cap"); break; }
    let ok = true;
    try {
        m.run_until(0, todo, 60);
    } catch (err) {
        ok = false;
    }
    if !ok { continue; }
    let p = m.pc(0);
    let found = false;
    for a in todo { if a == p { found = true; } }
    if !found {
        print("## stopped at $" + p.to_hex() + " frame " + m.frame_count()
              + " with no breakpoint match - fault or watchdog");
        break;
    }
    print("HIT $" + p.to_hex() + " frame " + m.frame_count());
    let next = [];
    for a in todo { if a != p { next.push(a); } }
    todo = next;
}
print("## reached " + (total - todo.len()) + " of " + total
      + ", final frame " + m.frame_count());
let miss = "";
for a in todo { miss += " $" + a.to_hex(); }
print("## never reached:" + miss);
