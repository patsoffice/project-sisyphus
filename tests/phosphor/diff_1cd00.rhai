// diff_1cd00.rhai - ROM-vs-C differential for the $1CD00 plane
// collision, ported as sis_plane_hit in src/heightfield.c. Pokes a
// plane list into the ROM, stages a record and the six reference
// cells, calls the entry, and asserts the velocity, the position and
// the answer. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1cd00.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS build/romset-mod ITSELF rather than taking the machine
// --machine binds, which is the stock set: $1CD00 is substituted, so
// the plant at that address reaches the entry patch and our C.
//
// THE PLANES ARE POKED AT sis_planes, WHOSE ADDRESS COMES FROM THE ELF.
// A ROM poke sticks in phosphor, so this stages the geometry rather
// than hunting for a level whose own planes happen to exercise an arm.
//
// IT USED TO POKE $24B5E AND $24C5E, the cartridge addresses, because
// that is where the data was. Both are carried now - sis_planes is a
// struct array and sis_planetab holds pointers into it - so the pokes
// have to follow the arrays or they stage bytes our C never reads,
// leaving every vector below comparing the real level geometry against
// a model built from planes that were never installed. The addresses
// are looked up rather than written down for the same reason the
// pointer pokes are now computed: our .rodata layout is the linker's.
//
// THE SIX TEST-POINT COORDINATES ARE THE FIXTURE'S ARGUMENTS and the
// cells are worked backwards from them. $1CD42 builds both points
// from the SECOND record's three position words, adding eight to the
// first two, and then subtracts sis_pub_x, sis_pub_y and sis_norm for
// one and the high words of sis_save_x, sis_save_y and sis_save_gnd
// for the other. With the record's words left at zero those cells are
// the only handle, so setup() sets each to eight less the coordinate
// it wants. The three save longs are also what a slide or a reverse
// copies over the position, which is why savex() and friends spell
// the same arithmetic for the assertions.
//
// MOST PLANES HERE ARE HORIZONTAL AND SCALED BY SIXTEEN: a normal of
// (0, 0, 16) with the box wide open and the origin at zero, so the
// distance is sixteen times the point's z. That is what lets a box of
// SIGNED BYTES hold a point whose distance clears $400: a z of 100 is
// inside the box and 1,600 away from the plane.
//
// A MARKED NORMAL IS $1000 PLUS THE VALUE, so the one-plane lists
// below carry $1000 for a zero x normal; $1CDDC's subtraction is what
// group P8 is about.
//
// THE RECORD IS STAGED AT $400900, clear of the two player slots, so
// the kill path takes its $15BD0 arm. The slot arm has its own
// vector, staged over sis_slots[0] itself, which reset RAM makes
// safe.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const REC = 0x400900;
const AT = 0x400A00;
let PLANES = m.address(0, "sis_planes");
let PLANETAB = m.address(0, "sis_planetab");
const SLOT0 = 0x400018;
const V0X = 0x1000;
const V0Y = 0x2000;
const V0Z = 0x100000;
// $100000 down seven is $2000, times sixteen is $20000, down eight is
// $200, and sixteen times that is $2000 off the third component.
const SLID_Z = 0x000FE000;

// The ROM refuses write_bytes, so a plane goes in a byte at a time.
// THE SIX BOUNDS ARE SEPARATE because a vector that pinches one axis
// has to leave the other two open: a box narrow on all three excludes
// the point on an axis the vector is not about, and the plane is then
// skipped for the wrong reason. plane() below is the wide-open case.
fn planeb(m, at, nx, ny, nz, lx, hx, ly, hy, lz, hz, ox, oy, oz) {
    m.poke(0, at, (nx >> 8) & 0xFF);
    m.poke(0, at + 1, nx & 0xFF);
    m.poke(0, at + 2, (ny >> 8) & 0xFF);
    m.poke(0, at + 3, ny & 0xFF);
    m.poke(0, at + 4, (nz >> 8) & 0xFF);
    m.poke(0, at + 5, nz & 0xFF);
    m.poke(0, at + 6, lx & 0xFF);
    m.poke(0, at + 7, hx & 0xFF);
    m.poke(0, at + 8, ly & 0xFF);
    m.poke(0, at + 9, hy & 0xFF);
    m.poke(0, at + 10, lz & 0xFF);
    m.poke(0, at + 11, hz & 0xFF);
    m.poke(0, at + 12, ox & 0xFF);
    m.poke(0, at + 13, oy & 0xFF);
    m.poke(0, at + 14, oz & 0xFF);
    m.poke(0, at + 15, 0);
}

fn plane(m, at, nx, ny, nz, lo, hi, ox, oy, oz) {
    planeb(m, at, nx, ny, nz, lo, hi, lo, hi, lo, hi, ox, oy, oz);
}

// A LIST POINTER, POKED BYTE BY BYTE. h::poke32 goes through
// write_bytes, which refuses a ROM address outright - "which the CPU
// cannot write, so nothing was written" - and sis_planetab lives in
// ROM3. m.poke is the one that sticks, which is what the planes
// themselves have always used.
fn poke_ptr(m, at, v) {
    m.poke(0, at, (v >> 24) & 0xFF);
    m.poke(0, at + 1, (v >> 16) & 0xFF);
    m.poke(0, at + 2, (v >> 8) & 0xFF);
    m.poke(0, at + 3, v & 0xFF);
}

// A marked plane whose box admits nothing, to end a list after a
// plane that has to carry a value in its own x normal.
fn cap(m, at) {
    m.poke(0, at, 0x10);
    m.poke(0, at + 1, 0x00);
    m.poke(0, at + 2, 0);
    m.poke(0, at + 3, 0);
    m.poke(0, at + 4, 0);
    m.poke(0, at + 5, 0);
    m.poke(0, at + 6, 127);
    m.poke(0, at + 7, 0x80);
    m.poke(0, at + 8, 127);
    m.poke(0, at + 9, 0x80);
    m.poke(0, at + 10, 127);
    m.poke(0, at + 11, 0x80);
    m.poke(0, at + 12, 0);
    m.poke(0, at + 13, 0);
    m.poke(0, at + 14, 0);
    m.poke(0, at + 15, 0);
}

fn savex(bx) {
    (((8 - bx) << 16) & 0xFFFF0000) | 0xAAAA
}

fn savey(by) {
    (((8 - by) << 16) & 0xFFFF0000) | 0xBBBB
}

fn saveg(bz) {
    (((0 - bz) << 16) & 0xFFFF0000) | 0xCCCC
}

fn setup(m, rec, ax, ay, az, bx, by, bz, vx, vy, vz, support) {
    for i in 0..0x60 {
        h::poke8(m, rec + i, 0);
    }
    for i in 0..0x20 {
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke32(m, rec, vx);
    h::poke32(m, rec + 4, vy);
    h::poke32(m, rec + 8, vz);
    h::poke32(m, rec + 0x0C, 0x11111111);
    h::poke32(m, rec + 0x10, 0x22222222);
    h::poke32(m, rec + 0x14, 0x33333333);
    h::poke8(m, rec + 0x36, support);
    // The second record's three position words stay zero, so the
    // points are eight, eight and zero before the cells come off.
    h::poke32(m, 0x400A00 + 0x0C, 0);
    h::poke32(m, 0x400A00 + 0x10, 0);
    h::poke32(m, 0x400A00 + 0x14, 0);
    h::poke16(m, 0x400690, (8 - ax) & 0xFFFF);
    h::poke16(m, 0x400692, (8 - ay) & 0xFFFF);
    h::poke16(m, 0x400694, (0 - az) & 0xFFFF);
    h::poke32(m, 0x400684, ((((8 - bx) << 16) & 0xFFFF0000) | 0xAAAA));
    h::poke32(m, 0x400688, ((((8 - by) << 16) & 0xFFFF0000) | 0xBBBB));
    h::poke32(m, 0x40068C, ((((0 - bz) << 16) & 0xFFFF0000) | 0xCCCC));
}

fn hit(m, label, rec, at, which) {
    h::plant(m, 0x401280, 0x1CD00, label, 200, [rec, at, which])
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

fn state(m, label, rec, vx, vy, vz, px, py, pz) {
    want(h::rd32(m, rec), vx, label + " +0");
    want(h::rd32(m, rec + 4), vy, label + " +4");
    want(h::rd32(m, rec + 8), vz, label + " +8");
    want(h::rd32(m, rec + 0x0C), px, label + " +C");
    want(h::rd32(m, rec + 0x10), py, label + " +10");
    want(h::rd32(m, rec + 0x14), pz, label + " +14");
}

// Nothing moved: the three staged positions and the entry velocity.
fn calm(m, label, rec) {
    state(m, label, rec, 0x1000, 0x2000, 0x100000,
          0x11111111, 0x22222222, 0x33333333);
}

h::arm_trap(m);

let vectors = 0;

// ---------------- P0: the index of -1 ----------------
//
// $1CD26 gives up before reading anything, which is how the caller
// says the level has no planes. A port that walked the table anyway
// would index it at -4, so the four bytes BELOW sis_planetab are
// poked to point at a list that slides: without that the wild read
// lands on ROM which happens to do nothing and the vector passes on a
// port that never tested the index at all.
poke_ptr(m, PLANETAB - 4, PLANES + 0x40);
plane(m, PLANES + 0x40, 0x1000, 0, 16, -128, 127, 0, 0, 0);
plane(m, PLANES, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-none", REC, AT, 0xFFFFFFFF), 0, "1cd00-none answers 0");
calm(m, "1cd00-none", REC);
vectors += 2;

// ---------------- P1: both points far and on one side ----------------
//
// The plane is skipped entirely: $1CF32's `beq` goes to the next
// record, and the marker on this one ends the walk.
setup(m, REC, 0, 0, 100, 0, 0, 70, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-far", REC, AT, 0), 0, "1cd00-far answers 0");
calm(m, "1cd00-far", REC);
vectors += 2;

// ---------------- P2: the near point slides ----------------
//
// The published point is within the skin and the saved one is not, so
// the position goes back to the three saved longs and the velocity
// loses its component along the normal.
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-slide", REC, AT, 0), 0, "1cd00-slide answers 0");
state(m, "1cd00-slide", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));
vectors += 2;

// ---------------- P3: a crossing slides too ----------------
//
// Both points are far from the plane but on OPPOSITE sides, which is
// what $1CF2A's exclusive-or of the two distances tests. The record
// went through the plane this frame.
setup(m, REC, 0, 0, 100, 0, 0, -100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-cross", REC, AT, 0), 0, "1cd00-cross answers 0");
state(m, "1cd00-cross", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(-100));
vectors += 2;

// ---------------- P4: the saved point inside the skin reverses ------
//
// The velocity is NEGATED rather than projected, and support_state is
// 0, so the fall is not even measured.
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-rev", REC, AT, 0), 0, "1cd00-rev answers 0");
state(m, "1cd00-rev", REC, 0xFFFFF000, 0xFFFFE000, 0xFFF00000,
      savex(0), savey(0), saveg(10));
vectors += 2;

// ---------------- P5: the box, and that it takes both points --------
//
// Six signed bytes, each sign-extended to a word before the compare.
// A plane is considered when EITHER point is inside, so skipping one
// takes both being out: these put the z of both outside, once below
// the low bound and once above the high one.
planeb(m, PLANES, 0x1000, 0, 16, -128, 127, -128, 127, 101, 127, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-zlo", REC, AT, 0), 0, "1cd00-zlo answers 0");
calm(m, "1cd00-zlo", REC);

planeb(m, PLANES, 0x1000, 0, 16, -128, 127, -128, 127, -128, 9, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-zhi", REC, AT, 0), 0, "1cd00-zhi answers 0");
calm(m, "1cd00-zhi", REC);

// AND ONE POINT INSIDE IS ENOUGH. $1CE7A takes the arm when either
// flag is set, and the distances are computed from both points
// regardless, so the slide happens on a box only one of them met.
planeb(m, PLANES, 0x1000, 0, 16, -128, 127, -128, 127, -128, 50, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-oneside", REC, AT, 0), 0, "1cd00-oneside answers 0");
state(m, "1cd00-oneside", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));
vectors += 6;

// ---------------- P6: THE BOUNDS ARE INCLUSIVE ----------------
//
// $1CDF2's `bgt` and $1CDFE's `blt` admit a point sitting exactly on
// either bound, where `bge` and `ble` would not. Each of these leaves
// the published point as the only one inside and puts it ON a bound,
// so a port that excluded it would find both points out and skip.
planeb(m, PLANES, 0x1000, 0, 16, -128, 127, -128, 127, 10, 10, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-zlo-exact", REC, AT, 0), 0, "1cd00-zlo-exact answers 0");
state(m, "1cd00-zlo-exact", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));

planeb(m, PLANES, 0x1000, 0, 16, -128, 127, -128, 127, -128, 10, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-zhi-exact", REC, AT, 0), 0, "1cd00-zhi-exact answers 0");
state(m, "1cd00-zhi-exact", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));
vectors += 4;

// ---------------- P7: the list, and where it ends ----------------
//
// The first plane's box excludes both points, so the walk goes on to
// the second, which slides. The marker is on the SECOND plane: a port
// that stopped on the first would leave the record alone, and one
// that never stopped would run off the end of the table.
planeb(m, PLANES, 0x0000, 0, 16, -128, 127, -128, 127, 120, 127, 0, 0, 0);
plane(m, PLANES + 16, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-two", REC, AT, 0), 0, "1cd00-two answers 0");
state(m, "1cd00-two", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));

// AND A SLIDE DOES NOT END THE WALK. Both planes slide, so the second
// takes its component off the velocity the first left: $FE000 down
// seven is $1FC0, times sixteen and down eight is $1FC, and sixteen
// times that comes off again.
plane(m, PLANES, 0x0000, 0, 16, -128, 127, 0, 0, 0);
plane(m, PLANES + 16, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-slide2", REC, AT, 0), 0, "1cd00-slide2 answers 0");
state(m, "1cd00-slide2", REC, V0X, V0Y, SLID_Z - 0x1FC0,
      savex(0), savey(0), saveg(100));

// AND A REVERSE AFTER A SLIDE UNDOES THE SLIDE. $1CD32 copies the
// three velocity longs into the frame before the walk and $1CFBC
// negates THOSE, so the answer is the entry velocity reversed and not
// the slid one. The second plane's origin is what puts the saved
// point inside its skin where the first plane's did not.
plane(m, PLANES, 0x0000, 0, 16, -128, 127, 0, 0, 0);
plane(m, PLANES + 16, 0x1000, 0, 16, -128, 127, 0, 0, 96);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-revafter", REC, AT, 0), 0, "1cd00-revafter answers 0");
state(m, "1cd00-revafter", REC, 0xFFFFF000, 0xFFFFE000, 0xFFF00000,
      savex(0), savey(0), saveg(100));
vectors += 6;

// ---------------- P8: the marker is part of the value ----------------
//
// Two planes with the same effective x normal of $10, one carrying the
// marker and one capped by a plane that admits nothing. They have to
// slide by the same amount, which is what a port that skipped
// $1CDDC's subtraction gets wrong. The point is moved onto the x axis
// and the normal's other two components zeroed, so the x normal is the
// whole of the distance and of the slide.
plane(m, PLANES, 0x0010, 0, 0, -128, 127, 0, 0, 0);
cap(m, PLANES + 16);
setup(m, REC, 10, 0, 0, 100, 0, 0, V0Z, V0Y, 0x3000, 0);
want(hit(m, "1cd00-nx", REC, AT, 0), 0, "1cd00-nx answers 0");
// THE SLID VALUE, not merely a changed one: a reverse, a shift off by
// one and an added component all move the velocity, and only the
// value separates them. $100000 slides to $FE000 against a normal of
// sixteen whichever axis it is on, which is SLID_Z above.
state(m, "1cd00-nx", REC, SLID_Z, V0Y, 0x3000,
      savex(100), savey(0), saveg(0));
let nx_vx = h::rd32(m, REC);

plane(m, PLANES, 0x1010, 0, 0, -128, 127, 0, 0, 0);
setup(m, REC, 10, 0, 0, 100, 0, 0, V0Z, V0Y, 0x3000, 0);
want(hit(m, "1cd00-nxmark", REC, AT, 0), 0, "1cd00-nxmark answers 0");
want(h::rd32(m, REC), nx_vx, "1cd00-nxmark slides the same as 1cd00-nx");
vectors += 3;

// ---------------- P9: the y normal and the x box ----------------
//
// P8 showed the x normal carrying the distance; this does the same
// for y, and then checks that the x box bounds the x point. The y
// vector leaves x and z alone, which a port that crossed the normal's
// components would not.
//
// THE BOX VECTOR REUSES P8's STAGING EXACTLY, which slid on a wide
// box, and narrows the x bounds until both x points are outside. A
// box the points were already far from would have been skipped on the
// distance test instead and would have proved nothing about the box.
plane(m, PLANES, 0x0000, 0x0010, 0, -128, 127, 0, 0, 0);
setup(m, REC, 0, 10, 0, 0, 100, 0, V0X, V0Z, 0x3000, 0);
cap(m, PLANES + 16);
want(hit(m, "1cd00-ny", REC, AT, 0), 0, "1cd00-ny answers 0");
state(m, "1cd00-ny", REC, V0X, SLID_Z, 0x3000,
      savex(0), savey(100), saveg(0));

planeb(m, PLANES, 0x1010, 0, 0, -128, 9, -128, 127, -128, 127, 0, 0, 0);
setup(m, REC, 10, 0, 0, 100, 0, 0, V0Z, V0Y, 0x3000, 0);
want(hit(m, "1cd00-xbox", REC, AT, 0), 0, "1cd00-xbox answers 0");
state(m, "1cd00-xbox", REC, V0Z, V0Y, 0x3000,
      0x11111111, 0x22222222, 0x33333333);
vectors += 5;

// ---------------- P10: the fall, and when it kills ----------------
//
// support_state 2 and a drop of more than $100000 from +$2A to the
// current ground: the marble dies and the answer is 1. The record is
// at $400900, which is neither slot, so $15BD0 takes it.
plane(m, PLANES, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 2);
h::poke32(m, REC + 0x14, 0x00200000);
h::poke32(m, REC + 0x2A, 0x00000000);
want(hit(m, "1cd00-fall", REC, AT, 0), 1, "1cd00-fall answers 1");

// A DROP OF EXACTLY $100000 IS NOT ENOUGH. $1CF5A's `ble` takes the
// reverse at the threshold itself, so the test is strictly greater.
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 2);
h::poke32(m, REC + 0x14, 0x00100000);
h::poke32(m, REC + 0x2A, 0x00000000);
want(hit(m, "1cd00-fall-exact", REC, AT, 0), 0,
     "1cd00-fall-exact answers 0");
want(h::rd32(m, REC), 0xFFFFF000, "1cd00-fall-exact reverses instead");

// AND THE DROP IS MEASURED ABSOLUTELY. $1216A takes the magnitude, so
// a RISE of more than $100000 kills just as surely.
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 2);
h::poke32(m, REC + 0x14, 0x00000000);
h::poke32(m, REC + 0x2A, 0x00200000);
want(hit(m, "1cd00-rise", REC, AT, 0), 1, "1cd00-rise answers 1");

// A support_state OTHER THAN 2 NEVER MEASURES IT. The same long fall
// with a 1 in +$36 reverses.
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 1);
h::poke32(m, REC + 0x14, 0x00200000);
h::poke32(m, REC + 0x2A, 0x00000000);
want(hit(m, "1cd00-state1", REC, AT, 0), 0, "1cd00-state1 answers 0");
want(h::rd32(m, REC), 0xFFFFF000, "1cd00-state1 reverses");

// AND A SLIDE NEVER MEASURES IT EITHER, whatever the state and the
// drop: the fall is read only on the branch the near saved point
// takes.
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 2);
h::poke32(m, REC + 0x14, 0x00200000);
h::poke32(m, REC + 0x2A, 0x00000000);
want(hit(m, "1cd00-fallslide", REC, AT, 0), 0,
     "1cd00-fallslide answers 0");
want(h::rd32(m, REC + 8), SLID_Z, "1cd00-fallslide slides");
vectors += 8;

// ---------------- P11: a player slot takes the other arm ----------
//
// $1CF76 and $1CF82 compare the pointer against sis_slots[0] and
// sis_slots[1]; a match sets the countdown byte at +$57 to 100 and
// calls $25BAE with a 4 instead of reaching $15BD0. The countdown is
// the witness: nothing else in this routine writes +$57.
setup(m, SLOT0, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 2);
h::poke32(m, SLOT0 + 0x14, 0x00200000);
h::poke32(m, SLOT0 + 0x2A, 0x00000000);
h::poke8(m, SLOT0 + 0x57, 0);
want(hit(m, "1cd00-slot", SLOT0, AT, 0), 1, "1cd00-slot answers 1");
want(m.read(0, SLOT0 + 0x57), 100, "1cd00-slot sets the countdown");

// AND THE RECORD AT $400900 DOES NOT. The same fall through the other
// arm leaves +$57 alone, which is what makes the vector above a test
// of the comparison rather than of the fall.
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 2);
h::poke32(m, REC + 0x14, 0x00200000);
h::poke32(m, REC + 0x2A, 0x00000000);
h::poke8(m, REC + 0x57, 0);
want(hit(m, "1cd00-notslot", REC, AT, 0), 1, "1cd00-notslot answers 1");
want(m.read(0, REC + 0x57), 0, "1cd00-notslot leaves the countdown");
vectors += 4;

// ---------------- P12: the table's index ----------------
//
// $1CDBC sign-extends the byte and scales it by four, so an index of
// 1 reads the table's second pointer. The second entry is poked to
// reach a plane of our own at sis_planes + $20 and the two lists do
// different things, which a port that scaled by two or by sixteen
// gets wrong.
planeb(m, PLANES, 0x1000, 0, 16, -128, 127, -128, 127, 120, 127, 0, 0, 0);
plane(m, PLANES + 0x20, 0x1000, 0, 16, -128, 127, 0, 0, 0);
poke_ptr(m, PLANETAB + 4, PLANES + 0x20);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-idx0", REC, AT, 0), 0, "1cd00-idx0 answers 0");
calm(m, "1cd00-idx0", REC);

setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-idx1", REC, AT, 1), 0, "1cd00-idx1 answers 0");
state(m, "1cd00-idx1", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));
vectors += 4;

// ---------------- P13: the four boundaries ----------------
//
// Each of these sits a value exactly on a threshold the routine tests,
// where a port that moved the comparison by one is otherwise invisible.

// THE INDEX IS A BYTE. $1CD1E reads $(0x13,A6), the last byte of the
// long the caller pushed, so a long of 255 is an index of -1 and the
// routine gives up. A port that tested the long would index the table
// at 1,020 and read whatever is a kilobyte past it.
plane(m, PLANES, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-idxbyte", REC, AT, 0xFF), 0, "1cd00-idxbyte answers 0");
calm(m, "1cd00-idxbyte", REC);

// $800 ITSELF IS NOT THE MARKER. $1CDD4's `bgt` needs the first word
// strictly above it, so a plane carrying exactly $800 is an ordinary
// plane with a large x normal and the walk goes on past it. The box
// here admits nothing, so the only visible consequence is whether the
// SECOND plane runs at all: a port with `bge` would read $800 as a
// marker, stop, and leave the record alone.
planeb(m, PLANES, 0x0800, 0, 0, 127, -128, 127, -128, 127, -128, 0, 0, 0);
plane(m, PLANES + 16, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-nx800", REC, AT, 0), 0, "1cd00-nx800 answers 0");
state(m, "1cd00-nx800", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));

// $400 ITSELF IS FAR. $1CF36's `blt` sends a distance of exactly $400
// down the slide, so the skin is the values BELOW it: the published
// point is near and the saved one is exactly on the threshold, which
// slides. A port with a strict test would reverse here.
plane(m, PLANES, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 64, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-skin", REC, AT, 0), 0, "1cd00-skin answers 0");
state(m, "1cd00-skin", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(64));

// THE SHIFTED VELOCITY IS TRUNCATED TO A WORD before the product.
// $1D000 shifts the long down seven and `muls.w` then takes its low
// word, so a component of $1000000 contributes NOTHING: $20000 has a
// zero low word. The position still moves, which is what separates
// this from a plane that was skipped.
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, 0x1000000, 0);
want(hit(m, "1cd00-wide", REC, AT, 0), 0, "1cd00-wide answers 0");
state(m, "1cd00-wide", REC, V0X, V0Y, 0x1000000,
      savex(0), savey(0), saveg(100));
vectors += 8;

// ---------------- P14: the other four bounds ----------------
//
// P6 put the published point on a z bound; the box is six separate
// comparisons and these put it on each of the other four. Every one
// leaves the saved point outside, so a port that excluded the bound
// finds both points out and skips where the ROM slides.
planeb(m, PLANES, 0x1010, 0, 0, 10, 10, -128, 127, -128, 127, 0, 0, 0);
setup(m, REC, 10, 0, 0, 100, 0, 0, V0Z, V0Y, 0x3000, 0);
want(hit(m, "1cd00-xlo-exact", REC, AT, 0), 0, "1cd00-xlo-exact answers 0");
state(m, "1cd00-xlo-exact", REC, SLID_Z, V0Y, 0x3000,
      savex(100), savey(0), saveg(0));

planeb(m, PLANES, 0x1010, 0, 0, -128, 10, -128, 127, -128, 127, 0, 0, 0);
setup(m, REC, 10, 0, 0, 100, 0, 0, V0Z, V0Y, 0x3000, 0);
want(hit(m, "1cd00-xhi-exact", REC, AT, 0), 0, "1cd00-xhi-exact answers 0");
state(m, "1cd00-xhi-exact", REC, SLID_Z, V0Y, 0x3000,
      savex(100), savey(0), saveg(0));

planeb(m, PLANES, 0x1000, 0x0010, 0, -128, 127, 10, 10, -128, 127, 0, 0, 0);
setup(m, REC, 0, 10, 0, 0, 100, 0, V0X, V0Z, 0x3000, 0);
want(hit(m, "1cd00-ylo-exact", REC, AT, 0), 0, "1cd00-ylo-exact answers 0");
state(m, "1cd00-ylo-exact", REC, V0X, SLID_Z, 0x3000,
      savex(0), savey(100), saveg(0));

planeb(m, PLANES, 0x1000, 0x0010, 0, -128, 127, -128, 10, -128, 127, 0, 0, 0);
setup(m, REC, 0, 10, 0, 0, 100, 0, V0X, V0Z, 0x3000, 0);
want(hit(m, "1cd00-yhi-exact", REC, AT, 0), 0, "1cd00-yhi-exact answers 0");
state(m, "1cd00-yhi-exact", REC, V0X, SLID_Z, 0x3000,
      savex(0), savey(100), saveg(0));
vectors += 8;

// ---------------- P15: the SAVED point alone is enough ----------
//
// The mirror of the oneside vector: there the published point was the
// one inside, here it is the saved one. The two flags are computed
// from different points and a port that gave in_b the published
// point's coordinates would skip this plane, which is invisible while
// every vector has the published point inside too.
planeb(m, PLANES, 0x1000, 0, 16, -128, 127, -128, 127, 90, 127, 0, 0, 0);
setup(m, REC, 0, 0, 10, 0, 0, 100, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-otherside", REC, AT, 0), 0, "1cd00-otherside answers 0");
state(m, "1cd00-otherside", REC, V0X, V0Y, SLID_Z,
      savex(0), savey(0), saveg(100));
vectors += 2;

// ---------------- P16: both distances exactly at the skin --------
//
// $1CF1E and $1CF26 each need their distance BELOW $400 to fall
// through to the outcome, so a pair sitting exactly on it with one
// sign is skipped. The earlier skin vector had the published point
// near, which leaves this comparison's own boundary untested: a port
// that wrote `<=` there agrees with the ROM on every vector where
// either distance is near anyway.
plane(m, PLANES, 0x1000, 0, 16, -128, 127, 0, 0, 0);
setup(m, REC, 0, 0, 64, 0, 0, 64, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-skinboth", REC, AT, 0), 0, "1cd00-skinboth answers 0");
calm(m, "1cd00-skinboth", REC);
vectors += 2;

// ---------------- P17: the origin decides a skip ----------------
//
// The published point's distance is read only by the test that skips
// the plane, so an origin dropped from it is invisible unless the
// skip is what changes. Here the origin makes both distances far and
// negative, which skips; without it the published point is near, the
// plane is considered, and the saved point's distance slides.
plane(m, PLANES, 0x1000, 0, 16, -128, 127, 0, 0, 100);
setup(m, REC, 0, 0, 10, 0, 0, -64, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-oz", REC, AT, 0), 0, "1cd00-oz answers 0");
calm(m, "1cd00-oz", REC);
vectors += 2;

// ---------------- P18: a slide feeds the next plane, per axis ----
//
// The slide2 vector above showed the second plane reading the z
// component the first left. The three components are three separate
// reads and these do the same for x and y: a port that took any one
// of them from the frame copy agrees with the ROM until two planes
// slide along that axis in one call.
plane(m, PLANES, 0x0000, 0, 0, -128, 127, 0, 0, 0);
m.poke(0, PLANES + 1, 0x10);
plane(m, PLANES + 16, 0x1010, 0, 0, -128, 127, 0, 0, 0);
setup(m, REC, 10, 0, 0, 100, 0, 0, V0Z, V0Y, 0x3000, 0);
want(hit(m, "1cd00-slide2x", REC, AT, 0), 0, "1cd00-slide2x answers 0");
state(m, "1cd00-slide2x", REC, SLID_Z - 0x1FC0, V0Y, 0x3000,
      savex(100), savey(0), saveg(0));

plane(m, PLANES, 0x0000, 0x0010, 0, -128, 127, 0, 0, 0);
plane(m, PLANES + 16, 0x1000, 0x0010, 0, -128, 127, 0, 0, 0);
setup(m, REC, 0, 10, 0, 0, 100, 0, V0X, V0Z, 0x3000, 0);
want(hit(m, "1cd00-slide2y", REC, AT, 0), 0, "1cd00-slide2y answers 0");
state(m, "1cd00-slide2y", REC, V0X, SLID_Z - 0x1FC0, 0x3000,
      savex(0), savey(100), saveg(0));
vectors += 4;

// ---------------- P19: a reverse ENDS the walk ----------------
//
// $1CFBC returns, so a second plane in the list never runs. The
// earlier reverse vectors are one-plane lists, where returning and
// falling out of the loop look the same; this puts a plane behind the
// reverse that would slide if it were reached. Its origin is what
// makes it slide on points the first plane reversed on.
plane(m, PLANES, 0x0000, 0, 16, -128, 127, 0, 0, 0);
plane(m, PLANES + 16, 0x1000, 0, 16, -128, 127, 0, 0, 90);
setup(m, REC, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 0);
want(hit(m, "1cd00-revstops", REC, AT, 0), 0, "1cd00-revstops answers 0");
state(m, "1cd00-revstops", REC, 0xFFFFF000, 0xFFFFE000, 0xFFF00000,
      savex(0), savey(0), saveg(10));
vectors += 2;

// ---------------- P21: a reverse after a slide, per axis --------
//
// The revafter vector above showed the reverse using the ENTRY z
// component after a slide had moved it. The three are three separate
// reads of the frame copy and these do the same for x and y: a port
// that negated the current value of either agrees with the ROM until
// that axis both slides and reverses in one call. The second plane's
// origin is what turns a slide into a reverse on the same two points.
plane(m, PLANES, 0x0010, 0, 0, -128, 127, 0, 0, 0);
plane(m, PLANES + 16, 0x1010, 0, 0, -128, 127, 96, 0, 0);
setup(m, REC, 10, 0, 0, 100, 0, 0, V0Z, V0Y, 0x3000, 0);
want(hit(m, "1cd00-revafterx", REC, AT, 0), 0, "1cd00-revafterx answers 0");
state(m, "1cd00-revafterx", REC, 0xFFF00000, 0xFFFFE000, 0xFFFFD000,
      savex(100), savey(0), saveg(0));

plane(m, PLANES, 0x0000, 0x0010, 0, -128, 127, 0, 0, 0);
plane(m, PLANES + 16, 0x1000, 0x0010, 0, -128, 127, 0, 96, 0);
setup(m, REC, 0, 10, 0, 0, 100, 0, V0X, V0Z, 0x3000, 0);
want(hit(m, "1cd00-revaftery", REC, AT, 0), 0, "1cd00-revaftery answers 0");
state(m, "1cd00-revaftery", REC, 0xFFFFF000, 0xFFF00000, 0xFFFFD000,
      savex(0), savey(100), saveg(0));
vectors += 4;

// ---------------- P20: the SECOND slot takes the arm too --------
//
// $1CF82 is a second comparison and a port that kept only the first
// sends player two down the despawn path. sis_slots[1] is $4000FA,
// the base plus the $E2 stride.
setup(m, 0x4000FA, 0, 0, 100, 0, 0, 10, V0X, V0Y, V0Z, 2);
h::poke32(m, 0x4000FA + 0x14, 0x00200000);
h::poke32(m, 0x4000FA + 0x2A, 0x00000000);
h::poke8(m, 0x4000FA + 0x57, 0);
want(hit(m, "1cd00-slot1", 0x4000FA, AT, 0), 1, "1cd00-slot1 answers 1");
want(m.read(0, 0x4000FA + 0x57), 100, "1cd00-slot1 sets the countdown");
vectors += 2;

print("1cd00 ok: " + vectors + " vectors, the three outcomes, the box, " +
      "the list walk, the fall and both kill arms");
