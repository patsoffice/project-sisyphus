// mach.rhai - shared machine helpers for the phosphor RHAI
// differentials. Not a check itself: it defines no top-level
// statements, so it stays out of PHOSPHOR_CHECKS.
//
// Import it as a sibling of the importing script:
//
//   import "mach" as h;
//
// The path resolves relative to the script file, not the
// working directory, so the same line works whether the suite
// runs from the repo root, from tests/phosphor, or with an
// absolute script path. That resolution landed in phosphor
// fcbbee4; an older build fails every importing script with
// "Module not found: mach".
//
// Two RHAI constraints shape what lives here:
//
// - A fn body cannot see script-level or module-level consts.
//   That is why plant() carries the trap address, the trap
//   return, the sr value and the stack argument stride as
//   literals in its own body: one copy here instead of one per
//   script.
// - A module namespace cannot be passed as a function
//   argument. A script's own fn bodies reference h:: directly
//   (the import is global, so that resolves); they cannot take
//   h as a parameter.
//
// The planted-call recipe these helpers implement is written
// out once in README.md. Script headers describe the routine
// under test, not the recipe.

// Big-endian stores. write_bytes refuses ROM and unbacked
// addresses, writing nothing, which is what a fixture wants;
// plain m.poke patches ROM silently, so it stays reserved for
// ROM-resident read-only tables.
fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

// Big-endian loads.
fn rd8(m, addr) {
    m.read(0, addr)
}

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

// A clean board after a call or a run: no exception taken. The
// label names the scope being asserted, which is the only part
// a caller can usefully tell apart in the failure.
fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken";
    }
}

// Lay ILLEGAL ($4AFC) in the trap cell at $400160. run_until
// stops before executing it, so a normal return takes no
// exception. Scripts call this once at top level.
fn arm_trap(m) {
    m.poke(0, 0x400160, 0x4A);
    m.poke(0, 0x400160 + 1, 0xFC);
}

// Recycle the watchdog budget.
//
// Nothing kicks the watchdog during a planted call, so the board
// resets itself around frame 8 and the trap cell goes with it.
// A script whose vectors are individually quick stays inside
// frame 0 and never needs this; one whose entry walks a long
// table, or which plants several calls per vector, runs out
// partway through and fails with "the watchdog reset the
// machine" on a vector that is otherwise fine.
//
// Call this before staging, never after: reset clears work RAM,
// so it would wipe the fixture. It re-arms the trap itself,
// since the trap cell is work RAM too.
//
// `limit` is the frame count at which to recycle; 5 leaves room
// for the longest single call seen so far.
fn budget(m, limit) {
    if m.frame_count() >= limit {
        m.reset();
        arm_trap(m);
    }
}

// Plant one call and run it to the trap.
//
//   sp     stack base; $401280 and $400190 are both in use,
//          and a script keeps whichever base its fixture was
//          built around, since the routine under test may read
//          the surrounding RAM
//   entry  ROM entry address
//   label  scope name for the clean-board assert
//   bound  frame bound for run_until, sized as the longest the
//          call may honestly take
//   args   longword arguments, pushed at sp+4 upward in order
//
// Registers go in the order the recipe requires: sr first
// (masking interrupts so handlers cannot change RAM around the
// fixture), then a7, then pc. A caller that needs another
// register staged sets it before calling: plant touches only
// sr, a7 and pc.
//
// Returns D0 after the call. Wrappers that report a return
// value end on the plant call; the rest end it with a
// semicolon and return unit.
fn plant(m, sp, entry, label, bound, args) {
    poke32(m, sp, 0x400160);
    let i = 0;
    while i < args.len() {
        poke32(m, sp + 4 + i * 4, args[i]);
        i += 1;
    }
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", sp);
    m.set_reg(0, "pc", entry);
    m.run_until(0, 0x400160, bound);
    check_clean(m, label);
    m.regs(0)["D0"]
}

// Plant one call on a BOOTED machine with interrupts LEFT ON, for a
// routine that waits on the VBLANK handler and therefore cannot
// return under plant() above.
//
// WHY THE OTHER ONE CANNOT DO THIS, and why this one is not simply
// better. plant() masks with sr $2700 so handlers cannot change RAM
// around the fixture, which is the right default: it makes the
// compared state the routine's own. A routine that ends on $28DEA
// then never returns, because $28DEA clears the tick and spins until
// the handler sets it. Unmasking was tried on a machine that was
// never booted and faults instead, in the Slapstic window, because
// the handler's tables hold reset garbage.
//
// BOOTING FIRST IS WHAT MAKES UNMASKING SAFE, measured both ways on
// the modified set at frame 600:
//
//   sr $2700, booted   $28DEA parks at $034666 for frames 601-606
//                      and the WATCHDOG RESETS THE BOARD in 607
//   sr $2000, booted   returns to the trap in 115,258 cycles,
//                      0 faults, 2 interrupts
//
// The watchdog is handled by the same change rather than separately:
// the real handler pets $880001 every frame it runs, so a live plant
// needs no budget() and is not bound by its eight frames. $10504,
// which budget() could never carry, runs its full seven frames this
// way.
//
// THE COST IS THAT THE HANDLER'S WRITES ARE IN THE WINDOW. Two
// interrupts landed inside the call above, so any cell the handler
// touches is not evidence about the routine: assert cells the
// routine owns, and do not use this to compare a whole RAM band.
// check_clean still holds, because it excludes interrupts and a
// fault would still throw.
fn plant_live(m, sp, entry, label, bound, args) {
    poke32(m, sp, 0x400160);
    let i = 0;
    while i < args.len() {
        poke32(m, sp + 4 + i * 4, args[i]);
        i += 1;
    }
    m.set_reg(0, "sr", 0x2000);
    m.set_reg(0, "a7", sp);
    m.set_reg(0, "pc", entry);
    m.run_until(0, 0x400160, bound);
    check_clean(m, label);
    m.regs(0)["D0"]
}
