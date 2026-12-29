// diff_28788.rhai - ROM-vs-C differential for $28788, the VBLANK
// driver that runs the whole publish chain every frame.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28788.rhai \
//     --machine marblemadness <roms>
//
// Seventeen calls hang off this one and each is pinned by its own
// differential, so what is asserted here is $28788's OWN logic -
// the latch, the publishes, the gates and the deadman - with the
// callees staged quiet: a player count of zero makes every record
// walk empty, and a clear $4003E2 skips the display build.
//
// THE DEADMAN IS THE INTERESTING PART. $28836 compares $4003F2
// against $4003F0. When they differ it copies one to the other and
// clears the counter at $4003F4. When they AGREE it bumps the
// counter, and once that passes 20 it calls $2822E - which is two
// instructions, "addq.b #1,d0" and a branch to itself. Nothing
// pets the watchdog from in there, so the board resets.
//
// That makes $2822E a deadman, not a crash: $4003F0 is a heartbeat
// somebody else is expected to move, and twenty frames of it
// standing still reboots the machine. It is the same mechanism
// $28A88 uses for the service switch. A port that treats either as
// a fault has the wrong idea about both.
//
// The sound arm reads $4003EA twice with opposite branches:
// $2887E takes "d2 >= cell" to the second test, and $28886 takes
// "d2 <= cell" to the exit, so only d2 STRICTLY greater reaches
// the $41 request, and d2 strictly less just stores. Equal does
// neither - which is why both edges are vectors below.

import "mach" as h;

// IT OPENS build/romset-mod ITSELF rather than taking the machine
// --machine binds, which is the stock set. While this row was dormant
// it ran on that stock machine, so every vector below compared Atari's
// $28788 with itself and passed whatever a port said. The routine is
// substituted now and the plant has to reach the entry patch.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const LATCH = 0x40039A;
const FRAMES = 0x400010;
// THE AXES ARE THE HARDWARE'S. These two were VSCROLL and HSCROLL,
// taken from old-ports/board.c, which had the pair inverted: $400002
// is published to $82_0000, which board.rs decodes as YSCROLL, and the
// x register is the one $287CC clears every frame. The staging cell is
// sis_yscroll and the published copy sis_yscroll_live.
const YSTAGE = 0x400000;
const YLIVE = 0x400002;
const OPT = 0x4003AE;
const FLIP = 0x4003B0;
const SNDW = 0x4003EA;
const HEART = 0x4003F0;
const SEEN = 0x4003F2;
const DEAD = 0x4003F4;
const BUILD = 0x4003E2;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Everything quiet: no players, no display build, a heartbeat that
// differs so the deadman resets rather than counting.
fn base(m) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x40 {
        h::poke8(m, 0x400390 + j, 0);
    }
    h::poke16(m, 0x400396, 0);        // no players
    h::poke8(m, 0x4003E2, 0);         // skip the display build
    h::poke8(m, 0x40039A, 0);         // latch clear
    h::poke8(m, 0x400008, 0);         // skip the scroll arm
    h::poke16(m, 0x4003EA, 0xFFFF);   // -1: skip the sound arm
    h::poke8(m, 0x4003F0, 1);
    h::poke8(m, 0x4003F2, 0);         // differ: the deadman resets
    h::poke8(m, 0x4003F4, 0);
    h::poke8(m, 0x4003AC, 0);         // no start edges
    h::poke8(m, 0x40039E + 4, 0xFF);  // park the aux clock
}

fn run(m) {
    h::plant(m, 0x401280, 0x28788, "28788", 60, []);
}

// ---------------- the latch ----------------

// With the latch byte clear none of the three writes happen.
base(m);
h::poke32(m, 0x400010, 7);
h::poke16(m, YSTAGE, 0x1234);
h::poke16(m, YLIVE, 0);
h::poke16(m, 0x4003B0, 0x0055);
h::poke16(m, 0x4003AE, 0x00AA);
run(m);
want(h::rd32(m, 0x400010), 7, "28788 a clear latch leaves the frame count");
want(h::rd16(m, YLIVE), 0, "28788 a clear latch leaves the scroll copy");
want(h::rd16(m, 0x4003AE), 0x00AA, "28788 a clear latch leaves the option");
vectors += 3;

// Set, it bumps the count, copies the scroll and takes the flipped
// page word, then clears itself.
base(m);
h::poke8(m, 0x40039A, 1);
h::poke32(m, 0x400010, 7);
h::poke16(m, YSTAGE, 0x1234);
h::poke16(m, YLIVE, 0);
h::poke16(m, 0x4003B0, 0x0055);
h::poke16(m, 0x4003AE, 0x00AA);
run(m);
want(h::rd32(m, 0x400010), 8, "28788 the latch bumps the frame count");
want(h::rd16(m, YLIVE), 0x1234, "28788 the latch copies the scroll");
want(h::rd16(m, 0x4003AE), 0x0055, "28788 the latch takes the flipped word");
want(m.read(0, 0x40039A), 0, "28788 the latch clears itself");
vectors += 4;

// ---------------- the deadman ----------------

// A heartbeat that moved: the seen byte catches up and the counter
// resets, whatever it held.
base(m);
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x41);
h::poke8(m, 0x4003F4, 19);
run(m);
want(m.read(0, 0x4003F2), 0x42, "28788 a moved heartbeat is caught up");
want(m.read(0, 0x4003F4), 0, "28788 and the deadman counter resets");
vectors += 2;

// A heartbeat standing still bumps the counter.
base(m);
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x42);
h::poke8(m, 0x4003F4, 5);
run(m);
want(m.read(0, 0x4003F4), 6, "28788 a still heartbeat bumps the counter");
vectors += 1;

// 20 is the last value that is still safe - the test is a signed
// ble, so exactly 20 does not fire.
base(m);
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x42);
h::poke8(m, 0x4003F4, 19);
run(m);
want(m.read(0, 0x4003F4), 20, "28788 a counter of 20 is still safe");
vectors += 1;

// Past 20 it reaches the deadman and never comes back, so this is a
// reachability assertion: a plant would not return from it.
//
// BY SYMBOL, NOT BY $2822E. The deadman is sis_deadman in src/sysctl.c
// now, and it is the one port with no shim and no entry patch - four
// bytes cannot hold a six-byte JMP - so waiting at the ROM address
// waits forever. This vector did exactly that when the port landed: it
// read as "got false want true", the catch arm having swallowed the
// timeout that proved the deadman was never reached.
h::budget(m, 1);
h::arm_trap(m);
for j in 0..0x40 {
    h::poke8(m, 0x400390 + j, 0);
}
h::poke16(m, 0x400396, 0);
h::poke8(m, 0x4003E2, 0);
h::poke8(m, 0x40039A, 0);
h::poke8(m, 0x400008, 0);
h::poke16(m, 0x4003EA, 0xFFFF);
h::poke8(m, 0x4003AC, 0);
h::poke8(m, 0x40039E + 4, 0xFF);
h::poke8(m, 0x4003F0, 0x42);
h::poke8(m, 0x4003F2, 0x42);
h::poke8(m, 0x4003F4, 20);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x28788);
let dead = m.address(0, "sis_deadman");
if dead == () {
    throw "28788: build/rom3.elf has no sis_deadman, so the catch arm " +
          "below would report the deadman unreached for the wrong reason";
}
let reached = true;
try {
    m.run_until(0, dead, 20);
} catch (e) {
    reached = false;
}
want(reached, true, "28788 a counter past 20 reaches the deadman spin");
vectors += 1;

// ---------------- the sound arm ----------------

// A cell of -1 skips the whole arm.
base(m);
h::poke16(m, 0x4003EA, 0xFFFF);
h::poke8(m, 0x4003EE, 0x5A);
run(m);
want(m.read(0, 0x4003EE), 0x5A, "28788 a cell of -1 skips the sound arm");
vectors += 1;

// Otherwise the BIOS answer lands in the cell when it is lower.
// $160 answers something the fixture cannot set, so these vectors
// read the cell back and assert the RELATION the ROM enforces
// rather than a fixed value: after the call the cell holds the
// answer whenever the answer differed, and is untouched when they
// matched.
base(m);
h::poke16(m, 0x4003EA, 0x7FFF);
run(m);
let after_high = h::rd16(m, 0x4003EA);
want(after_high != 0x7FFF, true,
     "28788 a high cell is replaced by a lower answer");
vectors += 1;

base(m);
h::poke16(m, 0x4003EA, after_high);
run(m);
want(h::rd16(m, 0x4003EA), after_high,
     "28788 a cell already equal to the answer is left alone");
vectors += 1;

// ---------------- the display gate ----------------

// $4003E2 clear: neither the option republish nor the build runs.
base(m);
h::poke8(m, 0x4003E2, 0);
h::poke16(m, 0x4003B0, 0x0066);
h::poke16(m, 0x4003AE, 0x00BB);
run(m);
want(h::rd16(m, 0x4003AE), 0x00BB, "28788 a clear E2 skips the republish");
vectors += 1;

// Set, the option word takes the flipped value again before the
// build runs.
base(m);
h::poke8(m, 0x4003E2, 1);
h::poke16(m, 0x4003B0, 0x0066);
h::poke16(m, 0x4003AE, 0x00BB);
run(m);
want(h::rd16(m, 0x4003AE), 0x0066, "28788 a set E2 republishes the option");
vectors += 1;

// ---------------- the four register writes ----------------
//
// NOTHING ABOVE READS A HARDWARE REGISTER, and that is most of what
// this routine does with its unconditional path. Dropping any of the
// three video writes, sourcing one from the staging cell instead of
// the published one, or never kicking the watchdog all passed every
// vector before this group existed.
//
// The witness is a write watch on all four addresses at once, so the
// ORDER is checked as well as the values: $287C2 publishes the scroll,
// $287CC clears the x register, $287D2 forwards the page word and
// $28830 kicks the watchdog, in that order and nowhere else on a quiet
// path.

const VREG_X = 0x800000;
const VREG_Y = 0x820000;
const VREG_BANK = 0x860000;
const WDOG = 0x880000;

fn regs(m, what) {
    let hits = m.hits();
    let seen = [];
    for i in 0..hits.len() {
        seen.push("$" + hits[i].addr.to_hex() + "=" + hits[i].value);
    }
    seen
}

// An `rts` performed here, so a callee's body costs nothing and
// writes nothing: at its entry the return address is at 0(SP). Same
// shape as diff_10fce's, which walks $10FCE's eleven the same way.
fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

fn want_regs(m, what, addrs, values) {
    let hits = m.hits();
    if hits.len() != addrs.len() {
        let seen = [];
        for i in 0..hits.len() {
            seen.push("$" + hits[i].addr.to_hex() + "=" + hits[i].value);
        }
        throw what + ": " + hits.len() + " register writes, want " +
              addrs.len() + ": " + seen;
    }
    for i in 0..addrs.len() {
        if hits[i].addr != addrs[i] {
            throw what + " write " + i + ": at $" + hits[i].addr.to_hex() +
                  ", want $" + addrs[i].to_hex();
        }
        if values[i] != -1 && hits[i].value != values[i] {
            throw what + " write " + i + ": value " + hits[i].value +
                  ", want " + values[i];
        }
        if hits[i].width != 2 {
            throw what + " write " + i + ": width " + hits[i].width +
                  ", want 2";
        }
    }
}

fn arm_regs(m) {
    m.clear_watchpoints();
    m.watch(0x800000, "write");
    m.watch(0x820000, "write");
    m.watch(0x860000, "write");
    m.watch(0x880000, "write");
}

// With the latch CLEAR the published cells are forwarded as they
// stand, so this also shows that the three video writes are outside
// the latch arm: a port that put them inside writes nothing here.
base(m);
h::poke16(m, YSTAGE, 0x1111);
h::poke16(m, YLIVE, 0x2222);
h::poke16(m, FLIP, 0x3333);
h::poke16(m, OPT, 0x4444);
arm_regs(m);
run(m);
want_regs(m, "28788 quiet registers",
          [VREG_Y, VREG_X, VREG_BANK, WDOG],
          [0x2222, 0, 0x4444, -1]);
m.clear_watchpoints();
vectors += 1;

// With the latch SET the same three writes carry the staged values,
// the arm having copied them forward first. A port that published
// before latching sends $2222 and $4444 instead.
base(m);
h::poke8(m, LATCH, 1);
h::poke16(m, YSTAGE, 0x1111);
h::poke16(m, YLIVE, 0x2222);
h::poke16(m, FLIP, 0x3333);
h::poke16(m, OPT, 0x4444);
arm_regs(m);
run(m);
want_regs(m, "28788 latched registers",
          [VREG_Y, VREG_X, VREG_BANK, WDOG],
          [0x1111, 0, 0x3333, -1]);
m.clear_watchpoints();
vectors += 1;

// AND THE DISPLAY ARM ADDS A SECOND BANK WRITE, from the staging cell
// rather than the published one. Five writes, not four, and the fifth
// is the page word the arm has just staged.
base(m);
h::poke8(m, BUILD, 1);
h::poke16(m, YLIVE, 0x2222);
h::poke16(m, FLIP, 0x3333);
h::poke16(m, OPT, 0x4444);
arm_regs(m);
run(m);
want_regs(m, "28788 the build arm republishes",
          [VREG_Y, VREG_X, VREG_BANK, WDOG, VREG_BANK],
          [0x2222, 0, 0x4444, -1, 0x3333]);
m.clear_watchpoints();
vectors += 1;

// ---------------- the call order ----------------
//
// Nine unconditional calls, and swapping two of them or dropping one
// was invisible to every vector above. Ten of the seventeen callees
// are substituted, so most of the sequence can be watched at our own
// symbols; the rest are stopped at their ROM entries, which the patch
// leaves alone.
//
// THE BIOS PAIR IS WATCHED AT ITS TRAMPOLINES, $148 and $15A, because
// that is where a wrong thunk constant would show: both reach the
// motherboard ROM and a port that swapped them would still make two
// BIOS calls.

let SEQ = [
    #{ "sym": "sis_pulse_slow_step", "at": 0, "tag": "26BEE" },
    #{ "sym": "sis_pulse_fast_step", "at": 0, "tag": "26C78" },
    #{ "sym": "sis_palette_cycle", "at": 0, "tag": "26D4E" },
    #{ "sym": "sis_palette_drain", "at": 0, "tag": "26B88" },
    #{ "sym": "", "at": 0x148, "tag": "BIOS 148" },
    #{ "sym": "", "at": 0x15A, "tag": "BIOS 15A" },
    #{ "sym": "sis_countdown_service", "at": 0, "tag": "28A96" },
    #{ "sym": "sis_trackball_sample", "at": 0, "tag": "1AC18" },
    #{ "sym": "sis_service_poll", "at": 0, "tag": "28972" },
    #{ "sym": "sis_boot_poll", "at": 0, "tag": "10146" },
];

let stops = [];
for i in 0..SEQ.len() {
    let row = SEQ[i];
    if row.sym != "" {
        let a = m.address(0, row.sym);
        if a == () || a == 0 {
            throw "28788: " + row.sym + " did not resolve in rom3.elf";
        }
        SEQ[i].at = a;
    }
    stops.push(SEQ[i].at);
}

// The watchdog kick sits between the ninth call and the tenth, so it
// is in the stop set too: landing on it early or late is a reordering
// the values alone would not show.
stops.push(0x880000);

base(m);
h::poke8(m, 0x400008, 0);   // the scroll arm stays shut
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x28788);
m.clear_watchpoints();
m.watch(0x880000, "write");

for i in 0..SEQ.len() {
    let row = SEQ[i];
    let r = m.run_until(0, stops, 20000);
    if r == () {
        throw "28788 call " + (i + 1) + ": never reached $" + row.tag;
    }
    let at = m.pc(0);
    if at != row.at {
        let saw = "$" + at.to_hex();
        for j in 0..SEQ.len() {
            if SEQ[j].at == at {
                saw = "$" + SEQ[j].tag;
            }
        }
        throw "28788 call " + (i + 1) + " is " + saw + ", want $" + row.tag;
    }
    // THE WATCHDOG'S PLACE IN THE SEQUENCE, read from the watch rather
    // than from a stop: it must be unkicked through the first nine and
    // kicked before the tenth.
    let kicks = m.hits().len();
    if i < 9 && kicks != 0 {
        throw "28788: the watchdog was kicked before call " + (i + 1) +
              " ($" + row.tag + ")";
    }
    if i == 9 && kicks != 1 {
        throw "28788: " + kicks + " watchdog kicks before $10146, want 1";
    }
    step_over(m);
    vectors += 2;
}
m.clear_watchpoints();

// ---------------- the scroll arm ----------------
//
// Three conditions at once and no vector above set any of them. The
// stop is OUR symbol: $26D8A is ported, src/pace.c's service calls
// sis_yscroll_pub as a plain C call, and the patched ROM entry is
// never executed. Left as $26D8A every one of these answers false
// and four of the five still pass, which is the trap: only the first
// line below would have reported it.
let SCROLL_SYM = m.address(0, "sis_yscroll_pub");
if SCROLL_SYM == () {
    throw "28788: sis_yscroll_pub is not in the image";
}

fn scroll_arm(m, two, four, slip, sym) {
    base(m);
    h::poke8(m, 0x400008, two);
    h::poke8(m, 0x40000A, four);
    h::poke8(m, 0x400014, slip);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28788);
    let r = m.run_until(0, [sym, 0x400160], 40000);
    if r == () {
        throw "28788 scroll arm: the call did not finish";
    }
    m.pc(0) == sym
}

want(scroll_arm(m, 1, 2, 1, SCROLL_SYM), true, "28788 the scroll arm fires on 1, 2, 1");
want(scroll_arm(m, 0, 2, 1, SCROLL_SYM), false, "28788 a clear +2 shuts the scroll arm");
want(scroll_arm(m, 1, 1, 1, SCROLL_SYM), false, "28788 a +4 of 1 shuts the scroll arm");
want(scroll_arm(m, 1, 2, 0, SCROLL_SYM), false, "28788 a slip of 0 shuts the scroll arm");
want(scroll_arm(m, 1, 2, 2, SCROLL_SYM), false, "28788 a slip of 2 shuts it as well");
// AND THE +4 TEST IS SIGNED. $FF is -1, which is below 2, where an
// unsigned reading makes it 255 and opens the arm.
want(scroll_arm(m, 1, 0xFF, 1, SCROLL_SYM), false, "28788 a +4 of $FF is negative");
want(scroll_arm(m, 1, 0x7F, 1, SCROLL_SYM), true, "28788 and $7F is not");
vectors += 7;

// ---------------- the sound arm's three branches ----------------
//
// THE BIOS QUEUE QUERY ANSWERS ZERO IN THIS FIXTURE, measured rather
// than assumed: with the cell staged at $7FFF the routine stores 0.
// That is what picks the branch here, because the comparison is
// against the CELL and the answer is fixed: $7FFF puts the answer
// BELOW the cell, 0 puts it EQUAL, and a NEGATIVE cell puts it above.
//
// -2 AND NOT -1, the latter being the value that skips the arm whole.
// Without a negative cell the third branch is unreachable from a
// fixture and the cue, the master test and the chase arm are all
// unprovable: four mutations survived every vector above for exactly
// that reason.

fn sound_run(m, cue_sym, tail_sym, cell, master, timer, page) {
    base(m);
    h::poke16(m, 0x4003EA, cell);
    h::poke16(m, 0x400390, master);
    h::poke16(m, 0x40075A, timer);
    h::poke16(m, 0x400392, page);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28788);
    let out = #{ "cue": -1, "tail": false };
    let guard = 0;
    while guard < 8 {
        guard += 1;
        // THE PC IS TESTED BEFORE THE RUN, not after: $400160 holds
        // arm_trap's illegal word as well as being a stop, so calling
        // run_until with the pc already on it executes the word and
        // faults rather than stopping there.
        if m.pc(0) == 0x400160 {
            return out;
        }
        let r = m.run_until(0, [cue_sym, tail_sym, 0x400160], 40000);
        if r == () {
            throw "28788 sound: the call did not finish";
        }
        let at = m.pc(0);
        if at == 0x400160 {
            return out;
        }
        if at == cue_sym {
            out.cue = h::rd32(m, m.regs(0)["A7"] + 4);
        } else {
            out.tail = true;
        }
        step_over(m);
    }
    throw "28788 sound: too many stops";
}

let CUE = m.address(0, "sis_sound_request");
let TAIL = m.address(0, "sis_288f8");
if CUE == () || TAIL == () {
    throw "28788: sis_sound_request or sis_288f8 is not in the image";
}

// THE ANSWER BELOW THE CELL: stored, no cue, and the state byte
// cleared because the answer is zero.
base(m);
h::poke16(m, 0x4003EA, 0x7FFF);
h::poke8(m, 0x4003EE, 0x5A);
run(m);
want(h::rd16(m, 0x4003EA), 0, "28788 a low answer is stored");
want(m.read(0, 0x4003EE), 0, "28788 and a zero answer clears the state");
vectors += 2;

// THE ANSWER EQUAL TO THE CELL: neither branch, and the proof is that
// the cell is NOT WRITTEN AT ALL rather than written with the value it
// already held. A port whose first test admits equality stores the
// same number and is otherwise invisible.
base(m);
h::poke16(m, 0x4003EA, 0);
m.clear_watchpoints();
m.watch(0x4003EA, "write");
run(m);
want(m.hits().len(), 0, "28788 an equal answer writes the cell not at all");
m.clear_watchpoints();
vectors += 1;

// THE ANSWER ABOVE THE CELL: cue $41, then the cell takes the answer.
let above = sound_run(m, CUE, TAIL, 0xFFFE, 0, 0, 0);
want(above.cue, 0x41, "28788 an answer above the cell requests cue $41");
want(h::rd16(m, 0x4003EA), 0, "28788 and then stores it");
vectors += 2;

// THE MASTER TEST IS FOR EXACTLY 1. A master of 0 and a master of 2
// both leave the tail call alone, where a port testing for nonzero
// runs it on the 2.
want(sound_run(m, CUE, TAIL, 0xFFFE, 0, 0, 0).tail, false,
     "28788 a master of 0 skips the tail");
want(sound_run(m, CUE, TAIL, 0xFFFE, 2, 0, 0).tail, false,
     "28788 a master of 2 skips it too");
want(sound_run(m, CUE, TAIL, 0xFFFE, 1, 0, 0).tail, true,
     "28788 a master of 1 reaches it");
vectors += 3;

// ---------------- the chase arm ----------------
//
// Armed from three directions and skipped from one, and $288CA runs
// whichever way it went. The witness is the timer word: $FFFF when
// armed, untouched otherwise.

fn chase(m, cue_sym, tail_sym, timer, page) {
    let out = sound_run(m, cue_sym, tail_sym, 0xFFFE, 1, timer, page);
    if !out.tail {
        throw "28788 chase: the tail call did not run at all";
    }
    h::rd16(m, 0x40075A)
}

// A timer above zero arms it whatever the page says.
want(chase(m, CUE, TAIL, 5, 1), 0xFFFF, "28788 a live timer arms the chase");
// A page of zero arms it.
want(chase(m, CUE, TAIL, 0, 0), 0xFFFF, "28788 page 0 arms the chase");
// A page of exactly 3 arms it, by FALLING THROUGH $288C0's branch.
want(chase(m, CUE, TAIL, 0, 3), 0xFFFF, "28788 page 3 arms the chase");
// Any other page does not, and the tail still runs - which the helper
// above asserts on every one of these.
want(chase(m, CUE, TAIL, 0, 1), 0, "28788 page 1 leaves the timer");
want(chase(m, CUE, TAIL, 0, 2), 0, "28788 page 2 leaves it as well");
want(chase(m, CUE, TAIL, 0, 4), 0, "28788 and page 4");
vectors += 6;

// ---------------- the display arm's own order ----------------
//
// The advance runs before the build, and BOTH stops are now our own
// symbols: this arm is what caught $18DCA's port, because its ROM
// entry stopped being reached the moment the advance became ours and
// the order came back one call short rather than wrong.
let BUILD_SYM = m.address(0, "sis_display_build");
if BUILD_SYM == () {
    throw "28788: sis_display_build is not in the image";
}
let ADV_SYM = m.address(0, "sis_attract_advance");
if ADV_SYM == () {
    throw "28788: sis_attract_advance is not in the image";
}
base(m);
h::poke8(m, BUILD, 1);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x28788);
let order = [];
let guard = 0;
while guard < 6 {
    guard += 1;
    if m.pc(0) == 0x400160 {
        break;
    }
    let r = m.run_until(0, [ADV_SYM, BUILD_SYM, 0x400160], 60000);
    if r == () {
        throw "28788 display arm: the call did not finish";
    }
    if m.pc(0) == 0x400160 {
        break;
    }
    if m.pc(0) == ADV_SYM {
        order.push("18DCA");
    } else {
        order.push("26F3E");
    }
    step_over(m);
}
if order.len() != 2 || order[0] != "18DCA" || order[1] != "26F3E" {
    throw "28788 display arm order: " + order + ", want [18DCA, 26F3E]";
}
vectors += 2;

print("diff_28788 ok: " + vectors + " vectors");
