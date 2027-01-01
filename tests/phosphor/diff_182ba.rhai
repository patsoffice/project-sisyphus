// diff_182ba.rhai - ROM-vs-C differential for the $182BA velocity
// mover, the routine $158F6 runs on a marble after the physics and
// before the display.
//
// TWO LEGS, AND THE ONLY WAY TO REACH THE ARMS IS TO STUB $15DB6.
// $182BA opens with an unconditional call to it, and $15DB6 is the
// chase: it rewrites the mode, the target index and the speed before
// either arm is chosen, so a record staged with mode $24 arrives at the
// steering as mode $20 and three of the six arms below are unreachable
// from the entry. Both legs therefore get an RTS poked over $15DB6 and
// both see exactly the record this script staged. A ROM poke sticks in
// this emulator, which is what makes the arrangement possible.
//
// THE COMPARISON IS THE WHOLE RECORD, all $7C bytes of it, between
// Atari's code on the stock set and ours on the patched one, from
// byte-identical staging. The named witnesses below are not the check:
// they are there so a case that reaches no arm cannot pass quietly.
// Several of them assert that two cases AGREE, which is how the match
// test's four conditions are pinned without computing the steering by
// hand: flip any one of them and the case stops agreeing with the
// fallback it is supposed to fall back to.
//
// ONE EDIT TO THE PORT CANNOT BE SEEN FROM HERE, and the teeth run
// that found it is the reason it is written down rather than chased.
// $18384's `bls` could be `blo` and nothing would change: the two
// octagon arms are the same expression when the magnitudes are equal,
// so no input tells them apart.
//
// THE OTHER ONE THE TEETH FOUND IS NOT IN THE PORT. $1841A tests the
// support byte a second time, having just compared it against 2, and
// branches past the fall step if it is zero. Nothing reaches that
// branch, so the C does not carry it and this script cannot miss it.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_182ba.rhai \
//     --machine marblemadness <roms>
//
// The --machine binding is ignored here: this script opens both sets
// itself. No boot is needed or wanted, since every case re-pokes every
// fixture byte the routine reads.

import "mach" as h;

const STOCK_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";

// The record under test sits at $4001DC, past the last record of the
// marble and drive arrays and clear of the pools $26196 scans.
//
// THE TARGET IS A PLAYER SLOT, and it used to be staged as index 3.
// $1EFF6 and $1EFFE are adjacent in the cartridge, so index 3 read off
// the first table lands on the second table's second entry, $400A20,
// which is marble 1 - and that is what this row staged, on the reading
// that the two tables are one flat directory.
//
// THE FIELD CANNOT HOLD 3. Both writers of +$7A copy a slot's own
// `index` off a struct sis_player_rec * (src/actor.c:613 and :1202),
// sis_game_start writes 0 and 1 into those two slots, and the game has
// been played through on ROM3 without another value. sis_extab_t1 is a
// two-element C array now, so index 3 is out of bounds rather than a
// read of the next table, and every case here stages index 1: slot 1,
// at $4000FA, whose record ends at $4001DB, just under the one under
// test.
//
// A RHAI FN CANNOT SEE A CONST, so stage() and blank() below spell
// $4000FA and 1 rather than reading these two.
const SLOT = 0x4001DC;
const TGT = 0x4000FA;
const TGT_IDX = 1;
const SP = 0x401280;
const RECLEN = 0x7C;

// Lay the record out as the case asks. Every field the routine reads
// is written here, so nothing carries over between cases.
fn stage(m, c) {
    // Clear the record whole: a leftover from the previous case is
    // indistinguishable from a field the routine wrote.
    for i in 0..0x7C {
        m.poke(0, 0x4001DC + i, 0);
    }
    h::poke32(m, 0x4001DC + 0x00, c.vx);
    h::poke32(m, 0x4001DC + 0x04, c.vy);
    h::poke32(m, 0x4001DC + 0x08, c.vz);
    h::poke32(m, 0x4001DC + 0x0C, c.px);
    h::poke32(m, 0x4001DC + 0x10, c.py);
    h::poke8(m, 0x4001DC + 0x18, 1);
    h::poke8(m, 0x4001DC + 0x1A, c.mode);
    h::poke8(m, 0x4001DC + 0x1B, c.region);
    h::poke8(m, 0x4001DC + 0x36, c.sup);
    h::poke8(m, 0x4001DC + 0x56, c.drag);
    h::poke32(m, 0x4001DC + 0x68, c.speed);
    h::poke32(m, 0x4001DC + 0x6E, 0x4002C0);
    h::poke16(m, 0x4001DC + 0x7A, c.target);

    // The path pointer's first two bytes, which the fallback arm reads
    // as tile coordinates.
    h::poke8(m, 0x4002C0, c.path_x);
    h::poke8(m, 0x4002C1, c.path_y);
    h::poke8(m, 0x4002C2, 0);
    h::poke8(m, 0x4002C3, 0);

    // The target record, whatever this case does with it.
    for i in 0..0x7C {
        m.poke(0, 0x4000FA + i, 0);
    }
    h::poke8(m, 0x4000FA + 0x18, c.t_status);
    h::poke8(m, 0x4000FA + 0x1A, c.t_mode);
    h::poke8(m, 0x4000FA + 0x1B, c.t_region);
    h::poke32(m, 0x4000FA + 0x0C, c.t_px);
    h::poke32(m, 0x4000FA + 0x10, c.t_py);
}

fn snap(m) {
    let out = [];
    for i in 0..0x7C {
        out.push(m.read(0, 0x4001DC + i));
    }
    return out;
}

// What a case that says nothing about a field leaves there.
fn blank() {
    return #{
        "vx": 0, "vy": 0, "vz": 0, "px": 0, "py": 0,
        "mode": 0x20, "region": 5, "sup": 0, "drag": 0,
        "speed": 0x12345678, "target": 1,
        "path_x": 0, "path_y": 0,
        "t_status": 0, "t_mode": 0, "t_region": 5,
        "t_px": 0, "t_py": 0,
    };
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// THE CASES. Each one names the arm it is for and what it proves.
let cases = [];

// N0: the fall clamp, staged already past the floor so the step has to
// land below it. Nothing but vel_z may move.
let c = blank();
c.sup = 2;
c.vz = 0xFFA40000;
c.vx = 0x00010000;
cases.push(#{ "name": "fall-clamp", "c": c });

// N1: the fall step on its own, well inside the floor.
c = blank();
c.sup = 2;
c.vz = 0x8000;
c.vx = 0x00010000;
cases.push(#{ "name": "fall-step", "c": c });

// N2: a fall that crosses the floor by one. $4A001 down $6000 is
// $50001, which is below it, so the pin fires on the far side of a
// boundary N0 clears by a mile.
c = blank();
c.sup = 2;
c.vz = 0xFFFB5FFF;
cases.push(#{ "name": "fall-floor-edge", "c": c });

// N2b: a fall that stops short of the floor. $45000 down $6000 is
// $4B000, which is inside it, so the pin must NOT fire. Without this
// case a floor set anywhere above $4B000 passes, since N0 and N2 are
// both far enough down that a shallower floor still pins them to the
// same value the assignment writes.
c = blank();
c.sup = 2;
c.vz = 0xFFFBB000;
cases.push(#{ "name": "fall-inside-floor", "c": c });

// N2c: a support state that is neither 0 nor 2. The steering arm has
// to run: the fall arm is `cmpi.b #2`, not a test for any state at
// all, and a support state of 1 is a marble on a surface.
c = blank();
c.sup = 1;
c.px = 0x00010000;
c.path_x = 3;
cases.push(#{ "name": "support-1-steers", "c": c });

// N3: the path fallback with the x distance the larger, which is the
// octagon's first arm.
c = blank();
c.px = 0x00010000;
c.path_x = 3;
cases.push(#{ "name": "path-x-major", "c": c });

// N4: the same distances with the axes swapped, which is its second
// arm. The two must not agree: the arms differ in which magnitude is
// taken whole and which is taken three eighths of.
c = blank();
c.py = 0x00010000;
c.path_y = 3;
cases.push(#{ "name": "path-y-major", "c": c });

// N4b: a path target BEHIND the marble, so the x delta is negative.
// The magnitudes are taken with `neg.l` before the shift and nothing
// downstream looks at their sign; drop the negation and the distance
// comes back as a huge unsigned word that steers the wrong way.
c = blank();
c.px = 0x00180000;
cases.push(#{ "name": "path-x-negative", "c": c });

// N4c: the same on the other axis, because each magnitude is negated
// by its own instruction and a port can get one of the two right.
c = blank();
c.py = 0x00180000;
cases.push(#{ "name": "path-y-negative", "c": c });

// N4d: a path byte with its top bit set. $18332 reads it with `ext.w`
// and `ext.l`, so $FD is three tiles back and not two hundred and
// fifty three forward. The game's own waypoints are tile numbers and
// never negative, which is why this is staged rather than found.
c = blank();
c.path_x = 0xFD;
cases.push(#{ "name": "path-x-signed-byte", "c": c });

// N4e: A DIVIDE THAT OVERFLOWS, which takes positions the game cannot
// reach. The 68010 leaves the destination alone when a `divs.w`
// quotient will not fit a word, so the ROM reads the dividend's own
// low half as the answer, and here that half is zero. A C divide
// returns the truncated quotient instead and steers off. The deltas
// have to be enormous for this: a magnitude of $7F000000 shifts down
// to $7F000, which does not fit the word the distance is kept in, so
// the distance comes back as $F000 and the divisor is NEGATIVE.
c = blank();
c.mode = 0x21;
c.t_status = 1;
c.t_mode = 1;
c.t_px = 0x7F000000;
cases.push(#{ "name": "divide-overflow", "c": c });

// N5: a target that is live, in the same region and in a mode the
// match accepts. The position it steers to is NOT where the path
// bytes point, so this case must differ from N6 below.
c = blank();
c.mode = 0x21;
c.px = 0x00010000;
c.path_x = 3;
c.t_status = 1;
c.t_mode = 1;
c.t_px = 0x00170000;
c.t_py = 0x00040000;
cases.push(#{ "name": "target-live", "c": c });

// N6 to N9: each breaks ONE of the four match conditions and has to
// fall back to the path bytes, which is N3's answer. Mode $20 instead
// of $21, a dead target, a region that differs, and a target mode the
// set does not hold.
c = blank();
c.px = 0x00010000;
c.path_x = 3;
c.t_status = 1;
c.t_mode = 1;
c.t_px = 0x00170000;
c.t_py = 0x00040000;
cases.push(#{ "name": "target-wrong-self-mode", "c": c });

c = blank();
c.mode = 0x21;
c.px = 0x00010000;
c.path_x = 3;
c.t_status = 2;
c.t_mode = 1;
c.t_px = 0x00170000;
c.t_py = 0x00040000;
cases.push(#{ "name": "target-dead", "c": c });

c = blank();
c.mode = 0x21;
c.px = 0x00010000;
c.path_x = 3;
c.t_status = 1;
c.t_mode = 1;
c.t_region = 6;
c.t_px = 0x00170000;
c.t_py = 0x00040000;
cases.push(#{ "name": "target-other-region", "c": c });

c = blank();
c.mode = 0x21;
c.px = 0x00010000;
c.path_x = 3;
c.t_status = 1;
c.t_mode = 2;
c.t_px = 0x00170000;
c.t_py = 0x00040000;
cases.push(#{ "name": "target-mode-2", "c": c });

// N10 and N11: the other two modes the set holds. Both must agree with
// N5, which is what says the set is {0, 1, 5} and not {1} or {0, 1}.
c = blank();
c.mode = 0x21;
c.px = 0x00010000;
c.path_x = 3;
c.t_status = 1;
c.t_mode = 0;
c.t_px = 0x00170000;
c.t_py = 0x00040000;
cases.push(#{ "name": "target-mode-0", "c": c });

c = blank();
c.mode = 0x21;
c.px = 0x00010000;
c.path_x = 3;
c.t_status = 1;
c.t_mode = 5;
c.t_px = 0x00170000;
c.t_py = 0x00040000;
cases.push(#{ "name": "target-mode-5", "c": c });

// N12: the target exactly where the path bytes point, so both deltas
// are zero, the octagonal distance is zero, and the unit vector is
// taken as zero rather than divided. The distance being under $40 also
// floors the speed.
c = blank();
c.px = 0x00040000;
c.py = 0x00040000;
c.vx = 0x00020000;
cases.push(#{ "name": "dist-zero", "c": c });

// N13: a distance of exactly $40, which is the first one that does NOT
// floor the speed. $40000 shifted right twelve is $40 on its own, and
// the other axis contributes nothing.
c = blank();
c.px = 0x00000000;
c.py = 0x00040000;
cases.push(#{ "name": "dist-at-floor", "c": c });

// N14 to N16: mode $24, which rebuilds the step from the drag instead
// of scaling it. Staged at zero distance so the step is the velocity's
// own decay and the three answers differ only in the drag.
c = blank();
c.mode = 0x24;
c.px = 0x00040000;
c.py = 0x00040000;
c.vx = 0x00020000;
cases.push(#{ "name": "mode24-drag-0", "c": c });

c = blank();
c.mode = 0x24;
c.drag = 0x0F;
c.px = 0x00040000;
c.py = 0x00040000;
c.vx = 0x00020000;
cases.push(#{ "name": "mode24-drag-F", "c": c });

c = blank();
c.mode = 0x24;
c.drag = 0x1F;
c.px = 0x00040000;
c.py = 0x00040000;
c.vx = 0x00020000;
cases.push(#{ "name": "mode24-drag-1F", "c": c });

// N17: a drag past $1F, where $1F less the drag goes negative and the
// floor at zero has to catch it. Without the floor the step comes back
// with the wrong sign.
c = blank();
c.mode = 0x24;
c.drag = 0x30;
c.px = 0x00040000;
c.py = 0x00040000;
c.vx = 0x00020000;
cases.push(#{ "name": "mode24-drag-30", "c": c });

// Run every case on one leg and hand back the records it produced.
fn leg(set, cases, ported) {
    let m = open_lenient("marblemadness", set);
    if ported {
        m.load_elf("build/rom3.elf");
    }
    h::arm_trap(m);
    // $15DB6 out of the way on both legs alike. See the head comment.
    //
    // WHICH ADDRESS THAT IS DEPENDS ON THE LEG, since $15DB6 was
    // ported. $182BA is a port too and calls sis_path_arrive directly
    // rather than through the entry patch, so an rts written at $15DB6
    // stops Atari's copy and leaves ours running: the two legs then
    // compare one leg that ran the match against one that skipped it,
    // and the chase's speed write shows up as a divergence at +$68.
    // The rts goes at whichever address the leg will actually enter.
    let gate = 0x15DB6;
    if ported {
        gate = m.address(0, "sis_path_arrive");
    }
    m.poke(0, gate, 0x4E);
    m.poke(0, gate + 1, 0x75);
    let out = [];
    for one in cases {
        stage(m, one.c);
        h::plant(m, 0x401280, 0x182BA, one.name, 400, [0x4001DC]);
        out.push(snap(m));
    }
    return out;
}

let rom = leg(STOCK_SET, cases, false);
let ours = leg(SUB_SET, cases, true);

let vectors = 0;

// THE DIFFERENTIAL ITSELF.
for i in 0..cases.len() {
    let a = rom[i];
    let b = ours[i];
    for k in 0..a.len() {
        if a[k] != b[k] {
            throw cases[i].name + ": record +$" + k.to_hex()
                  + " is $" + a[k].to_hex() + " in the ROM and $"
                  + b[k].to_hex() + " in ours";
        }
    }
    vectors += 1;
}

// Pull a long out of a snapped record.
fn long_at(rec, off) {
    return (rec[off] << 24) + (rec[off + 1] << 16)
           + (rec[off + 2] << 8) + rec[off + 3];
}

// THE WITNESSES, so that no case above can agree vacuously.
let by = #{};
for i in 0..cases.len() {
    by[cases[i].name] = rom[i];
}

// The fall arm writes vel_z and nothing else.
want(long_at(by["fall-clamp"], 0x08), 0xFFFB0000, "fall-clamp vel_z");
want(long_at(by["fall-clamp"], 0x00), 0x00010000, "fall-clamp vel_x");
want(long_at(by["fall-clamp"], 0x68), 0x12345678, "fall-clamp speed");
vectors += 3;
want(long_at(by["fall-step"], 0x08), 0x00002000, "fall-step vel_z");
want(long_at(by["fall-step"], 0x00), 0x00010000, "fall-step vel_x");
vectors += 2;
want(long_at(by["fall-floor-edge"], 0x08), 0xFFFB0000, "fall-edge vel_z");
want(long_at(by["fall-inside-floor"], 0x08), 0xFFFB5000, "fall-inside vel_z");
vectors += 2;

// A support state of 1 steers, and steers to the path answer.
want(long_at(by["support-1-steers"], 0x00),
     long_at(by["path-x-major"], 0x00), "support-1 vel_x");
want(long_at(by["support-1-steers"], 0x08), 0, "support-1 vel_z");
vectors += 2;

// The steering arm writes the velocities and leaves vel_z alone.
want(long_at(by["path-x-major"], 0x08), 0, "path-x vel_z");
vectors += 1;
if long_at(by["path-x-major"], 0x00) == 0x00010000 {
    throw "path-x-major: vel_x never moved, so the case reached no arm";
}
vectors += 1;

// THE OCTAGON, COMPUTED BY HAND, which is the one place this script
// does the arithmetic rather than comparing two of its own answers.
// Three tiles east and half a tile north of a marble at $10000, 0:
// the deltas are $1B0000 and $40000, which shift down to $1B0 and $40.
// $1B0 is the larger, so the distance is $1B0 plus three eighths of
// $40, or $1C8; the unit vector divides out to $F28 and $23E; the
// speed's own high word is $3456; and the two products shifted right
// four and then five land here. Take the smaller magnitude whole
// instead and the distance is $82, which changes both answers.
want(long_at(by["path-x-major"], 0x00), 0x00018C9B, "path-x vel_x");
want(long_at(by["path-x-major"], 0x04), 0x00003AAC, "path-x vel_y");
vectors += 2;

// AND THE SAME DISTANCES WITH THE AXES SWAPPED MIRROR EXACTLY. This
// says the two halves are the same arithmetic and that neither axis is
// reading the other's field; it does NOT say which magnitude is taken
// whole, since swapping the arms moves both cases together. The hand
// computation above is what pins that.
want(long_at(by["path-y-major"], 0x04), long_at(by["path-x-major"], 0x00),
     "path-y vel_y mirrors path-x vel_x");
want(long_at(by["path-y-major"], 0x00), long_at(by["path-x-major"], 0x04),
     "path-y vel_x mirrors path-x vel_y");
vectors += 2;

// A delta on the other side of zero, where the magnitude's own sign
// would otherwise reach the distance. $140000 shifts down to $140 and
// the distance is $158; keep the sign instead and it is $FED8.
want(long_at(by["path-x-negative"], 0x00), 0xFFFE7A8C, "path-x-neg vel_x");
want(long_at(by["path-x-negative"], 0x04), 0x00004DE3, "path-x-neg vel_y");
want(long_at(by["path-y-negative"], 0x04), 0xFFFE7A8C, "path-y-neg vel_y");
want(long_at(by["path-y-negative"], 0x00), 0x00004DE3, "path-y-neg vel_x");
vectors += 4;

// A tile byte on the other side of zero.
want(long_at(by["path-x-signed-byte"], 0x00), 0xFFFE7A8C,
     "path-x-signed vel_x");
vectors += 1;

// AND THE OVERFLOW ITSELF: both components come back zero, because
// that is what the dividend's low word holds, while the distance is
// far too large to have floored the speed.
want(long_at(by["divide-overflow"], 0x00), 0, "divide-overflow vel_x");
want(long_at(by["divide-overflow"], 0x04), 0, "divide-overflow vel_y");
want(long_at(by["divide-overflow"], 0x68), 0x12345678,
     "divide-overflow speed");
vectors += 3;

// A live target steers somewhere else than the path bytes do.
if long_at(by["target-live"], 0x00) == long_at(by["path-x-major"], 0x00) {
    throw "target-live: the live target changed nothing";
}
vectors += 1;

// And each broken condition falls back to exactly the path answer.
for name in ["target-wrong-self-mode", "target-dead",
             "target-other-region", "target-mode-2"] {
    want(long_at(by[name], 0x00), long_at(by["path-x-major"], 0x00),
         name + " vel_x");
    want(long_at(by[name], 0x04), long_at(by["path-x-major"], 0x04),
         name + " vel_y");
    vectors += 2;
}

// While the two other accepted modes land on the live answer.
for name in ["target-mode-0", "target-mode-5"] {
    want(long_at(by[name], 0x00), long_at(by["target-live"], 0x00),
         name + " vel_x");
    vectors += 1;
}

// A zero distance takes the unit vector as zero and floors the speed,
// which leaves the velocity decaying by a thirty-second of itself.
want(long_at(by["dist-zero"], 0x00), 0x0001F000, "dist-zero vel_x");
want(long_at(by["dist-zero"], 0x04), 0, "dist-zero vel_y");
want(long_at(by["dist-zero"], 0x68), 0x00010000, "dist-zero speed");
vectors += 3;

// $40 is the first distance that does not floor it.
want(long_at(by["dist-at-floor"], 0x68), 0x12345678, "dist-at-floor speed");
vectors += 1;

// Mode $24 rebuilds the step from $1F less the drag, eight times the
// step's own high word. A drag past $1F floors at zero rather than
// turning the step around.
want(long_at(by["mode24-drag-0"], 0x00), 0x0001F080, "mode24 drag 0");
want(long_at(by["mode24-drag-F"], 0x00), 0x0001F800, "mode24 drag $F");
want(long_at(by["mode24-drag-1F"], 0x00), 0x00020000, "mode24 drag $1F");
want(long_at(by["mode24-drag-30"], 0x00), 0x00020000, "mode24 drag $30");
vectors += 4;

print("diff_182ba: " + vectors + " vectors ok");
