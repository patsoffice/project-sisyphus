// oracle_effects.rhai - the snapshot-call oracle: does our routine
// leave the machine in the state Atari's does, from the same input?
//
//   phosphor-script run tests/phosphor/oracle_effects.rhai \
//     --machine marblemadness <roms>
//
// IT ANSWERS TWO QUESTIONS ab_sub CANNOT, and it does not replace it.
//
// FIRST, THE RETIRED ROWS. Six carry `abtest: false` because ab_sub
// pairs two machines by call index, our cycles put their timelines
// apart, and the entry state a physics routine is handed is itself a
// moving quantity. Each kept a host differential and lost its BOARD
// oracle. Four are back here.
//
// SECOND, THE UNDECLARED WRITE. ab_sub compares only the regions a row
// NAMED - $1706C's names the velocity pair and nothing else - so a
// routine writing a byte nobody declared passes it. This compares
// EVERY write below the stack floor, which is the same gap image-diff
// work keeps meeting from the other side.
//
// WHAT ab_sub STILL HAS THAT THIS DOES NOT: it runs on the SUBSTITUTED
// image, so it proves the call site is patched and the redirect works,
// and it compares the return value. This runs on the unpatched stock
// set. Keep both.
//
// BOTH ROUTINES LIVE IN ONE MACHINE, which is what makes that possible.
// build/romset-stock carries the ROM3 chips in the empty sockets with
// NO call site patched, so Atari's entry and our port are both
// addressable and neither has displaced the other. Each probe snapshots
// at the ROM's own call, runs Atari's routine, rewinds to that same
// snapshot, plants a call to ours, and compares. The two runs see
// byte-identical input BY CONSTRUCTION rather than by happening to be
// at the same frame, so there is no drift left to retire for.
//
// THE COMPARISON IS THE WRITE TRACE, not a before-and-after diff, and
// that is deliberate twice over. A diff cannot see a write that stores
// the value already present, and $160F6's dominant behaviour is
// IDEMPOTENT CLEARS - the design doc records 24 consecutive calls
// reporting "nothing changed" while a watch saw the writes. The trace
// sees them, and comparing the two runs' write SETS is a witness and a
// comparison in one.
//
// WHY NOT compare(): it is bound and it works, but it requires the
// chunk map and every snapshot to be the same byte length, and
// Pokey.resampler's length VARIES WITH CYCLES CONSUMED - 426 bytes at
// the call and 422 after the routine, measured. The two sides of this
// loop consume different cycles BY DEFINITION, so the check can never
// pass, and capture_audio() does not drain it.
// project-sisyphus-ase1 has it.
//
// TEETH, VERIFIED RATHER THAN ASSUMED, and re-verified after the
// comparison changed: $13ADE's reseed constant moved from $30 to $31
// reports six bytes differing on the one probe that takes that arm -
// `$40006f: rom=47 our=48` and five downstream cells each off by one,
// because the count feeds the sine-table angle. Earlier, with $160F6's
// `support_state = 0` changed to 3, 12 of 12 probes disagreed.
// Three earlier breaks came back GREEN and each was a lesson: two sat on
// arms attract never takes, and the third looked green only because
// `make build/rom3.elf` had rebuilt the ELF while the machine still ran
// the OLD chips. THE ROM SET IS WHAT EXECUTES - rebuild
// build/romset-stock/marble.zip, not just the ELF.

const SET = "build/romset-stock";
const ELF = "build/rom3.elf";

// A scratch stack for the planted call, in RAM THE GAME DOES NOT HAVE.
// $500000-$5007FF is the machine's "Debug scratch RAM", two kilobytes
// outside every region the program addresses. The sentinel is a ROM
// address the routine cannot reach by itself, which is what makes
// "stopped at the sentinel" mean "returned".
//
// $500780 leaves 128 bytes above for arguments, which go in at
// CALL_SP + 4, and 1920 below for the chain.
//
// IT USED TO LIVE AT $401C00, INSIDE THE GAME'S OWN RAM, and that is a
// bug this file cannot fix from here. The planted stack grows down, so
// a chain deeper than the gap to STACK_LO ($401B00) pushed registers
// into record data and the oracle compared them as effects. $158CC
// spent the gap: its chain reaches sis_177f8, whose entry pushes at
// $401AFC, FOUR BYTES under the floor, on each of the sight scan's
// three rows. Six word writes of zero reported as `rom=- our=0` on 23
// probes, and they were our own stack.
//
// ONLY THE PLANTED SIDE COULD FALL THROUGH. The ROM side runs its
// routine in situ on the game's stack, up around $401D0C; this is the
// planted side's alone. So a port whose chain nests deeper than
// Atari's crosses a floor Atari's never approaches, and nothing about
// the resulting divergence looks like a stack: it looks like a record
// field, in a record the routine legitimately walks.
//
// AND THERE WAS NOWHERE IN THE GAME'S MAP TO PUT IT. $401F00, the top
// of SIS_WORK_FREE, was tried and crashed $28232 with an address
// error: the game's A7 of $401DE2 and A6 of $401E5C mean its live
// frames sit AT and ABOVE those, so that start wrote through them and
// a planted routine read a clobbered pointer. The corridor was bounded
// on both sides and 296 bytes wide:
//
//   $401B00  STACK_LO. Below it a push is compared as an effect.
//   $401C28  SIS_HEIGHTGRID, which $1CC62 reads for a record's
//            ground. A stack through it makes every ground wrong.
//   $401C96  the game's own stack at its deepest observed spill
//            ($286EE, from $401D0C), rising to $401DE2 in ordinary
//            running.
//
// $401C00 was not a choice but the only start clearing the height grid
// above while leaving anything below, and Atari's own game spends up
// to 874 bytes of stack. 1920 is the headroom that ends the question.
//
// STACK_LO STILL HAS TO EXCLUDE THE BAND ABOVE $401B00. This moves the
// planted side only; the ROM side still spills into $401C96 on the
// game's real stack. See the note there.
//
// comparable() needs no clause for $500000: it is outside all four
// whitelisted ranges and so is excluded by construction. Writes there
// also carry the region name "Debug scratch RAM", if a filter ever
// wants to be name-based rather than address-based.
const CALL_SP = 0x500780;
const SENTINEL = 0x3FFFFE;

// THE STACK IS A WINDOW, NOT A FLOOR, AND THAT DISTINCTION COST A BUG.
// Each run's own frame is not comparable: Atari's call sits near
// $401BD0 and the planted one at $401C00 by construction, so the frames
// cannot coincide and their spills are not an effect of the routine.
// Everything the routines are FOR - the slot records from $400018, the
// drive array at $400A9C, the display block - is below that.
//
// IT WAS WRITTEN AS "BELOW $401B00", WHICH ALSO DISCARDED THE SCREEN.
// Video RAM is at $A03000 and the sprite cells at $B002C2, both far
// above that line, so every write a routine made to the DISPLAY fell
// outside the comparison - the one place a rendering bug can actually
// show. $28232 passed this oracle on 40 probes while putting 1680 wrong
// pixels on the attract screen, and an image diff is what caught it. A
// gate that cannot see the screen cannot see a graphics regression,
// however many probes it runs.
//
// THE UPPER RAM BAND STAYS EXCLUDED, AND NOT OUT OF CAUTION. The first
// attempt made this a narrow window, $401B00 to $401C80, on the theory
// that only the planted frame near CALL_SP was incomparable. $28232
// then reported 240 bytes differing at $401DC8 upwards, every one of
// them "rom wrote, we did not" - which is Atari's OWN stack during
// attract, living above the planted call rather than below it. The
// ROM's routine runs on the game's stack wherever that happens to be,
// so the whole band above the floor has to go; only the video and
// sprite ranges are safe to add, being nowhere near either stack.
// THE DISPLAY IS BOUNDED RANGES, NOT "EVERYTHING HIGH". The second
// attempt said `addr >= 0xA00000`, which also swept in the hardware at
// the top of the bus: $1B5C2 then reported $FE0000 as a difference, an
// I/O register the ROM's call touches and a planted call has no reason
// to. Writing I/O has side effects that are an artefact of HOW the
// routine was reached, not an effect of the routine.
//
// THE RANGES COME FROM THE BOARD'S OWN REGION TABLE rather than from
// what our sources happen to name - phosphor-emulator's
// machines/src/atari_system1.rs, which maps exactly five RAM regions:
//
//   $A00000 +$2000  Playfield
//   $A02000 +$1000  Mob      - the motion objects, ie the SPRITES
//   $A03000 +$1000  Alpha    - the text layer the coin message is on
//   $B00000 + $800  Palette
//   $900000 +$100000 CartRam - cartridge external RAM
//
// THE THREE $A0 REGIONS ARE CONTIGUOUS, so one span covers them and
// ends where the map ends: reading $A04000 and $B00800 on the live
// machine returns unmapped, which is what fixes both ceilings.
//
// MOB IS WHY THIS IS WORTH SPELLING OUT. src/board.c calls $A02000
// B_SCR_PAGE and $A02180 B_SCR_LIST, as though they were scroll state;
// the board says $A02000 is the motion-object list. Had the ranges been
// built from our own names, the sprites would have been left out of the
// comparison by believing a porter-invented label.
// $401C28 IS NOT SAFE TO COMPARE, AND IT WAS TRIED. $1CABA's output
// block lives there - boardrespawn.c's `.outb`, which $1CC62 reads to
// produce the ground a record is placed at - so a window for it was
// added here to give the height walker a row at all; without one it
// reported 1796 calls that "wrote nothing".
//
// THE GAME'S STACK REACHES INTO IT. A $286EE probe spilled from
// $401D0C down to $401C96 on an ordinary call chain, and both sides of
// a comparison run on that stack, so two runs' differing spills read
// as a divergence. There is no fixed window that separates the block
// from the stack, and a gate that cries wolf is worse than one that is
// quiet: the band above $401B00 stays excluded whole.
const STACK_LO = 0x401B00;
const PLAY_LO = 0xA00000;
const PLAY_HI = 0xA04000;
const PAL_LO = 0xB00000;
const PAL_HI = 0xB00800;
const CART_LO = 0x900000;
const CART_HI = 0xA00000;

// True for an address whose writes are an EFFECT of the routine rather
// than an artefact of how it was called: the game's RAM below both
// stacks, the display the routine is ultimately FOR, and the cartridge
// RAM. CartRam is in because it is plain backed RAM - a stray write
// there is an effect like any other - and because including a region
// nothing writes costs nothing, while leaving one out is exactly how
// the screen went unwatched.
//
// `also` IS A ROW'S OWN ADDITION TO THAT SET, and it exists for exactly
// one shape of routine: one whose whole output is above the floor. The
// band above $401B00 is excluded because the GAME's stack reaches into
// it, and that is a statement about the game, not about a window. A
// routine that takes no deep chain never spills there inside its own
// call, so for such a row the only writer of its output block is the
// routine. $1CABA is the case; see its row.
//
// IT IS NOT A GENERAL ESCAPE HATCH. A row that adds a range which its
// own callees' frames can reach gets the false divergences the floor
// was put there to stop, and they will look like record fields. Adding
// one means arguing that nothing in the window pushes there, and the
// teeth test for the row is what settles it.
// THE SLAPSTIC WINDOW IS NOT STATE, and no routine's writes into it
// are an effect. $080000-$087FFF is banked ROM: a write there is a
// command to the PAL, which decodes the ADDRESS and discards the data,
// and reading it back gives whatever bank is mapped rather than what
// was written. That is true of Atari's code as much as ours - $2FF40's
// own `move.w (A1),(A2)` stores nothing on real hardware.
//
// IT TOOK PORTING $2FF40 TO NOTICE. The window sits below STACK_LO, so
// the first clause of comparable() accepted it and the two sides agreed
// only because both were performing the same store. Our selectors are
// proven alternate-select FRAGMENTS ending in `cmpm.b (a0)+,(a1)+`,
// which READS the select address where Atari writes it - the chip
// cannot tell, A1 being in no matcher - and $1AD54 promptly reported 22
// findings, every one of them a byte at $87A4A through $87A4F.
//
// NOTHING IS LOST BY EXCLUDING IT. What a window access MEANS is which
// bank it selects, and that is checked where it can be: diff_2ff28's J5
// pins the access sequence per argument, J6 pins each fragment's select
// address, and `disasm slapstic-trace` compares the resulting bank
// sequence across the whole image - 44 changes, identical to stock.
const WINDOW_LO = 0x080000;
const WINDOW_HI = 0x088000;

// THE ANIMATION SEQUENCES, AT TWO ADDRESSES. Atari's thirteen runs of
// frame pointers live at $20C18-$20EA3; ours are the same values in
// src/romdata.c, so a record's +$58 and +$5C hold a different number in
// each image while naming the same object.
//
// THE MAP NAMES EVERY CELL THIS FILE REACHES. A range spelled $4018AC
// says nothing about which record that is; build/memmap.rhai is the
// CELLS table's own face.
//
// IT IS IMPORTED HERE AND NOT FURTHER DOWN because rhai runs the top
// level in order and a fn called from a `const` below sees only the
// imports already made: with this at the foot of the preamble, the
// SEQ_ROM_ADDRS initializer failed with "Module not found: mm".
import "../../build/memmap" as mm;

// THIS ORACLE RUNS ON THE STOCK SET, so the state a probe captures
// holds Atari's address. A row that declares `seqptr` has those fields
// translated to ours before our run and back again before the compare:
// without it $15148 reports forty findings, every one of them the two
// pointers and the velocity the reset arm clears when the comparison at
// $151C6 stops matching.
// AND THE ADDRESSES AND LENGTHS COME FROM THE MAP. SEQ_SYMS below names
// the cells; a row that also spelled $20C18 and 48 beside each name was
// keeping three lists in step by hand, and the map already holds two of
// them. Verified before the lists were deleted: all 32 agreed with
// mm::at() and mm::len() exactly.
//
// A CURSOR IS WHY THE LENGTH MATTERS. $13068 advances a field through a
// list one entry at a time, so it holds start+4k rather than a start,
// and a translation that only matched starts left three bytes of every
// $1493C probe differing while fixing +$5C beside it.
fn seq_rom_addrs() {
    let out = [];
    for s in global::SEQ_SYMS { out.push(mm::at()[s]); }
    out
}

fn seq_lens() {
    let out = [];
    for s in global::SEQ_SYMS { out.push(mm::len()[s]); }
    out
}

// THE FOUR ACTOR RECORDS, for a row that sweeps them instead of being
// handed one: sis_actorrec is $401302 and 384 bytes, four records of
// $60. A sweeper takes no arguments, so `seqptr` has no base to work
// from and the row names these instead.
fn actor_recs() {
    let out = [];
    for i in 0..4 { out.push(mm::at().sis_actorrec + i * 0x60); }
    out
}
const SEQ_ACTORRECS = actor_recs();

// THE THIRTY-SIX ENEMY RECORDS. sis_enemyrec is 576 bytes of $10 each,
// and $1844A sweeps them: the probe that found this wrote records 0 and
// 8, which is why the row names all of them rather than the first.
fn enemy_recs() {
    let out = [];
    for i in 0..36 { out.push(mm::at().sis_enemyrec + i * 0x10); }
    out
}

// EVERY CARRIED FRAME LIST AND FRAME CELL, in address order. A record
// field that holds one of these holds OUR address on our leg and
// Atari's on the stock one, and the oracle compares state byte for
// byte, so each has to be translatable or the row reports a
// relocation as a divergence.
//
// THE WHOLE CLASS AND NOT THE ROWS' OWN NEEDS. Adding them one row at
// a time cost six gate runs in a row tonight, each one finding the
// next field that happened to hold a list: $1912C and $1953E on the
// mini cursor, $285B0 and $1365C on the award frame, $1844A on the
// enemy sequence, then three more on script_5A. tools/memmap.py's
// check_seq_lists fails when this list and the map's carried cells
// disagree, so a cell carried later cannot quietly stay out of it.
const SEQ_SYMS = [
    "sis_drawreq_16658",
    "sis_drawreq_1668c",
    "sis_animempty",
    "sis_anim_rest",
    "sis_anim_x_pos",
    "sis_anim_y_pos",
    "sis_anim_y_neg",
    "sis_anim_x_neg",
    "sis_anim_mode1",
    "sis_anim_mode2",
    "sis_anim_mode6",
    "sis_anim_m4_x_pos",
    "sis_anim_m4_y_pos",
    "sis_anim_m4_y_neg",
    "sis_anim_m4_x_neg",
    "sis_anim_mode5",
    "sis_anim_caught",
    "sis_anim_long",
    "sis_anim_short",
    "sis_anim_break",
    "sis_anim_mode9",
    "sis_frames_21082",
    "sis_anim_210ca",
    "sis_anim_2111e",
    "sis_frames_21126",
    "sis_drawreq_21156",
    "sis_drawreq_21192",
    "sis_driveanim1",
    "sis_driveanim2",
    "sis_driveanim3",
    "sis_frames_212ce",
    "sis_anim_212fe",
    "sis_enemy_seq",
    "sis_frames_2137a",
    "sis_frames_215d2",
    "sis_anim_aux",
    "sis_anim_mode8",
    "sis_mini_face8_still",
    "sis_mini_face8_right",
    "sis_mini_face8_down",
    "sis_mini_face8_left",
    "sis_mini_face8_up",
    "sis_mini_anim8",
    "sis_frames_21a6a",
    "sis_mini_face9_right",
    "sis_mini_face9_left",
    "sis_mini_face9_down",
    "sis_mini_face9_up",
    "sis_frames_21eda",
    "sis_anim_21ef2",
    "sis_mini_anim9",
    "sis_mini_face9_still",
    "sis_mini_face7",
    "sis_squash_anim7",
    "sis_mini_anim7",
    "sis_frames_21f92",
    "sis_frames_21fb6",
    "sis_anim_21fc2",
    "sis_anim_21fe6",
    "sis_frames_2200a",
    "sis_anim_22016",
    "sis_frames_22022",
    "sis_frames_22046",
    "sis_anim_22052",
    "sis_anim_22076",
    "sis_frames_2209a",
    "sis_anim_220a6",
    "sis_frames_220b2",
    "sis_frames_220fa",
    "sis_frames_22106",
    "sis_frames_2212a",
    "sis_frames_22136",
    "sis_anim_2222e",
    "sis_anim_22266",
    "sis_anim_2227a",
    "sis_frames_222da",
    "sis_anim_22346",
    "sis_frames_22386",
    "sis_birdframes",
    "sis_birdanim",
    "sis_birdflap",
    "sis_birdburst",
    "sis_bird_catch_anim",
    "sis_drawreq_24e2a",
];

const SEQ_ROM_ADDRS = seq_rom_addrs();
const SEQ_LENS = seq_lens();

// OUR ADDRESS FOR EACH OF ATARI'S, resolved from the ELF. A symbol the
// link dropped throws rather than being skipped: a missing one would
// leave that sequence untranslated and report it as a divergence.
fn seq_ours(m) {
    let out = [];
    for s in global::SEQ_SYMS { out.push(m.address(0, s)); }
    out
}

// Atari's value in a record field becomes ours, so our routine's own
// compare against sis_anim_rest sees what the ROM's saw.
// WHICH RECORDS A ROW'S SEQUENCE POINTERS LIVE IN. A row handed one
// record translates that record; a sweeper names its own.
fn seq_bases(r, args) {
    if r.seqrecs != () { return r.seqrecs; }
    [args[0]]
}

// ONE POINTER, FROM EITHER SIDE'S RUNS TO THE OTHER'S. The offset
// within the run is carried, which is what makes a cursor translate.
// A value in none of the runs is returned unchanged.
fn seq_xlate(v, from, to) {
    let i = 0;
    while i < from.len() {
        if v >= from[i] && v < from[i] + global::SEQ_LENS[i] {
            return to[i] + (v - from[i]);
        }
        i += 1;
    }
    v
}

fn seq_in(m, rec, offs, ours) {
    for off in offs {
        let at = rec + off;
        let v = rd(m, at, 4);
        let t = seq_xlate(v, global::SEQ_ROM_ADDRS, ours);
        if t != v { m.write_bytes(0, at, belong(t)); }
    }
}

// And back, in the state our run left: a field we wrote holds our
// address, which has to read as Atari's for the byte compare.
fn seq_out(st, rec, offs, ours) {
    for off in offs {
        let at = rec + off;
        let v = 0;
        let i = 0;
        let whole = true;
        while i < 4 {
            let k = "$" + (at + i).to_hex();
            if !st.contains(k) { whole = false; break; }
            v = (v << 8) | st[k];
            i += 1;
        }
        if !whole { continue; }
        let t = seq_xlate(v, ours, global::SEQ_ROM_ADDRS);
        if t != v {
            let b = belong(t);
            i = 0;
            while i < 4 {
                st["$" + (at + i).to_hex()] = b[i];
                i += 1;
            }
        }
    }
    st
}

// A CELL WHOSE VALUE IS A POINTER INTO OUR IMAGE CANNOT BE COMPARED.
// The planted leg is Atari's code and stores Atari's address; ours
// stores our array's, so the cell disagrees in exactly the way carrying
// the table was meant to produce. That is not a divergence and no
// window can be chosen to avoid it: the only question is whether the
// row compares the cell at all.
//
// `except` IS A ROW'S OWN SUBTRACTION, the counterpart `also` never
// had. project-sisyphus-az3t records what its absence cost: $1365C's
// row stops at 20 probes instead of 40 "to stay green" and loses the
// level 3 arm, because three drive records differ at +$37 where the ROM
// holds $0001D772 and ours $000380FE. $13966's row hit the same thing
// at $400764, the enemy delay cursor, which is a pointer into
// sis_enemy_delaypick: Atari's $243CE against our array's address.
//
// IT SUBTRACTS BYTES, NOT WRITES, because a `move.l` to a cursor is one
// write covering four bytes and a row has to be able to keep the three
// that agree. comparable() still decides the write; this decides each
// byte of it.
//
// WHAT IT COSTS: a real divergence in an excepted cell goes unseen by
// this row. The cursor's correctness is covered by what it PRODUCES
// instead - the delays $1844A reloads through it, which that row and
// tests/phosphor/diff_1844a.rhai both compare - so excepting the
// pointer is not excepting the behavior.
// THE NINE MINI RECORDS. sis_minirec is 360 bytes of $28 each, and
// $1912C sweeps them rather than being handed one, so the row names
// their bases the way SEQ_ACTORRECS does.
fn mini_recs() {
    let out = [];
    for i in 0..9 { out.push(mm::at().sis_minirec + i * 0x28); }
    out
}

fn excluded(addr, except) {
    for rng in except {
        if addr >= rng[0] && addr < rng[1] { return true; }
    }
    false
}

fn comparable(addr, also) {
    if addr >= global::WINDOW_LO && addr < global::WINDOW_HI {
        return false;
    }
    if addr < global::STACK_LO ||
       (addr >= global::CART_LO && addr < global::CART_HI) ||
       (addr >= global::PLAY_LO && addr < global::PLAY_HI) ||
       (addr >= global::PAL_LO && addr < global::PAL_HI) {
        return true;
    }
    for rng in also {
        if addr >= rng[0] && addr < rng[1] { return true; }
    }
    false
}

// THE VBLANK HANDLER'S OWN WRITES ARE NOT THE ROUTINE'S. $10116 bumps
// $400016 and $400014 on every interrupt, and a window that crosses one
// picks them up on the ROM side while the planted call - which runs with
// interrupts masked - does not. Filtering by the WRITING PC rather than
// by address is what keeps a real write to those cells visible.
const IRQ_LO = 0x10116;
const IRQ_HI = 0x10146;

// A ROUTINE LONGER THAN A FRAME CANNOT HAVE A ROW HERE, whatever its
// window, and $11FF8 is the case that established it. The interrupt
// guard below drops any probe whose window holds a write from the
// handler, which is correct - those writes are not the routine's - but
// the high score table asks for twenty-one blits and ten formatted
// numbers, and that does not fit between two vblanks. Every probe is
// dropped and the row reports no witness at all.
//
// THE SCAN RATE IS THE SECOND WALL. The loop stops at the first
// 300-frame run that does not reach the routine, so a call attract
// makes every 1460 frames is out of reach even without the guard.
// Both are properties of this oracle rather than of the port: $11FF8's
// board check is tests/phosphor/diff_11ff8.rhai, which enters the port
// directly, and its arithmetic is in groups O to Q of
// tests/test_score.c.
//
// A RECORDED GAME, for the state attract cannot reach. Some routines
// only do anything on a level attract never plays: the seven acid pools
// at $401482 are dead in every frame of attract, read at 400 and again
// at 3000, so a window there compares a routine against itself returning
// on its status gate.
//
// ONE RECORDING, A WHOLE GAME, and it is meant to be reused: it plays
// every level through to the high-score entry, so it is the window for
// anything behind a coin, not just for acid. The HUD records at
// sis_hudrec are the obvious next one - the note at the foot of this
// table has $189E2 and $18A1E out for exactly the reason this fixes.
//
// AND A MOVIE CAN DRIVE THIS ORACLE WHERE IT CANNOT DRIVE AB_SUB, which
// is the point. ab_sub.rhai's note explains at length why a played game
// breaks a row: the two builds replay open-loop, ours costs different
// cycles, and a marble in motion amplifies that into different
// decisions. NOTHING OF THAT APPLIES HERE. This oracle replays ONE
// machine, snapshots it, and plants both calls from that single state -
// the ROM's routine and ours see byte-identical memory by construction,
// so there is no second run to drift from. The movie is only ever a way
// to GET somewhere; it never has to stay in step with anything.
//
// Lenient for the same reason ab_sub is: the recording was made on the
// stock set and this runs with the ROM3 chips in the empty sockets.
//
// WHAT THE RECORDING COVERS, measured off the level word at $400395 so
// a future row can pick its own window rather than rediscovering this:
//
//   frame    20   level 0        frame  6160   level 3
//   frame  1380   level 1        frame  9020   level 4
//   frame  4160   level 2        frame 13320   game over, high score
//
// Past about 13320 the word oscillates 1/0, which is attract cycling
// again - the played game is frames 20 to 13320 and the high-score
// entry sits at the end of it. A row wanting state behind a coin
// should look in that span and NOT past it.
//
// THERE ARE TWO RECORDINGS NOW, AND NEITHER REPLACES THE OTHER. Adding
// "full_playthrough" rather than swapping the path was deliberate: every
// `from` below was measured against all_levels, and repointing the name
// would have invalidated all of them silently - the rows would still
// run, still warm to a frame, and still compare writes, just at the
// wrong moment in a different game. A row names the recording it was
// measured against, and a new row picks whichever one reaches its state.
//
// WHAT full_playthrough ADDS is LEVEL WORD 5 AND 6, which all_levels
// never reaches - it tops out at 4 and ends on the high-score entry.
// Measured off the same level word at 100-frame resolution, so each
// transition below is bracketed to +/-100 and is where a row's own scan
// should START, not a frame to warm to blind:
//
//   frame   100   level 0        frame  8500   level 4
//   frame  1100   level 1        frame 10900   level 5
//   frame  2600   level 2        frame 13700   level 6
//   frame  5100   level 3        frame 15000   back to attract
//
// THE PLAYED SPAN IS 100 TO 15000 and a row must stay inside it. From
// 15000 the word oscillates 1/0 out to 22000 where the probe stopped,
// which is attract cycling and not a game - the same trap all_levels
// has past 13320, just further along.
fn movie_path(name) {
    if name == "all_levels" {
        "tests/phosphor/movies/marblemadness-all-levels-highscore.phmi"
    } else if name == "full_playthrough" {
        "tests/phosphor/movies/marblemadness-full-playthrough.phmi"
    } else {
        throw "unknown movie " + name;
    }
}

// THE WARMUPS ARE MEASURED, NOT INHERITED. A row's ab_sub warmup only
// had to reach the routine; this has to reach a call that DOES
// something, which is a different and stricter question. Each `from`
// below is where a scan found calls writing below the stack floor, and
// `density` records what that scan saw - a routine firing constantly
// while writing nothing is a vacuous window a comparison cannot tell
// from agreement.
let rows = [
    #{
        // $259B4, THE SLOT SETUP, and the first routine written back
        // from the ROM after the ports moved to old-ports/. It takes no
        // arguments because Atari's takes none, so `nargs` is 0 and the
        // shim marshals nothing: there is no argument handling here for
        // this row to check, which is the point of the arity being right.
        //
        // ONE PROBE, MEASURED. Breakpoints on $259B4 over a cold attract
        // put its calls at frames 375, 2035 and 3471 and nowhere else:
        // it is called at level start, so the gaps are about 1500 frames
        // and the scan's 300-frame window reaches exactly one of them.
        // Warming to 370 puts the call at 375 four frames away. Asking
        // for more probes would not find more calls, it would only make
        // the row report a count it cannot reach.
        //
        // THE WITNESS IS PROVEN AND NOT ASSUMED, which for a routine
        // whose whole body sits behind a status test is the thing that
        // decides whether the row says anything. At the frame-375 call
        // sis_nslots is 1 and sis_slots[0] at $400030 reads `03 00 06
        // 00`, so status is 3: the loop runs its one iteration and takes
        // the live path all the way through. A slot at status 0 would
        // skip the body entirely and this row would agree with any port
        // at all. Frame 3471 reads the same way, status 3 with one slot,
        // so the second window is not a different case.
        //
        // WHAT IT CANNOT SEE, stated because a row that does not own its
        // gaps invites somebody to trust it for them. sis_level is 0 at
        // both calls, so the `level == 3` arm that sets cls to $17 or
        // $18 never runs here, and the `level < 2` arm always does.
        // Status is exactly 3 at both, so the arm that clears a status
        // which is neither 3 nor 0 is never taken either. Those three
        // branches are untested by this row; check-effects compares
        // every write below the stack floor on the path it DOES take,
        // which is the whole record plus the two tile cells.
        "name": "259B4", "at": 0x259B4, "port": "sis_setup",
        "nargs": 0, "from": 370, "probes": 1,
        "density": "called at level start: frames 375, 2035, 3471 in attract",
    },
    #{
        // $25B40, inside the row above: $259B4 calls it once per live
        // slot, so it runs at the same level starts and shares the
        // warmup $259B4's row already measures.
        //
        // WHAT IT PROVES is the 49 bytes it writes and nothing about
        // when: three eight-word groups from +$74 and the counter at
        // +$CA, against Atari's own routine on the same snapshot. The
        // writes do NOT vary with the record's contents - the tables
        // are constant and the third group is zeroed - so this row
        // cannot catch a missing input dependency, because there is
        // none to miss. What it can catch is the whole of the
        // arithmetic: a wrong shift, an unsigned read of $FE, a
        // swapped axis or a group written at the wrong stride.
        "name": "25B40", "at": 0x25B40, "port": "sis_rose_seed",
        "nargs": 1, "from": 370, "probes": 1,
        "density": "once per live slot at level start, so frames 375, 2035 and 3471 in attract",
    },
    #{
        // $1281C, the shadow gate. SEVEN CALL SITES, so unlike the row
        // above this one is not confined to level start.
        //
        // THE HANDOFF IS INSIDE THE WINDOW. Both sides call the real
        // $264AA, so this compares the gate's own byte at +$1C and
        // every write the builder makes from the arguments it is
        // handed.
        //
        // IT DOES NOT CATCH THE INVERTED FLAG, and that is MEASURED:
        // a teeth test that swapped the comparison for `rec == slot0
        // || rec == slot1` PASSED all 12 probes. $264AA reads the
        // argument at $E(A6) and dispatches on it twice, at $2664CC
        // against 2 and again at $026500 against 0, so 0 and 1 do take
        // different arms - but for every record these probes carry,
        // the two arms agree on every compared write. The flag's
        // assertion lives in group H of tests/test_setup.c, which
        // records what the builder was handed; no window was found
        // where the board can see it. All twelve probes carry $400018,
        // which is part of why: one record, and a player slot, so the
        // correct flag is 0 on every one of them.
        //
        // WHAT IT DOES CATCH, also measured: dropping the `shadow = 1`
        // fails all twelve, each naming $400034, which is $400018 plus
        // $1C.
        "name": "1281C", "at": 0x1281C, "port": "sis_gate",
        "nargs": 1, "from": 370, "probes": 12,
        "density": "seven call sites; first fire frame 374 from the census",
    },
    #{
        // $264AA, the sight builder. ITS CALLER IS ALREADY A ROW above,
        // and this one is not redundant with it: sis_gate reaches the
        // port directly, so the row above compares the pair as one
        // effect, while this plants $264AA alone and sees what it writes
        // without the gate's own stores on top.
        //
        // WHAT IT COMPARES is the three-word triples, which land in the
        // record below the stack floor, plus sis_sightcur and
        // sis_probebias. The last of those is the one a wrong port is
        // most likely to get right by accident: $177F8 reads it, so the
        // heights come back wrong rather than the bias looking wrong.
        //
        // MODE 0 IS WHAT THE PLANT USES, since $1281C passes a boolean
        // and attract drives slot 0. The mode 2 and mode 3 arms have no
        // row here and no host group either: their callers are $150D0
        // and $19E42, neither reached in attract, and the records they
        // take are the actor and type-$0F arrays rather than a slot.
        // THE WINDOW IS WHERE IT EMITS, not merely where it is called.
        // At frame 370 the routine runs on every gate call and reaches
        // the height probe, but every column falls through without
        // appending, so six deliberate breaks in the walk left the row
        // green: the emit order, the blocked column's height, the parity
        // flip between the two probes, the step pattern's parity arm and
        // the sis_ram_45c term all passed. A write-watch on the SECOND
        // word of the first triple, which the clear never touches and
        // only an append writes, puts the first emit at frame 809 from
        // $26800, with the column words $50, $58 and $60.
        "name": "264AA", "at": 0x264AA, "port": "sis_sight",
        // FRAME 4900 RATHER THAN 800 OR 370, chosen by watching where the
        // blocked arm fires: $269DE stores the flat shape every other
        // frame from 4915 to 4963. At 800 only the terrain-list arm runs
        // and three of the breaks above still passed; at 370 five of six
        // did. Here five of six fail, which is what makes the row worth
        // its runtime.
        //
        // TWO BREAKS THIS ROW STILL CANNOT SEE, both covered by host
        // groups instead. Dropping sis_ram_45c from the bitmap base
        // changes nothing while that cell reads zero, which it does
        // everywhere the board has been watched: test_sight group L sets
        // it. And the upper clamp only fires with the marble at the
        // level's right edge, which this window never reaches: groups M
        // and N sit on the boundary, where raising $24 to $25 is visible
        // at all.
        "nargs": 2, "movie": "full_playthrough", "from": 4900, "probes": 14,
        "density": "the blocked arm every other frame, 4915 to 4963",
    },
    #{
        // $177F8, the tile-edge height the row above asks for twice a
        // column. IT WRITES NOTHING AT ALL, so the whole row rests on
        // `answer`: the comparison below the stack floor has nothing to
        // compare and would pass against any port that returned a
        // number. The answer is a WORD, which is what $26938 stores.
        //
        // THE SAME WINDOW AS $264AA'S, which is not a sibling's window
        // guessed at: this routine has exactly two call sites and both
        // are inside that one, so wherever the builder runs, this runs
        // twice a column with it.
        "name": "177F8",
        "at": 0x177F8,
        "port": "sis_height",
        "nargs": 3,
        "answer": true,
        "answer_bits": 16,
        "movie": "full_playthrough",
        "from": 4900,
        "probes": 40,
        // SIX OF TEN DELIBERATE BREAKS FAIL THIS ROW: both halves of the
        // bias, the $7F edge mask, the dereferenced corner base, the
        // unsigned corner compare and the odd row's extract half. The
        // first four are exactly the drifts old-ports/phys.c records,
        // so the window reaches the arms that have actually been got
        // wrong here.
        //
        // THE FOUR IT CANNOT SEE, each covered by a host group in
        // tests/test_heightfield.c instead: no sampled call asks for a
        // row at the level's end (H1), none carries a flag outside its
        // direction's mask (H4), none follows a link (H10) and none
        // reaches the bias table's sentinel (H13). Three of those are
        // arms this window simply does not enter; listing them is the
        // difference between a row that passes and a row that is known
        // to cover what it claims.
        "density": "40 sampled calls at 4900: the edge and corner arms both entered, the odd-row half and both bias halves live, no link and no sentinel",
    },
    #{
        // $18E6C, the spawn queue. THIRTEEN CALL SITES and attract
        // makes ONE call, which is why the ab_sub row above is thin
        // and why this planted row is where the board checks it: the
        // call is planted from the ROM's own snapshot, so reachability
        // stops mattering and both runs see the same two lists.
        //
        // WHAT IT COMPARES is every write below the stack floor, which
        // here is the chosen object record's first two bytes and the
        // whole of the display list: which record it picks, what it
        // writes into it, and where in the list the index goes.
        //
        // ITS CALLEES ARE OURS NOW, which this row used to say the
        // opposite of. $1B12A is substituted, so sis_mob_add's call to
        // it goes C to C while the control's goes to Atari's. The box
        // is a local and never reaches the compared region, so what
        // that changes is the INSERTION POINT the box decides: this
        // row would now fail on a wrong box as well as on a wrong
        // insert, which makes it broader than it was and not narrower.
        //
        // WHAT IT CANNOT REACH is the shift. The probes enter with a
        // list whose insertion point is the terminator, so $18F06
        // skips the copy every time and both off-by-one bounds go
        // untested here. That is group I in tests/test_setup.c, and
        // the two bounds are the teeth that row was written for.
        // ONE PROBE, MEASURED. Asking for more does not find more:
        // attract makes the single call at frame 374 and the row
        // reports one. The number is here so a future reader does not
        // read a larger request as a larger sample.
        "name": "18E6C", "at": 0x18E6C, "port": "sis_mob_add",
        "nargs": 2, "from": 370, "probes": 1,
        "density": "thirteen call sites; one call in attract, at frame 374",
    },
    // $19A40 HAS NO ROW HERE YET, AND THE REACH IS MEASURED. This note
    // used to say nothing on hand called it, on a breakpoint that ran
    // 9,000 frames of full_playthrough and 3,000 of attract without a
    // hit. BOTH PROBES STOPPED SHORT. all_levels calls it at frame
    // 10737, and by 11281 all ten records are live: the level word
    // reaches 4 at 9020 there, and the routine is gated again on
    // $400762, which $144E4 sets only once the scroll crosses into
    // course rows 3 through 27. docs/reachability-census.md said as
    // much and this note cited it for the opposite claim.
    //
    // A ROW IS THEREFORE POSSIBLE, with movie all_levels and a warmup
    // measured from 10700. It is not written yet because a probe there
    // has to land on a call that PLANTS, and the planter returns early
    // whenever the ten records are full, which they are for most of the
    // band.
    //
    // ITS COST IS STILL MEASURED, in cycles_planted.rhai, which plants
    // the call rather than waiting for one, and 22,287 cycles against
    // 22,027 says the planted call did the work rather than taking an
    // early exit. What covers its behavior is tests/test_birds.c: 24 of
    // 26 breaks caught, and the two that are not are proved equivalent
    // in birds.c rather than left as gaps.
    // $18CD2 HAS NO ROW HERE AND THE REASON IS MEASURED, not assumed.
    // Every call to it crosses a frame boundary, which this oracle
    // drops on purpose: the vblank handler's writes are not the
    // routine's, and a probe that includes them compares two things.
    //
    // THE CALL SITS AT THE SAME PLACE IN THE FRAME EVERY TIME. A
    // breakpoint on $18CD2 found attract's call 116,203 cycles into
    // frame 1341 and the full-playthrough movie's 116,167 cycles into
    // frame 212, and then ran 8,000 further frames of the movie
    // without a second one. A frame is about 119,000 cycles, so the
    // routine enters with roughly 2,800 left and cannot finish: this
    // is not a window that was picked badly, it is the only phase the
    // game ever calls it at.
    //
    // AND THE COST ROW SAYS WHY IT CANNOT FIT. cycles_planted measures
    // 20,047 cycles for THREE objects; the site that actually runs at
    // frame 1341 asks for 28 and the scene clear as well. There is no
    // phase of any frame this call could complete inside.
    //
    // WHAT COVERS IT INSTEAD: fifteen host groups in tests/test_attract.c,
    // all fifteen breaks caught, including the three the board would
    // have been best at (the random's bounds and their order, which
    // the shared LFSR would have made visible). The cost is in
    // cycles_planted.rhai, which plants the call and so is not subject
    // to the frame it would otherwise have landed in.
    #{
        // $1B12A from attract, which is the SAME narrow window the
        // ab_sub row sits in: kind $1, index $0, 60 calls. It is here
        // anyway because the two rows compare different things. ab_sub
        // declares twelve bytes at offset 2 and compares those; this
        // compares EVERY write below the stack floor, so a port that
        // wrote a thirteenth byte, or wrote into the record it
        // resolved rather than only reading it, fails here and passes
        // there.
        "name": "1B12A", "at": 0x1B12A, "port": "sis_mob_box",
        "nargs": 1, "from": 370, "probes": 60,
        "density": "kind $1 index $0 on all 60; two calls a frame from $1A318",
    },
    #{
        // THE SAME ROUTINE FROM A PLAYED GAME, and the reason for a
        // second row rather than a wider window on the first: attract
        // never leaves kind $1, so three quarters of this dispatch has
        // no board check at all without this row. A played game cannot
        // drive an ab_sub row, but it can drive this one, because the
        // call is planted from the ROM's own snapshot and both runs see
        // one input.
        //
        // FRAME 2500 WAS CHOSEN BY READING THE OBJECT LIST, not by
        // taking a neighbor's warmup. $4001DC holds 31 records on a
        // $E stride, and which kinds are live there is exactly which
        // arms a window can reach: 1500 has only kinds $01 and $02
        // (the row's first `from`, and nearly as narrow as attract),
        // 4000 has $01 and $05, and 2500 has $01, $02, $03 AND $04
        // together - four arms including the frame-reading muncher and
        // a drive record.
        //
        // THE TEETH ARE WHAT MAKE THAT WORTH A SECOND ROW, and both
        // were watched. Moving kind $03's base one unit fails this row
        // with 19 findings and leaves the attract row passing 60 of 60;
        // so does moving the muncher's x, with 3. Those two arms have
        // no other board evidence.
        //
        // WHAT IT STILL DOES NOT REACH, so nobody reads "60 probes
        // agree" as the whole routine: kinds $06 through $0F, $29, $2A
        // and $2C. The acid pool was checked specifically and is not
        // here either - giving it the muncher's height passes this row.
        // Those arms are group M's, in tests/test_setup.c.
        // THE SUFFIX IS UPPERCASE because the Makefile upper-cases the
        // names it reads out of this table and ONLY= matches exactly.
        "name": "1B12A_MOVIE", "at": 0x1B12A, "port": "sis_mob_box",
        "shim": "rom3_1b12a",
        "nargs": 1, "movie": "all_levels", "from": 2500, "probes": 60,
        "density": "kinds $01, $02, $03 and $04 live together at 2500",
    },
    #{
        // $1A80A, the painter's-order comparison. THIS ROW IS THE ONLY
        // BOARD CHECK THE PORT HAS: the ab_sub row is retired under
        // drift, so without this one the board says nothing about it.
        //
        // IT COMPARES THE ANSWER, NOT WRITES. The routine writes
        // nothing below the stack floor at all; it reads twelve bytes
        // out of each of two records and returns 0 or 1 in D0. That is
        // the whole output, and comparing writes alone here would be a
        // row that cannot fail.
        //
        // WHICH EXITS IT REACHES, MEASURED BY BREAKING THEM, and it is
        // TWO of the eight. Forcing the first sum verdict the other way
        // fails 10 of the 12 probes and forcing the second fails the
        // other 2, which accounts for all twelve: every call the game
        // makes here is settled by the two sums and NONE of them reaches
        // the five per-axis tests. That split is worth having in both
        // directions, because a port that always answered one way would
        // agree with a sample that only ever asked for that one.
        //
        // SO THE PER-AXIS CHAIN HAS NO BOARD COVER AT ALL, and group J
        // of tests/test_setup.c is the whole of it: one vector per exit,
        // each built so that loosening its comparison answers the other
        // way. That is not a gap this row can close by asking for more
        // probes, since the game's boxes are far enough apart that their
        // summed depths never overlap.
        // SO THE ROW SETS `answer`, which is what that flag is for: with
        // it a call that wrote nothing still counts as a probe and D0 is
        // compared. Without it the row reported 476 calls that wrote
        // nothing and zero probes, and FAILED rather than passing empty,
        // which is the harness working as intended. One word is the
        // right width: $1A8C8 widens a byte through `ext.w` and `ext.l`,
        // so the answer is 0 or 1.
        "name": "1A80A", "at": 0x1A80A, "port": "sis_mob_precedes",
        "nargs": 2, "from": 1010, "probes": 12, "answer": true,
        "density": "two call sites; first fire frame 1018 from the census",
    },
    #{
        // The settle state and support mask. In attract it only ever
        // takes the UNSUPPORTED path: the mask at +$37 is written in
        // NONE of the 316 calls between frames 690 and 1450, and the
        // `state = 2` arm behind the $60000 ground test never fires.
        // So each probe compares three writes and the mask arithmetic
        // stays diff_160f6's job. Warming to the row's own 555 is worse
        // than useless - every call from 556 to about 698 is handed
        // ground $0 and writes nothing but its 20 stack bytes.
        "name": "160F6", "at": 0x160F6, "port": "sis_support",
        "nargs": 2, "from": 690, "probes": 60,
        "density": "316 of 318 calls write from frame 700",
    },
    #{
        // THE MARBLE PAIR, here because ab_sub cannot hold them. Both
        // carry `abtest: false`: the two marble records at $4009A4 are
        // status 0 until frame 2032, $158F6 returns at $15900 on a dead
        // record, and by 2032 two free-running attracts are in
        // different states - measured, as a full ab_sub row that failed
        // on all twelve calls with the control's marble moving and ours
        // frozen. routines.rhai carries that reading.
        //
        // THE WARMUP IS MEASURED, as every row here must be: watches on
        // both status bytes over frames 0 to 6000 put record 1 live
        // from 2032 to 2651 and record 0 from 2619 to 3469. 2100 lands
        // inside record 1's 619-frame window with room to spare, where
        // 2600 caught only its last fifty frames.
        //
        // WHAT THIS ROW IS FOR, beyond the usual: board_158cc declines
        // `.shell`, so a live record on the fall-through path reaches
        // $01598C, the `jsr $121B8` inside $158F6, and takes
        // `t->declined` where the ROM calls the shell. A breakpoint
        // there stops in frame 2621 with A2 at $4009A4. This row is the
        // only oracle that can see what that costs, because it compares
        // EVERY write below the stack floor rather than a declared
        // region. A divergence in the record's deep fields is the
        // declined shell, not a port bug: wire struct sis_121b8's
        // thirty-three fields (project-sisyphus-7jin) rather than
        // narrowing anything here.
        // THIS ROW IS WHY CALL_SP MOVED. It reported the same four
        // bytes, $401AFC-$401AFF, as `rom=- our=0` on 23 probes. They
        // were not an effect at all: they were the planted call's own
        // stack, pushed by sis_177f8's entry on each of the sight
        // scan's three rows, four bytes under a floor the old $401C00
        // start left only 256 bytes above. See CALL_SP.
        //
        // THE ADDRESSES ALONE SUPPORTED TWO WRONG ANSWERS, confidently
        // and in opposite directions, and both survived real evidence.
        // $401AFC is sis_birdrec + $104, which on the $38 stride is
        // record 4 at +$24 - `counter`, `limit`, sight[0] - so it read
        // first as another routine's write drifting into a window held
        // open across two dispatches, which the failing probes moving
        // when `from` moved appeared to confirm; then as a real
        // divergence, on a watch over frames 1510-1910 that reported
        // no other writer. That watch covered the span the PASSING
        // probes run in. The failing ones are 9000 frames later.
        //
        // WHAT SETTLED IT WAS pcs_in, in one run: the writing PC.
        // Reach for it before reasoning about a set of addresses,
        // however well the addresses seem to name something.
        // THE NAME WOKE UP STALE, sis_158cc having left with the old
        // transcription; the port written from the ROM is
        // sis_marble_walk. The row kept passing on the wrong name
        // because this gate plants the SHIM rather than the port, so
        // the field only decides whether the row is skipped as not
        // substituted. That is why a stale one is worth fixing rather
        // than leaving: it reads as a claim about live code.
        //
        // AND THE OPEN QUESTION IN routines.rhai IS ANSWERED. That row
        // said the declined shell on the old board port would show up
        // here if anywhere, and told whoever read it not to widen a
        // window to make it pass. It did not need widening: 60 probes
        // agree on every write below the stack floor.
        "name": "158CC", "at": 0x158CC, "port": "sis_marble_walk",
        "nargs": 0, "movie": "all_levels", "from": 1500, "probes": 60,
        "density": "level word 1, the SECOND course: both records live 1492-2628, measured on the stock set",
    },
    #{
        // The dispatcher the walk above hands each record to. Its own
        // entry is never reached in the substituted image - $158CC is
        // its only caller, 6357 calls against 3179 - but this oracle
        // runs on the UNPATCHED stock set and plants the call, so it
        // reaches the port directly where ab_sub needed a `watch`.
        //
        // IT IS ALSO THE SHELL'S BOARD CHECK. $158F6 tail-calls
        // sis_121b8, so the shell runs INSIDE this window and its
        // writes are this row's writes. That matters, because $121B8
        // had never been ENTERED until board_158cc stopped declining
        // it: this row is the first thing to check it against the
        // board.
        //
        // $121B8 HAS NO ROW OF ITS OWN, and must not get one. A row
        // plants its call through a shim, a shim substitutes the ROM
        // entry for EVERY caller, and board_marble_shell is right for
        // the two marble records alone. Given one, a player slot went
        // through it with `txt` and w29's `script` null and primary
        // false, which silenced sis_gatehit and sis_holes: the goal
        // stopped triggering and level 1 could not be finished.
        "name": "158F6", "at": 0x158F6, "port": "sis_marble_dispatch",
        "nargs": 1, "movie": "all_levels", "from": 1500, "probes": 60,
        "density": "level word 1, the SECOND course: one call per live record, two a walk",
    },
    #{
        // THE PLACER THAT FILLS THE TWO RECORDS the pair above walks.
        // $15A12 plants the type-2 records at $4009A4 from the wave's
        // spawn list and then sweeps away the one the player has rolled
        // past. $14C46 is the same routine with different constants and
        // plants the Munchers, so these two records are a DIFFERENT
        // entity: Atari's design document calls the computer-controlled
        // opposing marble a steelie, and `marb` throughout our port is
        // a porter's name for it.
        //
        // THE SLOTS SIT EMPTY UNTIL ONE SPAWNS, which is the whole
        // difficulty of warming this row. The routine is called every
        // 16 frames right through attract, and in 6000 frames exactly
        // FOUR of those calls write: 2032 and 5127 plant record 1, 2619
        // and 5714 plant record 0, on attract's ~3095-frame cycle. A
        // window anywhere else compares a call that walks a
        // $FF-terminated list with nothing to plant and a sweep with
        // nothing to kill. Such a call writes nothing below the stack
        // floor, is not counted as a probe, and could not tell a right
        // port from a broken one if it were. Those four frames are also
        // what the $158CC row measured from the other side - record 1
        // live 2032-2651, record 0 live 2619-3469 - which is this spawn
        // seen as liveness rather than as a write.
        //
        // THE PROBE THAT TAKES THE $2276E ARM is the one worth warming
        // onto: the graph special-cased by address at $15A9A writes
        // span_hi TWICE, $1F at $015A96 and then $0F at $015AA6, which
        // is the `- $10` that case applies. The other spawns write it
        // once.
        //
        // ONE PROBE IS ALL THIS ROW CAN COLLECT, and the reason is the
        // SCAN'S REACH rather than the spawn rate. The loop looks 300
        // frames ahead for the NEXT CALL and breaks when there is none.
        // Attract calls this routine only around a spawn, 587 frames
        // apart, so it breaks after the first. The movie was tried on
        // the theory that gameplay's call every 16 frames would carry
        // the scan forward, and collected one probe as well: its
        // writing calls are 1492, 2100 and 6832, and the dense stretch
        // does not begin until 1896, so the gap out of 1492 is 404
        // frames and breaks the loop just the same. No single `from`
        // buys both a writing call and a reachable next one here.
        //
        // SO THE PROBE IS CHOSEN RATHER THAN COUNTED: `from` 2000 lands
        // on attract's 2032 spawn, which is the one that takes the
        // $2276E arm. A row of one probe lives or dies on its teeth
        // test, so that test is not optional here and is recorded
        // below.
        //
        // TEETH, VERIFIED AND NOT GUESSED: changing the special case's
        // `- $10` to `- $11` fails this row with
        // `$400a99: rom=15 our=14`. The single probe reaches the arm,
        // which is the whole reason `from` is 2000 and not 2600.
        //
        // THAT LINE WAS WRITTEN FROM A PREDICTION FIRST and said
        // `$400a98: rom=0f our=0e`, wrong in both the address and the
        // values: the word is written at +$78 but the byte that differs
        // is its low half at $400a99, and the span this probe carries is
        // $15 rather than the $1F a watch had seen at frame 2032. Run
        // the break and paste what it says.
        "name": "15A12", "at": 0x15A12, "port": "sis_marble_spawn",
        "nargs": 2, "from": 2000, "probes": 1,
        // THE RECORD'S +$6E AND +$72 ARE A CARRIED GRAPH'S ADDRESS, so
        // the ROM writes $02276E where we write $040FA4: the same node
        // out of a different copy. Six bytes of the eight differed and
        // every one was that.
        //
        // WHAT COVERS THEM INSTEAD: diff_15a12's r1 compares both
        // planted longs against the SYMBOL, so which graph the entry
        // named is asserted exactly where this row stops looking.
        // Excepting the pointer is not excepting the choice.
        "except": [[0x400A8E, 0x400A96],
                   [0x400A8E + 0x7C, 0x400A96 + 0x7C]],
        "density": "4 writing calls in 6000 attract frames (2032, 2619, 5127, 5714); the scan reaches one, and 2032 is the $2276E special case",
    },
    #{
        // The display-list sort's per-record publish. The densest of
        // the six: six cells in the drive array at $400A9C on every
        // call, 300 of 300 scanned.
        //
        // $1CABA NOW HAS A ROW, further down, and the note that used to
        // stand here said it could not. What was true is that no row can
        // have the band above $401B00 compared GENERALLY: the game's
        // stack spills into it ($286EE reached $401C96 from $401D0C).
        // What does not follow is that a window cannot be compared
        // there, because a spill is only a problem if it happens INSIDE
        // the window, and $1CABA takes no chain at all. See its `also`.
        "name": "18DCA", "at": 0x18DCA, "port": "sis_attract_advance",
        "nargs": 0, "from": 1330, "probes": 60,
        "density": "300 of 300 calls write from frame 1341",
    },
    #{
        // Twenty-six cells across the player record and its windrose
        // on every call, 48 of 48 scanned. Sparse in TIME - the calls
        // are eight frames apart - which is why the probe count is
        // modest.
        "name": "13ADE", "at": 0x13ADE, "port": "sis_ring_step",
        "nargs": 1, "from": 600, "probes": 60,
        "density": "48 of 48 calls write from frame 604",
    },
    #{
        // THE RING'S SIBLING, AND THE FIRST ARMED ROW. $13D38 is one of
        // the eleven in docs/reachability-census.md that no session on
        // hand enters: not attract, not either recording, over six
        // sessions. So there is no window to hunt and the honest options
        // were an armed row or no board instrument at all.
        //
        // WHY NOTHING REACHES IT, which is worth knowing before reading
        // the arming as a shortcut. get_xrefs_to $13D38 answers ONE call
        // site, $25648, inside the mode dispatcher $253EC, under `case
        // $0A`. src/collide.c is the only thing that sets that mode: it
        // writes mode $0A, countdown $20 and the record's index into cls
        // when the marble touches a drive record of flavor $0B or $0D.
        // That is the marble being EATEN, and neither recording loses a
        // marble that way - the trail then hands off to the ring, which
        // is why $13ADE above has a natural window and this does not.
        //
        // TWO BYTES, BOTH OF THEM THE DISPATCHER'S AND NEITHER THE
        // ROUTINE'S INPUT, measured at the $13ADE breakpoint at frame
        // 604 where the record the dispatcher is ticking is $400018,
        // player 0, mode 4 with +$57 holding $64:
        //
        //   $400032  +$1A  mode      4 -> $0A   picks case $0A
        //   $40006F  +$57  countdown $64 -> $20 the phase origin
        //
        // The countdown IS read by the routine, as the phase, so $20 is
        // the value collide.c itself writes rather than a convenient
        // one. cls at +$58 is left ALONE: it already holds 0, which
        // sis_drivetab resolves to the live drive record at $400A9C, so
        // the destination the trail aims at is the game's own and not a
        // staged one.
        //
        // ONE ARMING IS $20 TICKS, and the dispatcher ends the window by
        // itself: when the trail answers nonzero, case $0A plants a
        // script, plays two sounds and sets mode 4 with countdown $65,
        // so the calls stop and the scan loop breaks. The calls land two
        // frames apart, measured, so the window is about 64 frames.
        //
        // THE FLAVOR $0D ARM IS NOT REACHED HERE and that is not a gap
        // this row can close. Drive record 0 carries flavor $11 at this
        // frame, so every probe takes the common arm: aim x by +3 and
        // bend the midpoint $1C to the RIGHT. The mirrored arm belongs
        // to diff_13d38.rhai's j1 vector, which stages flavor $0D
        // directly. Arming the record's flavor here instead would make
        // the row cover only the rarer arm, and arming it halfway
        // through the window would be staging the routine's input.
        //
        // TEETH, TWICE, BECAUSE AN ARMED ROW HAS TWO WAYS TO BE VACUOUS.
        //
        // THE PORT: moving `off += 2` inside the `if (place)` in
        // sis_trail_step - the exact slip src/particles.h warns about, a
        // skipped particle failing to advance the offset table - fails 14
        // of the 24 probes, and WHICH 14 is the part worth keeping. They
        // are probes 9 through 22, which is the window reporting its own
        // shape: the phase starts at 0 and climbs, so nothing is skipped
        // until it passes 8 (probe 9, to the tick) and there is nothing to
        // get wrong before that, and from there the findings run 13 bytes
        // wide and narrow to 2 as more particles drop out of the span. So
        // this window reaches all three phase arms, not just the
        // interpolation, and it says where each one starts.
        //
        // THE ARMING: taking the `arm` away reports "no probe ran - the
        // window at frame 600 supplied no call that writes" and FAILS.
        // That is the check the hook itself needed, because an armed row
        // whose arming silently stopped working is the one shape of this
        // gate that could go green while comparing nothing at all.
        //
        // ONLY THE TICKS ARE SAFE TO ARM, NEVER THE COMPLETION, and that
        // is what sets the probe count. Arming opens a window that CLOSES
        // in a board reset, and the mechanism was chased down rather than
        // shrugged at, because "the watchdog fired" invites the wrong
        // conclusion that something stopped kicking it.
        //
        // NOTHING STOPPED KICKING IT. The pet is `clr.w $880000` at
        // $28830, the LAST statement of a nine-call chain in $28788, and
        // the CPU never arrives: it is stuck in the block copy at $13636
        // in $1344C, `move.w (A2)+,(A4)+`, with A4 = $003FED74. That is
        // BELOW the $400000 RAM base. $13620 computes the destination as
        // $40076E plus twice a SIGN-EXTENDED word taken from a script, so
        // a script that is not this walk's gives a wild negative index and
        // the copy walks off into unmapped space, which neither faults nor
        // returns. Breakpoints on all nine chain entries are never hit
        // while it is stuck, which is what proves the CPU is inside the
        // chain rather than skipping the pet.
        //
        // THE SCRIPT IS THE DISPATCHER'S DOING, NOT THE TRAIL'S. `case
        // $0A`'s tail plants $1D752 or $1D798 into the target drive
        // record's +$36 and calls $12896 on it, on the strength of a
        // collision that never happened. So the hang starts on the tick
        // the trail ANSWERS 1 and never before, which is measurable: at
        // countdowns $04, $08, $14 and $20 the last kick lands at frames
        // 615, 624, 647 and 671, each exactly two frames per tick from the
        // arming. ARMING THE TARGET'S FLAVOR TO $0D DOES NOT FIX IT -
        // tried, same $13636 - so the state cannot be made consistent with
        // a poke or three, and a row must simply stop before the handoff.
        //
        // IT IS THE ARMING AND NOT THE PORT, established by CONTROL rather
        // than by argument: the same pokes at the same frame on
        // build/romset-stock, where Atari's own $13D38 runs and ours is
        // never reached, fire in the SAME frame 654 after the same last
        // kick at 647, through the same $026Cxx loop.
        "name": "13D38",
        "at": 0x13D38,
        "port": "sis_trail_step",
        "nargs": 1,
        "from": 600,
        "arm": [[0x400032, 0x0A], [0x40006F, 0x20]],
        // THE ANSWER IS COMPARED TOO, because it is what the dispatcher
        // acts on: a trail that reported "done" one tick early would
        // write an almost identical record and still cut the effect
        // short. Only the last tick answers 1, and getting the one in the
        // wrong place is exactly the error worth catching.
        //
        // A NOTE ON WHAT THE ANSWER CANNOT BE HERE: the row stops short
        // of the tick that answers 1, for the reason above, so what is
        // compared is a run of zeros. That is still the comparison worth
        // making - a port answering 1 EARLY is the error this catches,
        // and it is the one that would cut the effect short.
        "answer": true,
        // TWENTY-FOUR AGAINST A THIRTY-TWO TICK WINDOW, and the margin is
        // the point. The handoff above resets the board on tick 32, and a
        // probe is not the same thing as a tick: a call whose window
        // crosses a frame is DROPPED and still advances the timeline, so
        // asking for 30 could consume 33 ticks on a run where three are
        // dropped. The reset would then land mid-scan and the loop would
        // simply end - fewer probes, still reported "ok", coverage lost
        // silently, which is the shape this file exists to avoid. Eight
        // ticks of margin costs nothing: the teeth run puts every finding
        // inside the first 22 probes, because by then every particle is
        // past the span and there is nothing left to differ on.
        "probes": 24,
        "density": "armed: 24 of $20 ticks, two frames apart from frame 604",
    },
    #{
        // The velocity fold through the support flags. SPARSE: only 7
        // of 300 scanned calls write, because the fold is a no-op
        // unless the slot is actually supported, so the probe count is
        // what the window can supply rather than what would be nice.
        "name": "1B5C2", "at": 0x1B5C2, "port": "sis_bounce",
        // SEVEN AND NOT SIXTY, because seven is what the window has.
        // `probes` is a ceiling and a row that gets fewer still
        // reports ok, so the dormant 60 would have hidden a window
        // that went quiet: 333 of the 340 calls in it write nothing
        // at all, the marble spending most of attract clear of every
        // wall. Raising this asks for probes that are not there.
        "nargs": 1, "from": 555, "probes": 7,
        "density": "7 of 340 calls write, from frame 562",
    },

    // ---- rows ab_sub still carries, asked a STRICTER question ----
    //
    // These are not retired. ab_sub pairs them live and they pass. The
    // reason they are here too is that ab_sub compares only the regions
    // a row DECLARED - $1706C's row names the velocity pair at +$00 and
    // +$04 and nothing else - while this compares EVERY write below the
    // stack floor. A routine that wrote a byte no row thought to
    // declare would pass there and fail here, which is the gap
    // image-diff work keeps running into from the other direction.
    //
    // ALL SIX AGREE ON EVERY WRITE, which is the result worth recording:
    // it establishes that these ports write nothing outside what their
    // rows declare, which ab_sub structurally cannot establish.
    #{
        "name": "1706C",
        "at": 0x1706C,
        "port": "sis_tilt",
        "nargs": 1,
        "from": 370,
        "probes": 40,
        "density": "ab_sub declares only +$00 and +$04",
    },
    #{
        // $251DE, the player supervisor, once a frame from $10FD4.
        // ATTRACT HAS NO PLAYERS, so the walk there runs over a slot
        // count of zero and this row is a recorded game.
        "name": "251DE",
        "at": 0x251DE,
        "port": "sis_players_watch",
        "nargs": 0,
        "movie": "all_levels",
        "from": 200,
        // TWO, AND ASKING FOR MORE WOULD NOT GET THEM. The routine runs
        // once a frame and costs 42,000 cycles with Atari's $253EC
        // inside it, so most calls hold a vblank and are dropped as
        // crossed; the scan stops at the first 300-frame run that does
        // not reach the entry. Asking for 20 reported "ok: 2 probes"
        // and would have gone on doing so, which is the silent-coverage
        // shape this file exists to avoid. The two that survive carry
        // the walk and the tallies.
        "probes": 2,
        "density": "once a frame; most calls hold a vblank and are dropped",
    },
    #{
        // $15E24, the chase's mode chooser. ATTRACT NEVER ENTERS IT:
        // $15DB6 reaches it only once a marble is chasing a player,
        // which the demo has no player for, so this row is a recorded
        // game and there is no ab_sub row at all.
        "name": "15E24",
        "at": 0x15E24,
        "port": "sis_chase_mode",
        "nargs": 2,
        "movie": "all_levels",
        "from": 1700,
        "probes": 8,
        "density": "the chase runs per marble once a player is in its region",
    },
    #{
        "name": "182BA",
        "at": 0x182BA,
        "port": "sis_roll_steer",
        "nargs": 1,
        "from": 2000,
        "probes": 8,
        "density": "the marbles attract spawns from level 2, one call each",
    },
    #{
        "name": "26196",
        "at": 0x26196,
        "port": "sis_dampen",
        "nargs": 1,
        "from": 370,
        "probes": 40,
        "density": "ab_sub declares +$00..$07 and +$C4",
    },
    #{
        // THE MOVIE AND NOT ATTRACT, which is what makes the row more
        // than a single call. At the 370 warmup this row used to carry,
        // attract's records are mostly standing still and the oracle
        // counts a call that changes no state as silent: one probe in
        // nine calls. From 2000 of the all-levels recording the course
        // is scrolling and every call moves something.
        //
        // IT IS ALSO WHAT COVERS THE FLAVOR 3 TAIL. $1D06A and $26B66
        // stay Atari's and the host groups can only count the calls;
        // this plants from the ROM's own snapshot, so both runs enter
        // the genuine routines and every write they make is compared.
        // The cue index dividing by four, and the $21192 bias going
        // missing, each fail here and nowhere else on the board.
        //
        // NOT THE FLAVOR SPLIT, THOUGH, and the difference is worth the
        // line: giving flavor 6 the cue arm as well passes this row,
        // there being no flavor 6 record live in the window. What
        // catches that is test_drive.c's group O9, and it is the only
        // thing that does.
        "name": "13334",
        "at": 0x13334,
        // sis_draw_frame, $400970: four bytes of RAM holding a pointer
        // to a drawreq row. NOT A RECORD FIELD, which is what the first
        // attempt here assumed: no record base B satisfies B+$3E =
        // $400970 for the argument these probes pass, and the value
        // tracks $21156, +8 and +$10 as the table is walked.
        "seqcells": [0x400970],
        // AND THE RECORD'S OWN FOUR. Without these $13424 compares an
        // untranslated +$46 against sis_drawreq_21192, takes the other
        // arm of the award ramp and writes one byte at $40040C: 28
        // findings that look nothing like an address.
        "seqptr": [0x3E, 0x42, 0x46, 0x4A],
        "port": "sis_drive_project",
        "nargs": 1,
        "movie": "all_levels",
        "from": 2000,
        "probes": 40,
        "density": "40 probes from 2000; 2 dropped for crossing a frame",
    },
    #{
        "name": "1C014",
        "at": 0x1C014,
        "port": "sis_orient",
        "nargs": 1,
        "from": 370,
        "probes": 40,
        // ab_sub declares +$74..$BB and +$CA; this compares every write.
        //
        // 39 OF THE 40 TURN THE ROSE. Adding one to the derived sum in
        // the port reported 39 findings, not 40, so exactly one probe
        // takes $1C092's branch for a stopped marble and writes only the
        // projection. The stopped path is therefore reached here, which
        // ab_sub's own first call confirms from the other direction.
        "density": "39 of 40 probes rebuild the rose, 1 is stopped",
    },
    #{
        "name": "253BC",
        "at": 0x253BC,
        "port": "sis_mark_footing",
        "nargs": 1,
        "from": 370,
        "probes": 40,
        "density": "ab_sub declares +$1D and +$2A..$35",
    },
    #{
        // THE ROUTINE THAT CAUGHT THE HARNESS BUG. Its port takes a
        // third argument the shim supplies, so planting the PORT left
        // it zero and the routine wrote address $0; planting the shim
        // is what fixed it. Keep it in mind when adding a row.
        "name": "28608",
        "at": 0x28608,
        "port": "sis_score_add",
        "nargs": 2,
        "from": 410,
        "probes": 40,
        // THE ROW WOKE UP STALE and had to be rewritten rather than
        // added: it named `sis_accum`, a port that moved to
        // old-ports/, and sat dormant because nothing substituted
        // $28608. Substituting it woke the row, which then planted
        // rom3_28608 (the shim the harness derives from the address)
        // and reported 34 probes agreeing before anybody had written
        // a note claiming they did. A dormant row and a passing row
        // print the same line.
        //
        // 34 OF THE 40, the other six being calls whose window crossed
        // a frame. ALL 34 CARRY THE SAME TWO ARGUMENTS, $400018 and
        // 10: one slot and one amount, which the gate prints and which
        // is the honest size of this row. It says the add lands on the
        // right long and the right bit goes into the request byte, for
        // the one case attract supplies. It cannot see the amount's
        // sign, the long's wrap, or any index but 0, and those are
        // groups C, D and E in tests/test_score.c.
        //
        // TEETH: subtracting the amount instead of adding it fails all
        // 34, probe 1 at four bytes and the rest at one, the
        // difference being whether 10 against -10 carries out of the
        // low byte from where that probe's snapshot left the score.
        "density": "34 probes, all of them slot 0 and amount 10",
    },
    #{
        // $15D10's ab_sub row declares exactly one long, def_cur at
        // +$6E, and agreeing on a declared witness is the weaker claim:
        // it cannot see a byte written anywhere else in the record. The
        // routine walks a 6-byte table with no bound but the $FF
        // terminator, so a walk that ran one entry long would write
        // nothing at all and still pass - this is the instrument that
        // would catch it writing somewhere unexpected instead.
        "name": "15D10",
        "at": 0x15D10,
        "port": "sis_nearest",
        "nargs": 1,
        "from": 2270,
        "probes": 24,
        "density": "24 attract calls from frame 2284, the whole window",
    },

    // ---- rows only a recorded game can reach ----
    #{
        // THE ACID POOL TICK, ON LIVE POOLS AT LAST. Every board row
        // this routine ever had was vacuous: no pool is live in any
        // frame of attract, so each of its 119 calls there returns on
        // the status byte and the comparison establishes nothing but
        // the gate. The recording reaches level 3, where all SEVEN
        // records go live together - measured across frames 5200 to
        // 5600, with 6 still live at 5700 - which is the array full.
        //
        // This is the first board coverage of the arms records.h was
        // typed for: the counter/limit pair at +$24, the movement graph
        // at +$2C and the animation sequence at +$3A.
        //
        // TEETH-TESTED, AND ONE ARM IS STILL OUT. Bumping the counter
        // by 2 instead of 1 fails 32 of the 60 probes - and the 28 that
        // survive are the tell rather than a weakness: a record whose
        // limit is 1 resets the counter to 0 in the same call, so both
        // bumps leave the same byte. The clamp behind `limit > 2`
        // changed to `> 3` passes all 60, so no pool here carries a
        // limit above 2 and that arm is still diff_1725a's alone. Say
        // so rather than let the next reader assume live means
        // complete.
        "name": "1725A",
        "at": 0x1725A,
        "port": "sis_acid_step",
        "nargs": 1,
        "movie": "all_levels",
        "from": 5200,
        "probes": 60,
        "density": "all 7 records live from frame 5200",
    },
    #{
        // THE WALK, over those same seven. Its board row cannot see the
        // count - with SIS_ACID_COUNT set to 6 it still passed, because
        // six dead records and seven dead records leave the same
        // memory. Here the records are live, so a walk that visited the
        // wrong number of them writes a different set of bytes and the
        // comparison is against every write below the stack floor
        // rather than against cells a row declared.
        //
        // IT NO LONGER SEES A SEPARATE COPY OF THE LEAF. This said
        // that -O2 inlined the step seven times, so that the row above
        // reached an out-of-line copy and this one the inlined one.
        // That was the old port: sis_acid_step_all is $2A bytes and
        // calls sis_acid_step out of line, which is the whole of why
        // it stayed that small. Both rows reach the same code now, and
        // what separates them is the ARGUMENT - the row above plants
        // one record this script chose, this one runs the walk over
        // all seven as the frame does, so only this one can be wrong
        // about how many pools a frame touches.
        "name": "17230",
        "at": 0x17230,
        "port": "sis_acid_step_all",
        "nargs": 0,
        "movie": "all_levels",
        "from": 5200,
        // THE TWO SEQUENCE POINTERS ARE EXCEPTED, one range per acid
        // record covering +$3A and +$3E. $1D242 plants the address of
        // one of four frame scripts in both, and our own .rodata
        // carries all four, so the ROM writes $020EA4 where we write
        // $040510 - the same sequence out of a different copy. Six
        // bytes a record, and every finding both rows had was one.
        //
        // WHAT COVERS THEM INSTEAD: diff_1d1ec and diff_1d242 compare
        // the planted long against the SYMBOL, so which of the four an
        // arm picks is asserted exactly where this row stops looking.
        // Excepting the pointer is not excepting the choice.
        "except": [[0x4014BC, 0x4014C4], [0x4014FE, 0x401506],
                   [0x401540, 0x401548], [0x401582, 0x40158A],
                   [0x4015C4, 0x4015CC], [0x401606, 0x40160E],
                   [0x401648, 0x401650]],
        "probes": 60,
        "density": "all 7 records live from frame 5200",
    },
    #{
        // THE HUD WALK, which the note below this table had out of the
        // oracle entirely: 477 calls across attract and not one write
        // below the stack floor, because both records' `live` byte at
        // +$A holds $FF and sis_textpos returns on its first test.
        //
        // THE RECORDING FIXES IT OUTRIGHT. Record 0 goes live - the
        // byte reads 1, not $FF - at frame 1140 and stays live until
        // 13620, which is the whole played game. There is no narrow
        // window to hunt here; any `from` inside the game works, and
        // 1200 is just past the transition.
        //
        // RECORD 1 STAYS DEAD throughout, so the walk's second entry is
        // still only ever the skip. That is the game's doing and not
        // the window's - this is a one-player recording - and it is
        // worth knowing before reading the `live` arm as covered.
        //
        // TEETH-TESTED: the order word's bias changed from $88 to $89
        // in sis_textpos fails all 60 probes here and all 60 on the
        // leaf's row below, so both windows reach the arithmetic and
        // not merely the walk.
        "name": "189E2",
        "at": 0x189E2,
        "port": "sis_189e2",
        "nargs": 0,
        "movie": "all_levels",
        "from": 1200,
        "probes": 60,
        "density": "record 0 live from frame 1140 to 13620",
    },
    #{
        // ITS LEAF, the per-record publish, and the reason it was out
        // was the same one: 21 calls from frame 370 writing nothing.
        // Live record, live leaf.
        //
        // ab_sub CANNOT REACH THIS ONE AT ALL - $189E2 is substituted,
        // so the ROM's walk never runs and nothing enters rom3_18a1e,
        // which is why routines.rhai carries it as unreachable. This
        // oracle plants the shim rather than waiting to be called, so
        // being unreachable on the board does not put a routine beyond
        // comparison. It is the only instrument that reaches it.
        "name": "18A1E",
        "at": 0x18A1E,
        "port": "sis_textpos",
        "nargs": 1,
        "movie": "all_levels",
        "from": 1200,
        "probes": 60,
        "density": "record 0 live from frame 1140 to 13620",
    },
    #{
        // THE FOE PLANT, the third routine written off for want of a
        // window: 22 calls between frames 300 and 1628 in attract,
        // writing below the stack floor in none of them. It is also one
        // of the six ab_sub retired under drift, so until now nothing
        // on the board compared it at all - only diff_14c46's vectors.
        //
        // THE WINDOW WAS HUNTED, NOT GUESSED, and the first two guesses
        // were wrong. A call census over the played span found 230
        // calls - against attract's 22 - bunched rather than spread:
        //
        //   from 4200   1 call reached, 0 wrote     (a sparse stretch)
        //   from 5000   43 calls reached, 1 wrote   (level 3)
        //   from 2000   46 calls reached, 3 wrote   (level 1, kept)
        //
        // So THREE PROBES is what the recording actually supplies, and
        // the scan cap is not the binding constraint - the loop stops
        // when the next call is more than 300 frames away, which is
        // what ends all three of those windows. Writing is rare here
        // because a plant only writes when it finds a free slot to
        // plant into; the other 43 calls scan and find none.
        //
        // THREE IS STILL INFINITELY MORE THAN NONE. ab_sub retired this
        // one under drift and no window had ever been found where it
        // does anything, so until now diff_14c46's vectors were the
        // whole of its coverage and nothing compared it on the board at
        // all. Kept at 40 probes so a denser recording raises the count
        // without an edit.
        // AND IT IS SUBSTITUTED NOW, so this row compares our C against
        // Atari's rather than sitting dormant. It reads ONE probe where
        // the scan above found three: 17 of the window's calls write
        // nothing and 28 more are dropped for crossing a frame, which
        // the drop rule did not do when that scan was written. Arming
        // the level to 1 and planting a band move of (5, 6) at 9040
        // reads one as well, so this window is kept.
        //
        // THAT ONE PROBE IS A REMOVAL, measured rather than assumed. It
        // fails the row on the removal reading its two edges the other
        // way round and on the sweep not firing at all; it sees NOTHING
        // of the spawn arm, passing on a half-tile offset dropped, the
        // rate and the step swapped, the band pair read as a span, and
        // the spawn leaving the record dead. diff_14c46.rhai's three
        // vectors and test_actor.c's group R are what cover the spawn,
        // and a row that could not reach it is worth saying so about.
        "name": "14C46",
        "at": 0x14C46,
        "port": "sis_actor_spawn",
        "nargs": 2,
        "movie": "all_levels",
        "from": 2000,
        "probes": 40,
        "density": "3 of 46 calls write from frame 2000",
    },
    #{
        // THE LEVEL 5 RECORD WALK, and this oracle is the ONLY
        // instrument that can reach it. Its gate is the level word at
        // $400394 wanting 4, so it runs on level 5 and nowhere else:
        // attract never enters it, the diag menu never enters it, and
        // ab_sub drives from one or the other. There is no row for it
        // in routines.rhai and there cannot be one.
        //
        // The recording holds that level from frame 9020 to 13310 -
        // measured off the same word - and all nine type 7/8/9 records
        // are live together from about 9400. `from` is 9040, just
        // inside the transition.
        "name": "1912C",
        "at": 0x1912C,
        // THE CURSOR MOVED WITH ITS LIST, so it is TRANSLATED and not
        // subtracted: each mini record's +$1C names a list our image
        // carries, and the row still compares which list and how far in.
        // This routine takes no argument, so it names the nine records.
        "seqptr": [0x1C],
        "seqrecs": mini_recs(),
        "port": "sis_mini_tick",
        "nargs": 0,
        // TEETH-TESTED ON THE TYPE TEST, which is the arm worth
        // checking: `kind != 7` changed to `!= 8` fails 20 of the 60
        // probes, 89 bytes on one of them. So this window reaches the
        // three-way split and not just the counter.
        "movie": "all_levels",
        "from": 9040,
        "probes": 60,
        "density": "all 9 records live from about frame 9400",
    },
    #{
        // $1953E picks an enemy's facing animation from its kind and
        // the signs of its two velocities, writing seq_cur at +$1C.
        //
        // THE FIRST ROUTINE SUBSTITUTED THAT ATTRACT NEVER ENTERS, so
        // this row is not a supplement to an ab_sub row - it is the
        // only board instrument it has. ab_sub needs two builds on the
        // same frames and ab_cycles needs the same pairing, which a
        // played game cannot give; cost comes from cycles_planted.
        //
        // ONE LONG, WRITTEN OR NOT WRITTEN. Kind 6 and below returns
        // without touching the record ($1955C branches out), so a
        // probe on a type-7-or-below record writes nothing and is not
        // counted - the window has to reach kinds 8 and 9 for the
        // three-way velocity split to be exercised at all. Same window
        // as $1912C, whose row records all nine records live from
        // about frame 9400, and the same $28-stride array.
        // THE ROW WOKE UP STALE, naming sis_seqpick, which went to
        // old-ports/ with the rest. What it says above still holds and
        // was re-read against the new port rather than trusted: a kind
        // outside 7..9 writes nothing and is skipped as silent.
        "name": "1953E",
        "at": 0x1953E,
        // THE SAME CURSOR, TRANSLATED. This routine is handed the record
        // it works on, so seq_bases takes it from the argument and each
        // probe translates its own.
        "seqptr": [0x1C],
        "port": "sis_mini_face",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9040,
        "probes": 60,
        "density": "the nine mini records, live from about frame 9400",
    },
    // $18F46 HAS NO ROW, AND NOT FOR WANT OF TRYING. It is substituted
    // and it is movie-only - zero attract entries, eight or more under
    // the recording from frame 2115 - so this oracle was its only
    // candidate board instrument. Three windows were tried, at frames
    // 2110, 2100 and 9040, and none supplied a single call that writes:
    // the routine returns without touching anything whenever the (bank,
    // id) pair is not in the queue, and the one call the window did
    // catch crossed a frame and was dropped by the interrupt guard,
    // correctly.
    //
    // SO ITS COVERAGE IS tests/phosphor/diff_18f46.rhai AND THE HOST
    // SUITE, said plainly rather than dressed up with a row that would
    // report "ok: 0 probes". The shape of the substitution is not in
    // doubt - $18F52 and $18F70 load both addresses as immediates - but
    // nothing on the board compares it.
    #{
        // $285B0's award. The row and its note both predate the port
        // and said "the movie grants throughout", asking for 40
        // probes; substituting the routine woke it up and it found
        // TWO. Breakpoints on $285B0 over the all-levels recording put
        // calls at frames 2447 and 2647 and none in the 300 after
        // that, so awards land about every 200 frames and a window
        // reaches two of them. The count here is measured rather than
        // hoped for.
        //
        // THIS ORACLE SEES WHAT THE ab_sub ROW DECLARES PLUS THE REST.
        // That row declares +$BC, +$D4 and the +$68 pair; what it
        // cannot see is the score request byte outside the record,
        // which is below the stack floor and compared here. A wrong
        // bit in sis_score_add would be invisible to the other row.
        //
        // THE TWO PROBES CARRY DIFFERENT AWARDS, 10 and 3, which is
        // what makes two of them worth more than twenty of one: both
        // table lookups have to be right, and an index that was off by
        // a constant cannot agree with either. The gate prints the
        // arguments, which is how that was read rather than assumed.
        //
        // TEETH: adding one to the award number fails both probes, at
        // 4 bytes and 3. Both slots are slot 0 and both awards pay, so
        // the free awards and the second slot are groups G4 and G6 in
        // tests/test_score.c.
        "name": "285B0",
        "at": 0x285B0,
        "port": "sis_award",
        // THE AWARD ANIMATION IS A FRAME IN OUR IMAGE, and translating
        // it keeps the comparison: the row is handed the slot, so +$D4
        // is read from the argument and mapped back through
        // sis_frames_22386.
        "seqptr": [0xD4],
        "nargs": 2,
        "movie": "all_levels",
        "from": 1100,
        "probes": 2,
        "density": "2 probes, awards 10 and 3, about 200 frames apart",
    },
    #{
        // $1778E publishes a record's point to the display pair and
        // packs the scroll long into the record's own +$28. Movie-only,
        // from frame 5099 - the acid records it runs on are a level-3
        // thing and attract never gets there.
        //
        // THREE WRITES AND ALL THREE ARE WITNESSED: the two display
        // words at sis_dispblock +$26 and +$28, and the long at the
        // record's +$28. The first two are outside the record, so an
        // argument-relative witness alone would miss them - which is
        // exactly what this oracle covers that a routines.rhai row
        // would not.
        "name": "1778E",
        "at": 0x1778E,
        "port": "sis_project",
        "nargs": 1,
        "movie": "all_levels",
        "from": 5080,
        "probes": 40,
        "density": "acid records live on level 3, from about frame 5099",
    },
    #{
        // The acid mover and its stepper. Same window and same records
        // as $1778E above - $1725A calls all three on one acid tick.
        //
        // THE STEPPER IS WHERE THE WRITES ARE: it sets both velocity
        // longs, the sequence head and cursor, the counter and the
        // limit. The mover's own write is conditional - it only
        // advances `def_cur` when the record has ARRIVED at its target
        // tile - so a window where nothing arrives would make that row
        // vacuous, and the probe count is what says whether it did.
        "name": "1D242",
        "at": 0x1D242,
        "port": "sis_acid_move",
        "nargs": 1,
        "movie": "all_levels",
        "from": 5080,
        // THE TWO SEQUENCE POINTERS ARE EXCEPTED, one range per acid
        // record covering +$3A and +$3E. This routine is the one that
        // plants them: it picks one of four frame scripts from the sign
        // of the step, and our own .rodata carries all four, so the ROM
        // writes $020EA4 where we write $040510 - the same sequence out
        // of a different copy. Six bytes a record, and every finding
        // this row had was one.
        //
        // WHAT COVERS THEM INSTEAD: diff_1d242 compares the planted
        // long against the SYMBOL for all four arms, so the choice is
        // asserted exactly where this row stops looking. Excepting the
        // pointer is not excepting the choice.
        "except": [[0x4014BC, 0x4014C4], [0x4014FE, 0x401506],
                   [0x401540, 0x401548], [0x401582, 0x40158A],
                   [0x4015C4, 0x4015CC], [0x401606, 0x40160E],
                   [0x401648, 0x401650]],
        "probes": 40,
        "density": "the seven acid records, live on level 3",
    },
    #{
        // The marble re-target, and the first row to take the longer
        // recording. ATTRACT NEVER ENTERS IT: the census reports none
        // in the demo and six across the 15457-frame playthrough.
        //
        // SIX CALLS IS NOT A SIX-PROBE WINDOW, and this row asked for
        // six from frame 1590 and collected ONE. The scan gives up
        // after `run_until(..., 300)` misses, and the six entries are
        // at frames 1595, 2027, 6222, 6280, 6518 and 12764 - measured
        // on Atari's chips with the movie, which is what this harness
        // runs. The first gap is 432 frames, so the scan took call one
        // and stopped. Only 6222, 6280 and 6518 sit inside the budget,
        // at 58 and 238 apart, so `from` is 6215 and three is the
        // ceiling a single row can reach. A count of calls in a
        // recording is not a count of probes a window will yield.
        //
        // Three writes a call, all inside the marble record: the mode
        // byte at +$1A, the $70000 long at +$68, and path at +$6E from
        // sis_nearest, which this reaches through the SAME
        // substitution - $15D10's call site is patched too, so the row
        // witnesses both ports at once.
        "name": "160D4",
        "at": 0x160D4,
        "port": "sis_retarget",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 6215,
        "probes": 3,
        "density": "attract none; 1595, 2027, 6222, 6280, 6518, 12764",
    },
    #{
        "name": "1D1EC",
        "at": 0x1D1EC,
        "port": "sis_acid_walk",
        "nargs": 1,
        "movie": "all_levels",
        "from": 5080,
        // THE TWO SEQUENCE POINTERS ARE EXCEPTED, one range per acid
        // record covering +$3A and +$3E. $1D242 plants the address of
        // one of four frame scripts in both, and our own .rodata
        // carries all four, so the ROM writes $020EA4 where we write
        // $040510 - the same sequence out of a different copy. Six
        // bytes a record, and every finding both rows had was one.
        //
        // WHAT COVERS THEM INSTEAD: diff_1d1ec and diff_1d242 compare
        // the planted long against the SYMBOL, so which of the four an
        // arm picks is asserted exactly where this row stops looking.
        // Excepting the pointer is not excepting the choice.
        "except": [[0x4014BC, 0x4014C4], [0x4014FE, 0x401506],
                   [0x401540, 0x401548], [0x401582, 0x40158A],
                   [0x4015C4, 0x4015CC], [0x401606, 0x40160E],
                   [0x401648, 0x401650]],
        "probes": 40,
        "density": "same tick as the stepper; it calls it",
    },
    #{
        // $28232, the fraction banner. ADDED TO LOCALISE A DIVERGENCE
        // $28624's row could only point at, and it did so in one run.
        // That row declares three cells and saw sis_textdesc's first
        // word come out $211C under Atari and $0302 under ours, which
        // says something is wrong and not what. This compares every
        // write below the stack floor, and the first run showed the
        // ROM writing SIX BYTES WE DID NOT - $40041C, $400422 and
        // $4006D0 - with $40041C holding sis_28e3c's own (0x21, 0x1C)
        // arguments. Two descriptors, one per text call, where the port
        // shared one `tb`. src/slots.c has it.
        //
        // KEPT AFTER THE FIX, because three declared cells plus a
        // neighbour's three could not see this and every-write could.
        //
        // Dense in attract - 313 calls by frame 1001 - so no movie.
        "name": "28232",
        "at": 0x28232,
        "port": "sis_28232",
        "nargs": 0,
        "from": 400,
        "probes": 40,
        "density": "313 calls by frame 1001, from a census",
    },
    #{
        // $1365C, the region-crossing detector, from a played game:
        // attract reaches it but a recording crosses far more
        // boundaries, and every arm it has is downstream of a crossing.
        //
        // THE FINISH ARM IS WHAT THIS ROW IS FOR. diff_1365c asserts
        // the region byte and nothing else, so the palette push, the
        // award, the two position longs, the countdown and the cue are
        // all outside it; this compares every write below the stack
        // floor and picks them up.
        //
        // TWENTY PROBES AND NOT FORTY, AND THE REASON IS $13966'S. At
        // 40 the window reaches frames where a mode 4 drive record of
        // flavor $0B or $0D goes through $13966's script plant, and
        // that plant writes SIS_OFF(sis_script_scr0b): OUR copy of the
        // stream, at an address that is not $1D766. Three probes then
        // differ in drive records 2, 3 and 4 at +$37, which is the low
        // three bytes of the cursor, with the ROM holding $0001D772 and
        // ours $000380FE.
        //
        // THAT IS $13966'S DIVERGENCE AND NOT THIS ROUTINE'S, and its
        // own row says in as many words that it never reaches the
        // script plant and that "a window that reaches one would be
        // worth finding". This is that window. $1365C plants Atari's
        // own $1D752 and $1D798 instead, so its arm agrees; the
        // oracle has no way to exclude a range, only `also` to add
        // one, so the row stops short of the plant and
        // project-sisyphus-az3t carries the finding.
        "name": "1365C",
        "at": 0x1365C,
        "port": "sis_region_update",
        // THE AWARD ANIMATION AGAIN, slot 0's +$D4: this row is handed
        // the slot, so the field translates from the argument. Before
        // this, probe 13 read three bytes of Atari's frame against ours.
        "seqptr": [0xD4],
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 1200,
        "probes": 20,
        "density": "every tile change on a played course",
    },
    #{
        // $1C676, the support scan. It writes thirteen cells on every
        // call, the normalization pass alone touching all eight
        // heights, so there is no quiet arm.
        //
        // WHAT THIS REACHES THAT THE A/B ROW CANNOT. That row's own
        // note says warmup 530 is where the grid takes the shape
        // [$3FE8, 0, 0, $3FE8, ...] and the branches fire, and that it
        // cannot be used there because by then the two runs are ONE
        // CALL APART: the routine chases state in fixed cells rather
        // than being handed it, so `before` has nothing to re-pair.
        // PLANTING HAS NO PHASE. This row runs the branches on real
        // terrain for that reason, which is the gap between a window
        // that must agree on timing and one that stages its own input.
        "name": "1C676",
        "at": 0x1C676,
        "port": "sis_support_scan",
        "nargs": 0,
        "movie": "full_playthrough",
        "from": 1200,
        "probes": 30,
        "density": "every frame a record is stepped",
    },
    #{
        // $1CD00, the plane collision. A PLAYED GAME IS THE ONLY WAY IN:
        // the eight call sites are all in $29CCE, which attract never
        // enters, so neither ab_sub nor ab_cycles can hold a row and
        // this and cycles_planted are the board's whole account of it.
        //
        // ONE PROBE, AND THAT IS THE WINDOW'S OWN NUMBER. The marble is
        // close enough to a plane to resolve against it rarely: raising
        // the ceiling to 30 reads 38 calls here and still collects one,
        // the other 37 walking their list and writing nothing. At a
        // ceiling of 1 the scan stops as soon as it has the probe and
        // reports 7 quiet calls, so that is the figure a passing run
        // prints. The number was measured rather than guessed, and
        // eight windows were tried (2050, 2054, 2055, 2056, 2060, 4190,
        // 4200, 4210) before settling: each of them supplies exactly
        // one writing call, and the other five tried across the
        // recording supply NONE and fail the gate outright, which is
        // what a vacuous window should do. A ceiling of 30 would have
        // reported "ok" on all of them while covering one call.
        //
        // WHAT THE 84 VECTORS IN diff_1cd00 CANNOT DO. They stage the
        // planes in ROM and the points in the cells, so every one is a
        // geometry we chose. This is Atari's own plane list, the
        // player's own position, and the writes compared below the
        // stack floor rather than at the six longs a vector reads back.
        "name": "1CD00",
        "at": 0x1CD00,
        "port": "sis_plane_hit",
        "nargs": 3,
        "movie": "full_playthrough",
        "from": 2055,
        "probes": 1,
        "density": "1 writing call in 38, from frame 2055",
    },
    #{
        // $25DF6, the slope push. Every call writes: the two gradient
        // cells when either is steep, and the velocity pair always, so
        // there is no quiet arm and no window where it reports nothing.
        //
        // A PLAYED GAME, because the gradients have to be a real
        // slope's. A planted call would run anywhere, but the values
        // $1CC62 leaves in the pair on a course are what the ROM's own
        // arithmetic was written for, and a staged pair is what
        // diff_25df6 already compares.
        "name": "25DF6",
        "at": 0x25DF6,
        "port": "sis_slope_push",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 1200,
        "probes": 30,
        "density": "every frame a player slot is stepped",
    },
    #{
        // $1BC88, marble against marble. A played game is the only
        // thing that puts two records close enough to hit, so the
        // movie is full_playthrough: attract never has a player to
        // collide with, and the two marble records only take part on
        // the odd levels.
        //
        // WHAT IT COMPARES THAT THE DIFFERENTIAL CANNOT. diff_1bc88
        // stages the four records and reads them back, so it sees the
        // pair; this sees the CUE and the squash, which reach the
        // sound driver, $15BD0 and $25BAE, and it sees them against
        // positions the game actually produced rather than ones picked
        // to straddle a limit.
        //
        // THE WINDOW IS WHERE THE FIRST COLLISION IS, and it was found
        // rather than guessed: a breakpoint at $1BDCC, the `moveq #1,D7`
        // that records a hit, first fires at frame 6223 of this
        // recording. At 1200 the row reported 2000 calls that wrote
        // nothing, which is the honest reading of a window where no two
        // records are ever within six tiles.
        //
        // TWO PROBES IS THE WHOLE SUPPLY AND THE ROW SAYS SO. The same
        // breakpoint fires at 6223 and 6281 and then not again through
        // 8280, so asking for thirty collects two: this recording holds
        // two collisions and a bigger number would not find a third.
        // They are real probes rather than a vacuous pass, both writing
        // and both compared, but two is thin, and tests/test_bump.c
        // exists because of it: the cue, the push table's far entries
        // and the stun's guard are host cases for want of a board
        // window that reaches them more than twice.
        "name": "1BC88",
        "at": 0x1BC88,
        "port": "sis_marble_bump",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 6200,
        "probes": 30,
        "density": "every frame a moving record is republished",
    },
    #{
        // $1844A, the level 4 wave driver. Gated on the level word
        // holding 3 AND the arm byte at $400760, so attract never
        // enters it and no row in routines.rhai can reach it.
        //
        // THIS ROW NEEDS NO ARM AND THE PLANTED CYCLE ROW DOES, which
        // is worth writing down because the difference is not obvious.
        // That row plants from ONE frame, and at 6200 the latch is
        // clear: it read 205 cycles, two gates and an `rts`, until a
        // poke was added. This row replays the recording, which puts a
        // marble in region 4 or 5 and lets the game set the latch
        // itself. MEASURED: an arm added here changed neither the probe
        // count nor the 402 calls that write nothing, so it was taken
        // out again rather than left in looking useful.
        "name": "1844A",
        "at": 0x1844A,
        "port": "sis_enemy_tick",
        // THE ENEMY SEQUENCE CURSOR, +$8 in each record. The routine
        // sweeps them and takes no argument, so the row names the
        // records the way the actor sweeper does.
        "seqptr": [0x8],
        "seqrecs": enemy_recs(),
        "nargs": 0,
        "movie": "all_levels",
        "from": 6200,
        "probes": 40,
        "density": "level 4 runs frames 6160 to 9020",
    },
    #{
        // $1BAB2, THE PUBLISH ENTRY, AND IT WENT UNCOVERED BY BEING
        // SUBSTITUTED. Its ab_sub row lasted one commit: $1B9CC is one
        // of its callers and was substituted next, so the two builds
        // stopped seeing the same calls and the row mis-paired rather
        // than failing - routines.rhai carries that story under
        // "partial entry theft". This oracle does not care: it plants
        // both sides from one snapshot, so a caller's migration cannot
        // shift a window it does not have.
        //
        // EVERYTHING IT WRITES IS INSIDE THE COMPARED BAND. The three
        // publish words and the quantize's five live at $400690
        // through $4006A2, far below the $401B00 floor, so the
        // every-write comparison sees the whole effect rather than the
        // eight cells the ab_sub row had to name.
        //
        // THE REBUILD IS THE EXCEPTION AND IT IS DELIBERATE. When the
        // quantize moves the tile, sis_rcaba rewrites sixteen words
        // from $401C28 - ABOVE the floor, so those bytes are outside
        // this comparison too. A probe where the rebuild fired still
        // compares the publish cells correctly; it just cannot see the
        // heights. That is the same fact the $1CABA note above records,
        // reached from the other side: substituting this routine took
        // $1CABA's last Atari caller and retired its ab_sub row, so the
        // height block now has no instrument at all.
        // TEETH-TESTED ON THE NORM WORD: adding 1 to what it publishes
        // to pub.norm fails ALL SIXTY probes and names $400694 and the
        // byte after it. A one-word error in the middle of three is the
        // kind the withdrawn ab_sub row would also have caught; the
        // point of running it was that this row catches it without
        // naming a cell.
        "name": "1BAB2",
        "at": 0x1BAB2,
        "port": "sis_query_point",
        "nargs": 1,
        "from": 370,
        "probes": 60,
        "density": "60 calls by frame 406, from its withdrawn ab_sub row",
    },
    #{
        // $1B9CC, THE PROJECTION AND ITS HISTORY. It keeps its ab_sub
        // row, unlike most of its neighbors here, so this is a second
        // instrument rather than the only one - and it is the better of
        // the two, because the every-write comparison covers the five
        // published cells and the tile pair WITHOUT the row having to
        // name them in `after`.
        //
        // IT CALLS $1BAB2, WHOSE WRITES ARE ALSO BELOW THE FLOOR, so a
        // probe here compares the publish as well as the history: this
        // row cannot tell a fault in the projection from one in the
        // query it wraps, and does not have to. What it adds over the
        // ab_sub row is the rebuild's absence - $1CABA's sixteen words
        // from $401C28 sit ABOVE the $401B00 floor, same as for the
        // $1BAB2 row above, so a probe whose tile moved still compares
        // the rest correctly and simply cannot see the heights.
        //
        // FROM 370 AND NOT 600. The ab_sub row had to start past
        // $259B4's call because that call is invisible on one side;
        // planting does not pair, so the early window is free here and
        // reaches the level setup the other one steps over.
        "name": "1B9CC",
        "at": 0x1B9CC,
        "port": "sis_screen_track",
        "nargs": 2,
        "from": 370,
        "probes": 60,
        "density": "60 calls by frame 494, measured off the ab_sub row",
    },
    #{
        // $1BB08, THE PUBLISH WITHOUT THE REFILL, and its warmup is the
        // whole reason this row reads the way it does.
        //
        // IT IS NOT CALLED WHERE ITS SIBLING IS. $1BAB2 publishes about
        // seven times a frame from frame 375 on; $1BB08 is not entered
        // ONCE in the first 1200 frames of attract. A breakpoint on its
        // seven JSR sites first stops at frame 2447, at $14CFC, and
        // after that it arrives in bursts of one or two every sixteen
        // frames or so. A row warmed to $1BAB2's 370 would plant a call
        // the ROM never makes there.
        //
        // TWO EARLIER MEASUREMENTS OF THIS SAID "NEVER", and both were
        // the instrument rather than the routine. Watching reads at
        // $1BB08 reports a hit every time $1BAB2 runs: the 68010
        // prefetches past its `rts` at $1BB06 and fetches this entry,
        // from pc $1BB02, without executing it. Watching writes to
        // $400690 is sound - $1BB08's store is at pc $1BB10 - but 420
        // frames of attract is short of the first call by two thousand.
        //
        // A THIRD ROUTINE WRITES THE SAME CELL. $150E8 republishes
        // $400690 twice a frame with the same values this routine
        // leaves, so a row that watched a window around the call could
        // credit it with writes it did not make. This oracle plants the
        // call from a snapshot and compares only what the call itself
        // writes, which is why it is the right shape here.
        //
        // WHAT IT PROVES, AND WHAT IT CANNOT. Seven instructions, no
        // branches, so there is no arm for a window to miss and nothing
        // reachability can hide: every entry publishes and quantizes.
        // The variety is in the input, and the two calls in frame 2447
        // carry different ones ($19C and $16C). What a divergence here
        // names is the pair of stores at +$C and +$10 and the five
        // cells the quantize leaves; that it does NOT write the norm or
        // refill the grid is $1BAB2's difference and stays with the
        // host test, which has a case per omission.
        "name": "1BB08",
        "at": 0x1BB08,
        "port": "sis_publish_point",
        "nargs": 1,
        "from": 2440,
        "probes": 12,
        "density": "first call frame 2447 at $14CFC; bursts of 1-2 every ~16 frames",
    },
    #{
        // $1BB50, THE QUANTIZE, and it is ours again.
        //
        // IT HAS NO ab_sub ROW, which is entry theft and the reason is
        // worth keeping because the shape recurs. Its caller $1BAB2 is
        // substituted, so in ROM3 that caller reaches sis_quantize as
        // an ordinary C call inside one translation unit and never
        // enters rom3_1bb50 at all. The ROM's other callers still do,
        // so the shim IS entered - this is the partial form, where both
        // sides run and count DIFFERENT calls. $1BAB2 makes 60 calls in
        // the window it was measured over, so the two populations would
        // be nowhere near each other.
        //
        // THAT IS WHAT THIS ROW IS FOR. It plants the call from the
        // ROM's own snapshot, so the population question does not
        // arise: both sides enter the same routine with the same input
        // because the input is written in, not waited for.
        //
        // NO ARGUMENTS, which makes the comparison total: all seven
        // cells are instruction literals in the display block, so
        // there is no frame to read and every byte it touches is below
        // the floor.
        //
        // SIXTY PROBES, AND THE DEPTH IS NOT PADDING. Teeth-tested by
        // inverting the slope comparison to `<=`, which failed probes
        // 36 THROUGH 59 and none before them: in the first 36 the
        // sub-tile pair is EQUAL, where `>=` and `<=` give the same
        // answer, because the marble is resting on a tile corner. A row
        // that stopped at 35 probes would have agreed with an inverted
        // comparison, however many calls it compared. That is the
        // vacuous-window shape arriving through probe COUNT rather than
        // through the choice of cells.
        "name": "1BB50",
        "at": 0x1BB50,
        "port": "sis_quantize",
        "nargs": 0,
        "from": 370,
        "probes": 60,
        "density": "first fire frame 374; 29 of 40 calls moved the block",
    },
    #{
        // $1CABA, THE HEIGHT WALKER, and the row two earlier notes in
        // this file said could not exist. They were right that the band
        // above $401B00 cannot be compared generally and wrong that this
        // routine therefore has no instrument: a spill only matters if
        // it happens INSIDE the window, and $1CABA calls nothing. Its
        // own frame is a movem of eleven registers at the game's A7
        // around $401D0C, 220 bytes above the block; the $286EE spill
        // that set the floor happens in a different routine at a
        // different time, which no $1CABA window contains.
        //
        // SO THE BLOCK IS NAMED BACK IN, for this row only. $401C28
        // through $401C48 is sis_heightgrid whole - four tiles of four
        // corner words, written in the order 0, 2, 1, 3 - and it is the
        // routine's ENTIRE output, which is why without it the row
        // reported calls that "wrote nothing" and why with it the row
        // compares everything the routine is for.
        //
        // IT IS THE ONLY CHECK ON WHAT THE BOARD RUNS. src/heightfield.c
        // compiles to 68010 assembly under __m68k__ and to C everywhere
        // else, so test_heightfield exercises the specification and not
        // the port. Every other routine here has a host test standing
        // behind its row; this one has the row standing alone.
        //
        // TEETH-TESTED, and it has to be, because that is the whole
        // argument above: breaking the flat arm's bias by one fails
        // every probe and names bytes in $401C28..$401C48. The planted
        // and observed sides disagreeing about a stack spill would have
        // shown as a failure on the UNBROKEN build, and does not.
        "name": "1CABA",
        "at": 0x1CABA,
        "port": "sis_refill_grid",
        "nargs": 0,
        "movie": "all_levels",
        "from": 7000,
        "probes": 60,
        "also": [[0x401C28, 0x401C48]],
        "density": "60 of 60 calls write; frame 7000 reaches four of the five class arms",
    },
    #{
        // $1CC62, THE GROUND INTERPOLATION, and the first row here whose
        // answer is a long. $25A56 stores D0 straight into a record's
        // `ground`, which is a 16.16 fixed point whose high word is the
        // corner height; comparing a word would agree on every height
        // the game ever stands on and notice only the remainder. Hence
        // answer_bits.
        //
        // THE GRID BAND IS NAMED BACK IN FOR THE SAME REASON AS $1CABA's
        // ROW, not a different one: with a set flag this routine CALLS
        // $1CABA, so sis_heightgrid is part of its output too. Leaving
        // `also` off would compare the two gradient cells and the answer
        // while the sixteen words the rebuild wrote went unexamined.
        //
        // The two gradients at $4006A4 and $4006A6 need no help: they
        // are below the stack floor and so are compared already. They
        // are also the reason this row has writes to compare at all on
        // a call that does not rebuild.
        //
        // FRAME 1600 AND NOT $1CABA's 7000, AND THE TEETH TEST IS WHY.
        // Borrowing the walker's window looked obvious - this routine
        // calls it - and produced a row that caught the rebuild flag and
        // the answer's high word while MISSING the two slope arms
        // swapped, the two axes crossed, and the gradient sum shifted 16
        // instead of 13. The answer said so on its face: $3FAC0000, low
        // word zero, on every probe. At 7000 the marble rests flat on a
        // tile corner, so all four gradients are zero and the arms are
        // indistinguishable however wrong either is.
        //
        // What a probe needs is a nonzero gradient AND a sub-tile offset
        // for it to multiply. A 32-block scan of all_levels at
        // 400-frame spacing, counting both per call, found that only at
        // 1200, 1600, 2400, 2800, 5600, 8800 and 12800 - most of the
        // game is flat - and only 1600 and 8800 have BOTH gradients
        // nonzero. 1600 is the stronger of those and is where the row
        // sits. Its scan: 24 calls, 22 with a nonzero sub_x, 23 with a
        // nonzero sub_y, 15 taking the slope-nonzero arm and 9 the
        // other, 12 calls with each gradient nonzero, 23 of 24
        // productive. With it the three breaks above all fail the row.
        "name": "1CC62",
        "at": 0x1CC62,
        "port": "sis_ground",
        "nargs": 1,
        "answer": true,
        "answer_bits": 32,
        "movie": "all_levels",
        "from": 1600,
        "probes": 60,
        "also": [[0x401C28, 0x401C48]],
        "density": "24 sampled calls at 1600: 23 productive, both slope arms, both gradients nonzero on 12 each",
    },
    #{
        // $1605C, the marble mode set.
        //
        // FRAME 1700 AND NOT 690, AND `make census` IS WHY. The first
        // attempt borrowed $160F6's window above on the reasoning that
        // a neighbouring address works the same records - and found no
        // call at all, because $1605C is not entered until frame 1678.
        // Guessing a window from a sibling's is how three candidates
        // were lost before the census was asked instead:
        //
        //   make census MAME_ROMS=... MOVIE=<all-levels> FRAMES=13300 \
        //     ONLY=1605C,1973C,...
        //
        // prints a first-entry frame and a hit count per routine, and
        // every `from` here should start from one.
        //
        // AND THE FRAME IS THE RECORDING'S, NOT ATTRACT'S. The second
        // attempt kept 1700 and still found nothing, because a row with
        // no `movie` warms through attract while the census above was
        // replaying all_levels - two different timelines with the same
        // frame numbers. A `from` taken from a census has to come with
        // the `movie` that census was run against.
        //
        // THREE CANDIDATES STOOD HERE AND WERE WITHDRAWN, each measured
        // rather than assumed, and none of them a dead end:
        //
        //   $1BBAA  the slot-loop guard. Entered freely but writes only
        //           when the flag at $40076C is armed: 373 calls in
        //           attract from frame 370 and 1679 in a played game
        //           from 4200, none of them writing.
        //   $14966  the foe tick, the same shape - 376 calls from frame
        //           2000 and 2000 from 9040, none writing, because its
        //           catch scan is rare.
        //   $1973C  sis_seek. NOT A DENSITY PROBLEM BUT A WINDOW ONE:
        //           the census puts its first entry at 9620, where the
        //           two family rows below are entered from 9183. A
        //           sibling's window is not inheritable, because which
        //           records the walk dispatches to depends on what they
        //           are doing.
        //   $19D94  sis_holes, THE HOLE TRIGGER, and the answer here is
        //           NO WINDOW EXISTS IN EITHER RECORDING - not that one
        //           has not been found. A breakpoint on $19DFC, the
        //           `move.b #2,(0x1a,A3)` the arm opens with, runs the
        //           whole of all_levels and the whole of
        //           full_playthrough, 18000 frames each, and never
        //           stops. The marble does not fall in one of these
        //           holes in either playthrough, so the only thing a
        //           row could witness is ten status tests returning.
        //           Its coverage is diff_19d94.rhai's 40 staged vectors
        //           and the host suite; cycles_planted costs the live
        //           walk from 10800, where the array is planted.
        //           DO NOT RE-RUN THOSE TWO SCANS: ten minutes each.
        //
        // The first two need a window found by WATCHING the gate cell,
        // which the census cannot answer - it reports entries, not
        // writes. That is separate work from adding a row, and the
        // measured `density` on every row here exists so that it only
        // has to be done once.
        "name": "1605C",
        "at": 0x1605C,
        "port": "sis_mode_dispatch",
        "nargs": 1,
        "movie": "all_levels",
        "from": 1700,
        "probes": 40,
        "density": "20 probes from frame 1700; 3 calls wrote nothing",
    },
    #{
        // $194BA and $19692, two of the nine type 7/8/9 movement
        // routines $1912C dispatches. That walk already has a row
        // above and runs only on level 5, so these inherit its window
        // and its reasoning: the recording holds the level from frame
        // 9020 and all nine records are live together from about 9400.
        //
        // THEY ARE REACHED HERE, NOT PLANTED. cycles_planted costs all
        // nine by planting a record pointer at T789_REC, which needs no
        // reach at all; this oracle runs until Atari's own entry and
        // reads the argument the game actually passed. So a row here
        // proves something the cost row cannot - that the dispatch
        // arrives with the record the ROM chose.
        //
        // The records are at $401890 on a $28 stride, nine of them
        // ending at $4019F7, so the whole array is below the floor.
        //
        // THREE OF THE NINE CAN NEVER HAVE A ROW HERE, and the shim
        // signatures say which: $1937C, $193D8 and $19460 answer
        // int32_t where the other six are void. $1937C is sis_collide
        // and its port takes a `const struct sis_mini_rec *` - it
        // provably writes nothing, so an oracle that compares writes
        // has nothing to compare. Measured before that was understood:
        // 26 calls at frame 9400, every one either spanning a frame or
        // writing nothing. cycles_planted costs them and routines.rhai
        // can witness their answer; this gate cannot and should not
        // try.
        // $194BA IS OURS NOW, and it is not a movement routine. The
        // paragraph above counted it among the nine $1912C dispatches,
        // which is where it is CALLED from; what it does is dispatch
        // again, on the record's own mode. Modes 0 and 1 each run an
        // ordered pair of the routines above, mode 2 plants a sequence
        // by kind, and nothing else does anything. mini.c carries the
        // reading, and the port is sis_mini_anim rather than the
        // sis_194ba this row named while that port sat in old-ports/.
        //
        // WHAT THE WINDOW REACHES IS THE PAIR. The first call once the
        // level is held is $1912C's at frame 9619 with record 0 in mode
        // 0, so these probes are mostly mode 0: $1960E and $1953E are
        // still Atari's and are entered through romcall.h from both
        // sides, which makes the comparison one of whether our dispatch
        // hands them the same record in the same order.
        "name": "194BA",
        "at": 0x194BA,
        "port": "sis_mini_anim",
        // THE MINI CURSOR, +$1C, handed the record it advances: the same
        // field $1912C and $1953E write, and all forty of this row's
        // findings were that one pointer.
        "seqptr": [0x1C],
        "nargs": 1,
        "movie": "all_levels",
        "from": 9040,
        "probes": 40,
        // TEETH, AND THEY WERE EARNED THE HARD WAY: this row failed on
        // probe 35 with the head still Atari's, for 13 bytes, and the
        // finding is written up in mini.c. With both routines ours it
        // agrees 40 for 40, and inverting the dispatch's pair order
        // fails host group S1.
        "density": "40 probes from frame 9040, all writing",
    },
    #{
        // $1960E, mode 0's head, which lands with the dispatch above it
        // and for its sake: see mini.c. Same window and the same
        // reasoning as $194BA, and the two rows are not redundant - this
        // one plants the head directly, so its probes carry the record
        // states the dispatch happened to be holding rather than only
        // those the mode 0 arm reached.
        "name": "1960E",
        "at": 0x1960E,
        "port": "sis_mini_mode0",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9040,
        "probes": 40,
        "density": "40 probes from frame 9040, all writing",
    },
    #{
        // The heading search, 8225 ROM cycles: most of what mode 0's
        // head costs is here, because each attempt calls $19976 and
        // $1937C and $1937C walks the terrain.
        //
        // ITS TWO SILENT CALLS ARE THE ENTRY TEST. A record already
        // stopped carries $10 in the heading byte and $1969A returns
        // before the position is even saved, so those probes write
        // nothing and the engine drops them.
        //
        // THE ROW WOKE UP NAMING sis_retry12, which went to old-ports/.
        "name": "19692",
        "at": 0x19692,
        "port": "sis_mini_steer",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9040,
        "probes": 40,
        "density": "40 probes from frame 9040; 2 calls wrote nothing",
    },
    #{
        // $198BC, the turn. NOT ITS SIBLING'S WINDOW, which is the whole
        // story of the row: 9040 covers $19692 because that is mode 0's
        // tail and the records are in mode 0 there, and it reported NO
        // CALL THAT WRITES for this one. $198BC hangs off $1973C, mode
        // 1's head, so it runs where the chase runs: from 9621.
        //
        // WHAT IT WRITES IS THE HEADING AND THE VELOCITY, and nothing
        // else survives the call: the position goes back where it came
        // from on every exit, so a port that left the probe's position
        // behind shows up here as a write the ROM does not make rather
        // than as a value that differs.
        "name": "198BC",
        "at": 0x198BC,
        "port": "sis_mini_turn",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9600,
        "probes": 40,
        "density": "40 probes from 9600, every one of them writing",
    },
    #{
        // Mode 1's head, the chase. Its own writes are one byte, the
        // heading, but the comparison reaches a great deal further than
        // that: $198BC runs below it on both sides and steps the record
        // from whatever heading the chase chose, so a chase that picked
        // the wrong slot shows up as a different position and velocity
        // pair rather than as one byte.
        //
        // THE WALK IS WHAT THIS ROW IS FOR. The host groups drive the
        // slot array themselves, two slots at offsets they chose; this
        // is the only check that reads it against the array the game
        // actually holds, where both marbles are live and moving.
        // ITS WINDOW IS NOT THE FAMILY'S. Every other row here starts
        // at 9040; this one cannot, because mode 1 does not run there.
        // Breakpointing the entry put the first call at frame 9621 and
        // the next four frames later, which is 581 frames past a scan
        // that gives up after 300: from 9040 this row reported "no
        // probe ran" rather than a divergence, and the figure in it was
        // a guess carried over from $1953E's row.
        // The script interpreter, on the playthrough. $13966's row above
        // reaches this routine as a CALLEE and says so; this is the
        // routine itself.
        //
        // IT STARTS EARLY AND COMES IN BURSTS. A breakpoint on the entry
        // reads the first call at frame 173 and a second 2,428 cycles
        // later in the same frame, which is $13068 walking the drive
        // records and handing several of them on at once.
        //
        // EIGHTEEN IS WHAT THE SCAN REACHES, not a number chosen: after
        // those the next call is more than the scan's 300 frames away
        // and the walk ends. A window at 6000, in the middle of the
        // playthrough, reads THREE, so the early frames are where this
        // routine runs and asking for forty would only have reported
        // eighteen under a figure that was never measured.
        //
        // WHICH OPCODES A WINDOW REACHES IS THE SCRIPTS' BUSINESS, and
        // the scripts are ROM data: a window cannot be asked for a loop
        // with a zero count or a region branch with a slot one region
        // ahead. Group A through L in tests/test_script.c are what cover
        // all nineteen arms; this row is what says the ones the game
        // actually runs leave the board as Atari's does.
        //
        // AND THE ARM IT REACHES IS THE WAIT, on all eighteen. Adding one
        // to opcode 3's operand reads 18 findings of one byte each;
        // pointing opcode 1 at the wrong sequence reads NONE, so no probe
        // in this window starts a move. The host groups are where that
        // arm is pinned, which is what the paragraph above is about.
        // $12886, THE SCREEN-EDGE CORRECTION. It has this row because
        // its A/B row cannot run: gcc inlines the sixteen bytes at
        // their one call site, so no call exists for a row to watch,
        // while planting the entry reaches our shim through the JMP
        // and is indifferent to what the caller did. routines.rhai
        // carries the long version.
        //
        // ATTRACT DRIVES IT, from frame 536 by the census, which is
        // why there is no movie key here.
        //
        // ONE PROBE, AND THE MOVIE DOES NOT HELP: all_levels from
        // frame 300 reports "no probe ran", because the marble is not
        // at a view limit there. Attract's single call is the window
        // on hand, and it is not vacuous - the two longs at that call
        // are $1FD40 and $10F91, so the exchange is visible. The five
        // vectors in diff_12886 carry the rest, which for four
        // instructions is the whole of it. Before widening this,
        // census the movie for a frame that calls $12886 rather than
        // guessing one.
        "name": "12886",
        "at": 0x12886,
        "port": "sis_swap_vel",
        "nargs": 1,
        "from": 520,
        "probes": 1,
        "density": "the marble at the view's left or right limit",
    },
    #{
        "name": "12896",
        "at": 0x12896,
        // +$3E, +$42, +$46 and +$4A: anim, anim_shown and the two the
        // $0C and $0D arms load. Every one holds a frame list, and the
        // lists this routine loads are ours.
        "seqptr": [0x3E, 0x42, 0x46, 0x4A],
        "port": "sis_script_run",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 170,
        "probes": 18,
        "density": "bursts from frame 173, then the scan runs out",
    },
    #{
        // The actor state machine, planted where $14966 itself is
        // planted. The records are live from frame 179 of the movie and
        // attract never drives the actor table at all, which is the
        // same reason $14966's own rows are on this recording.
        //
        // WHICH ARMS A WINDOW REACHES IS NOT CHOSEN HERE. The walk is
        // what the game spends its time in, so most probes are modes 0
        // and 3; the host groups are what cover the other five, and the
        // comment on group N says so rather than this row pretending to.
        //
        // THE TEETH SAY WHICH HALF IS WHICH. Shifting the cell by 18
        // instead of 19 reads 16 findings over the 40, which is the walk
        // under this window; reading `next` as unsigned reads NONE, the
        // paths here never stepping backwards, and group N5 is what
        // covers that byte's sign.
        "name": "15148",
        "at": 0x15148,
        // +$58 and +$5C, the two sequence pointers. See SEQ_ROM_ADDRS.
        "seqptr": [0x58, 0x5C],
        "port": "sis_actor_state",
        "nargs": 1,
        "movie": "all_levels",
        "from": 1900,
        "probes": 40,
        "density": "the four actor records, live from frame 179",
    },
    #{
        // $15670, the target search, planted on actor 0. Its whole
        // effect is +$56, +$1A and whatever $15460 does from there, and
        // it reads both the player slots and the other three actors, so
        // a probe under it is reading the nested walk against real
        // state rather than a staged pair.
        //
        // FIVE PROBES, AND THAT IS WHAT THE ROUTINE IS WORTH HERE. It
        // writes nothing unless a player passes all five filters and no
        // other actor has claimed it, so most calls are silent: 9040
        // supplied no writing call at all, nor did 5000, nor the full
        // playthrough at 20000, which reached one and four respectively
        // at its other windows. Forty were asked for and five came back.
        //
        // WHAT THOSE FIVE SEE WAS MEASURED. They fail the row on the
        // delta shifting by eleven rather than twelve; they do NOT see
        // the band taking its own ends, nor the claim loop disabled
        // outright. So the row is a real reading of the metric against
        // real positions and nothing more: diff_15670.rhai's twelve
        // vectors and test_actor.c's group Q cover the filters, the
        // claim and the band.
        "name": "15670",
        "at": 0x15670,
        // Through $15460, which writes both. See SEQ_ROM_ADDRS.
        "seqptr": [0x58, 0x5C],
        "port": "sis_actor_target",
        "nargs": 1,
        "args": [0x401302],
        "movie": "all_levels",
        "from": 2000,
        "probes": 40,
        "density": "5 writing calls in the window; most calls are silent",
    },
    #{
        // $25E7C, the drag, on the player's own velocity pair with the
        // mode 3 the cycle row uses: it is the only arm that computes
        // two factors, so a probe under it reads both divides.
        //
        // TWO LONGS OF OUTPUT and nothing else. Every probe writes,
        // because the arm is unconditional once entered and the player
        // is moving through this window.
        "name": "25E7C",
        "at": 0x25E7C,
        "port": "sis_actor_drag",
        "nargs": 2,
        "args": [0x400018, 3],
        "movie": "all_levels",
        "from": 9040,
        "probes": 40,
        "density": "MEASURED",
    },
    #{
        // $14DEC, the nearest-stop search, on $15148's own window: it
        // hangs off that routine's mode 5 and 6 arm and runs nowhere
        // else.
        //
        // ONE LONG OF OUTPUT, the cursor at +$4A, which is the whole of
        // what it writes.
        //
        // TWO PROBES, AND THAT IS WHAT THE ARM IS WORTH. Mode 5 and 6
        // are where an actor has reached a marble and are rare: attract
        // at 370 supplied no writing call at all, and so did the full
        // playthrough at 12000. Forty probes were asked for and two came
        // back.
        //
        // WHAT THOSE TWO CALLS CAN SEE WAS MEASURED, not assumed. They
        // fail the row on the metric swapping its axes and on the cell
        // shift being sixteen rather than nineteen; they do NOT see a
        // tie displacing the leader, nor the chain ending on both bytes
        // instead of either. So the row earns its place and does not
        // carry the routine: diff_14dec.rhai's nine vectors and
        // test_actor.c's group O, which sweeps all 256 cells, are what
        // cover the rest.
        "name": "14DEC",
        "at": 0x14DEC,
        "port": "sis_actor_nearstop",
        "nargs": 1,
        "movie": "all_levels",
        "from": 2000,
        "probes": 40,
        "density": "2 writing calls in the window; the arm is rare",
    },
    #{
        "name": "1973C",
        "at": 0x1973C,
        "port": "sis_mini_chase",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9600,
        "probes": 40,
        "density": "every second frame from 9621, once mode 1 starts",
    },
    #{
        // FIVE ROWS CHOSEN BY CENSUS, not by reading the sources. The
        // run that picked them was
        //
        //   make census MAME_ROMS=... MOVIE=<all-levels> FRAMES=13300 \
        //     ONLY=1A7A8,12F44,1493C,26B2A,160AE,...
        //
        // which prints a first-entry frame and a hit count per
        // routine, and every `from` below is one of those frames with
        // its own `movie` beside it. The alternative - taking a window
        // from a routine that looked similar - cost three attempts the
        // last time five rows went in.
        //
        // AND THE SHIM'S RETURN TYPE PICKED THE SHORTLIST. This oracle
        // compares writes, so a routine that only answers is invisible
        // to it however reachable: $1937C, $193D8 and $19460 are
        // `int32_t` over records and $1216A and $1B5A6 are
        // `int32_t f(int32_t)`, and none can ever have a row here. Nor
        // can $1CABA, whose output block is above the floor, nor
        // $15884, whose whole effect is the sound latch at $401C48 -
        // also above it, and the reason `make check-sound` exists.
        //
        // $1A7A8, the display-list sort pass. One argument, entered
        // from frame 113 with the hit count capped, which makes it the
        // earliest and densest of the candidates.
        // FRAME 9100, NOT 150, AND ENTRY WAS NOT THE PROBLEM. The
        // census put its first entry at 113 and a window there found
        // 239 calls that wrote NOTHING: a sort pass over a list with
        // nothing out of order writes nothing, and early in the
        // recording there is barely a list. This is the vacuous window
        // the `density` note on every row exists to catch - reach and
        // effect are different questions, and the census only answers
        // the first. Level 4 has the objects.
        "name": "1A7A8",
        "at": 0x1A7A8,
        "port": "sis_mob_sortpass",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9100,
        "probes": 40,
        "density": "40 probes from 9100; 22 calls sorted nothing",
    },
    #{
        // $12F44, the record control. Three arguments and it writes
        // the record it is handed, so the whole effect is inside the
        // compared band. First entered at frame 173.
        "name": "12F44",
        "at": 0x12F44,
        "port": "sis_drive_op",
        "nargs": 3,
        "movie": "all_levels",
        "from": 200,
        "probes": 40,
        // NINE AND NOT FORTY, because the scan reaches the end of the
        // routine's run rather than the probe target. Every call it
        // found wrote, so the window is honest; it is simply short.
        // ALL NINE ARE STARTS, which the printed args settle: records 0
        // through 8, a sub-op of 0, and a script long. The teeth are
        // sub-op 0's too - storing the mode as 2 instead of 3 fails all
        // 9 at 1 byte - so this row says nothing about the stop, and the
        // _STOP row below exists for that reason rather than for extra
        // coverage of the same arm.
        "density": "9 probes from 200, all sub-op 0",
    },
    #{
        // $12F44 AGAIN, FOR THE OTHER SUB-OP. The row above covers nine
        // calls and every one of them is a start: the args it prints are
        // records 0 through 8 with a sub-op of 0 and a script long. So
        // sub-op 1's four pieces of bookkeeping - the draw request, the
        // two bytes, the count and the list entry - are untouched by it,
        // and a window that holds a stop is a different window.
        "name": "12F44_STOP",
        "at": 0x12F44,
        "port": "sis_drive_op",
        "nargs": 3,
        "shim": "rom3_12f44",
        "movie": "all_levels",
        "from": 900,
        "probes": 12,
        // NINE PROBES AND EVERY ONE A STOP: the args read
        // [record, 1, 0] for records 0 through 8, which is $12DFA's
        // second loop retiring a region's worth at once. Frame 932 is
        // where a breakpoint on $12F7E first lands, and $12F7E is
        // reached by sub-op 1 alone, which is how the window was found
        // rather than guessed.
        //
        // TEETH, BOTH WATCHED FAILING: dropping the status clear fails
        // all 9 at 1 byte, and dropping the flavor gate on the count
        // fails all 9 as well, so these records are flavor 6 and the
        // gate is not vacuous here. What the window does NOT reach is a
        // stop whose record is the one sis_draw_rec names; group L
        // carries that.
        "density": "9 probes from 900, all sub-op 1, all flavor 6",
    },
    #{
        // $1881C, the level-4 landing scan. It writes only for a record
        // whose tile the marble is published on, so the window needs
        // the marble standing on a detached tile and not merely the
        // records being armed: cycles_planted's row for the same
        // address carries how the armed window was found, and this one
        // starts where that one does.
        "name": "1881C",
        "at": 0x1881C,
        "port": "sis_enemy_land",
        "nargs": 1,
        "movie": "all_levels",
        "from": 7655,
        "probes": 12,
        // 7650 AND NOT 7234, WHERE THE RECORDS ARE ARMED. A row there
        // found 163 calls and not one that wrote: armed is not the same
        // as stood on. A breakpoint on $1888C, the position store
        // reached by any tile match, first lands at frame 7658, which
        // is where this window starts.
        //
        // A MATCH ALONE IS INVISIBLE HERE, which is worth knowing before
        // widening the window: the only thing a match without an arm
        // writes is the position, and the caller $121B8 saved that
        // position from the record itself four instructions earlier, so
        // the store puts back what is already there. This oracle
        // compares STATE, not writes, so those calls report as writing
        // nothing. The 12 probes below are landings.
        //
        // THIS ROW FOUND THE DIRTY-REGISTER QUIRK and is the reason
        // enemy.c has twenty lines about D0. The first port read both
        // kicks off $13A98's answer; probe 1 disagreed by exactly $C000
        // on vel_x, which is two kicks' worth, and the stock machine's
        // D0 after that draw was $FFFF0000. TEETH: putting the answer
        // back in charge of the first kick fails probe 1 at 3 bytes.
        "density": "12 probes from 7655, all of them landings",
    },
    #{
        // $25C74, the impact. Two arguments, the record and an amount
        // whose low word is the only half read. $121B8's call at $124C8
        // is the one this window catches, at frame 7738 with an amount
        // of 0: the landing path arrives with the countdown already
        // staged, so the routine's work is the midpoint test and the
        // arm it picks rather than the addition.
        "name": "25C74",
        "at": 0x25C74,
        "port": "sis_impact",
        "nargs": 2,
        "movie": "all_levels",
        "from": 7730,
        "probes": 12,
        // THE THREE PROBES ARE ALL THE QUIET ARM, which is what the
        // teeth say: pointing its script at $20FAB instead of $20FAA
        // fails all three at one byte each. The amounts vary across
        // them, 0, 32 and 30, so the addition and the midpoint are
        // being exercised rather than restated. The loud arm is not in
        // this window and is covered by host groups T and U.
        "density": "3 probes from 7730, all of them the quiet arm",
    },
    #{
        // $1493C, the type-4 walk. No arguments - the record base and
        // the tick context are the board's own - and it ticks all four
        // Munchers, so it writes on most calls. First entered at 179.
        // $180BE. No arguments, first entered at frame 552.
        //
        // $1493C STOOD HERE AND WAS WITHDRAWN, and its failure was
        // INHERITED rather than its own. It is the type-4 walk, which
        // does nothing but call sis_foetick for each of the four
        // Munchers - and sis_foetick was already measured vacuous when
        // it was a candidate itself, 2000 calls writing nothing because
        // its catch scan is rare. So $1493C read 2 calls at frame 200
        // and 83 at 4200 where the Munchers are live, none of them
        // writing. A walk cannot be denser than the thing it walks,
        // which is worth checking before spending a window on one.
        "name": "180BE",
        "at": 0x180BE,
        "port": "sis_effort_pick",
        "nargs": 0,
        "movie": "all_levels",
        "from": 560,
        "probes": 40,
        "density": "40 probes from 560, every call writing",
    },
    #{
        // $26B2A, the level-table select. One argument, the level
        // word, and it publishes the per-level pointers. First entered
        // at 178, which is the same boot-time burst as the two above.
        // $19976, the third of the six writing type 7/8/9 movement
        // routines, on the window its two siblings above already pass
        // with. probe_entry puts its first call at 9183, which is 143
        // frames past 9040 and so inside the oracle's first 300-frame
        // reach.
        //
        // TWO CANDIDATES STOOD HERE AND WERE WITHDRAWN, and both say
        // something about this gate rather than about the routines:
        //
        //   $15BD0  the slot kill. It writes whenever it fires, but
        //           probe_entry answers 2115, 2627 and 8028 - three
        //           calls, 500 frames apart. The oracle's scan BREAKS
        //           on the first run_until that misses by 300 frames,
        //           so a routine this sparse cannot be covered here
        //           however certainly it writes. That is a property of
        //           the scan, and worth knowing before picking a rare
        //           routine: sis_killslot is where this port carried a
        //           record-type lie and would be well worth a row.
        //   $26B2A  the level-table select. Entered at 178, 210, 303,
        //           1496 and on, yet three windows - 200, 1300 and 100
        //           - all reported NO CALL AT ALL. Entries that
        //           probe_entry meets and the oracle does not is the
        //           one shape neither tool explains on its own, and it
        //           wants a look at run_until rather than a fourth
        //           guess at a frame.
        "name": "19976",
        "at": 0x19976,
        "port": "sis_mini_step",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9040,
        "probes": 40,
        "density": "40 probes from 9040, every call writing",
    },
    #{
        // $160AE, the marble record advance. Two arguments and it
        // steps a record, so it writes whenever it runs. First entered
        // at 1678 - the same frame as $1605C above, which is no
        // surprise: they are neighbours on the same records, and that
        // neighbourliness is exactly what misled the $1605C window
        // before the census settled it.
        //
        // TEETH-TESTED ON THE STRIDE: the def_cur advance is
        // `base + step * 6`, and a 7 there fails 33 of the 40 probes
        // at one byte each. The seven it does not fail are the calls
        // where step is 0, which multiply the same either way - a
        // reminder that a row's probe count is not its coverage.
        "name": "160AE",
        "at": 0x160AE,
        "port": "sis_recadv",
        "nargs": 2,
        "movie": "all_levels",
        "from": 1700,
        "probes": 40,
        "density": "40 probes from 1700, every call writing",
    },
    #{
        // $17CB8, the proximity scan, and THE ROW THAT MADE `answer`
        // EXIST. Four arguments, the first an identity - $17CDA's
        // `cmpa.l D4,A1` is the only use the routine makes of it, so
        // the walk skips itself and reads no field.
        //
        // IT WRITES ONLY ON A HIT, to sis_prox_idx, a witness cell
        // nothing reads back. And probe_entry answers twelve entries
        // ALL IN FRAME 943, the respawn moment, with nothing after -
        // so the one window it has is one where the walk never
        // matches, and a write-only oracle saw 25 calls and counted no
        // probes. There was no second window to find; the fix had to
        // be to the gate.
        //
        // WHAT THE ANSWER BUYS, AND WHAT IT DOES NOT. The mechanism is
        // teeth-tested: `+ 1` on the shim's return fails all twelve
        // probes with "0 bytes differ, answer $0 against $1", so the
        // comparison is wired and a wrong return path cannot hide.
        //
        // BUT ALL TWELVE ANSWER ZERO, and four further breaks could
        // not change that - dropping the self-skip, `<=` for `<` on
        // the radius, a 4x radius, and widening the early-exit bound
        // from 3 to 300. At frame 943 the records are not live yet, so
        // the walk finds nothing to test and the answer is 0 whatever
        // the arithmetic does. THIS ROW CHECKS THE RETURN PATH AND THE
        // SHIM'S MARSHALLING, not the walk.
        //
        // The walk is covered instead by cycles_planted, which plants
        // the full sweep, and by tests/test_proximity.c, which drives
        // all three arrays, both window edges, the metric either side
        // of its exclusive bound, and each of the 1, 2, 4 and 0
        // answers. THOSE FOUR BREAKS THIS ROW COULD NOT SEE each fail
        // a named case there, which is the division the row's own note
        // above asked for.
        "name": "17CB8",
        "at": 0x17CB8,
        "port": "sis_prox",
        "nargs": 4,
        "answer": true,
        "movie": "all_levels",
        "from": 943,
        "probes": 12,
        "density": "12 calls in frame 943, all answering 0, none writing",
    },
    #{
        // $262B2, the reverse respawn search, and it WRITES ON EVERY
        // CALL - unlike the two leaves beside it. $262CE clears the
        // three result cells before searching, so sis_respawn_x at
        // $400462, sis_respawn_y at $400466 and sis_respawn_attr at
        // $400472 all move whether or not a point is found, and all
        // three are far below the floor.
        //
        // IT IS NOT THE WHOLE SEARCH, WHATEVER THIS ROW USED TO CLAIM.
        // The text here said one probe compares both passes; three teeth
        // tests say otherwise. Inverting the walk direction, dropping the
        // group decrement and dropping one of the three clears ALL PASS
        // this row. What fails it is removing the $2637A call, 2 bytes.
        //
        // THE FALLBACK WALK IS NEVER ENTERED. $262B2 only walks backwards
        // if $2637A left the $FF sentinel, and a write watch on $400472
        // across both recordings - 29,000 frames of played game - never
        // once sees $2636A, the walk's own match write. Every respawn is
        // answered by the forward pass at $026476. The clears cannot be
        // seen either: $2637A overwrites all three before the probe ends,
        // and the oracle compares state.
        //
        // SO THIS ROW COVERS ONE THING: that $2637A is called, with this
        // record. The walk, the off-by-one, the backwards direction and
        // the terminator probe are group P's in tests/test_setup.c, and
        // there is no board window for them to have.
        "name": "262B2",
        "at": 0x262B2,
        "port": "sis_rfind",
        "nargs": 1,
        "movie": "all_levels",
        "from": 943,
        "probes": 1,
        // ONE PROBE, AND THE RESPAWN IS WHY: the search runs once when
        // a marble is placed, so frame 943 holds the only call.
        //
        // THE TEETH NOTE THAT STOOD HERE WAS FOR THE RETIRED PORT. It
        // cited inverting the group compare at $263B6, which is inside
        // $2637A, and said nothing about this port while that routine
        // was Atari's in both legs.
        //
        // $2637A IS OURS AGAIN NOW, so that break is ours to make once
        // more - and it fails the $2637A row below rather than this one,
        // which is the same division as before: this row sees that the
        // call happened, the row below sees what it answered.
        "density": "1 call in frame 943; proves only that $2637A is" +
                   " called with this record",
    },
    #{
        // $2637A, the forward pass on its own. It writes only when it
        // finds a CLOSER point than the best so far, so it is sparser
        // than $262B2 above and worth having anyway: the row above
        // cannot tell which of the two passes produced a result.
        //
        // ONE PROBE, AND IT IS LIVE. Decrementing the group fails it with
        // 9 bytes differing, which is all three answer cells: the pass
        // finds a point at frame 943, so this row compares a real answer
        // rather than an untouched set of cells.
        //
        // WHAT IT CANNOT SEE IS HOW THE ANSWER WAS REACHED. Two further
        // breaks pass it untouched. Seeding the best-so-far with
        // $FFFFFFFF instead of $300 removes the range limit, and at this
        // frame the found point is well inside it either way. Comparing
        // the distance BEFORE asking the scan skips probes the ROM makes,
        // and the cell those probes would write, sis_prox_idx, ends on the
        // same value because nothing was near the points that got
        // skipped. Both fail several named cases in group Q of
        // tests/test_setup.c, which is where the mechanism lives: the
        // range limit, the tie, the probe order and the occupied-point
        // skip are all host cases, and this row is the answer's.
        "name": "2637A",
        "at": 0x2637A,
        "port": "sis_rnear",
        "nargs": 1,
        "movie": "all_levels",
        "from": 943,
        "probes": 1,
        "density": "1 call in frame 943; the answer, not the search",
    },
    #{
        // $13966, the level cues. WHAT THIS ROW CAN AND CANNOT SEE, and
        // the gap is most of the routine: the two cues and the walk's
        // per-record request all end at $FE0000, a sound latch, and this
        // oracle compares RAM below the stack floor, cart RAM, the
        // playfield, the motion objects, alpha and palette. None of those
        // is $FE0000. So WHICH sound is asked for is invisible here and
        // is tests/test_region.c's group F.
        //
        // WHAT IT DOES SEE IS THE STATE: sis_snd_once's two bits,
        // sis_snd_delay's sixty frames, and the script cursor the walk
        // plants on a matching drive record. All four are cart RAM.
        //
        // THE WINDOW IS THE TWO FRAMES THE CUES FIRE IN, AND IT WAS
        // SOMEWHERE ELSE FIRST. A write-watch on $400768-$40076A across
        // the playthrough names them exactly: frame 6009 sets bit 0 from
        // $139E0 and arms no delay, frame 6297 sets bit 1 from $13A08 and
        // writes $3C from $13A0C. Nothing else touches either cell from
        // this routine in 9,000 frames.
        //
        // A ROW WARMED TO 7860 PASSED EVERY TEETH TEST. That window is
        // past both cues with both bits already set, so the routine's
        // state writes were all suppressed by their own guards: breaking
        // the flag set, the delay and the script plant each left the row
        // green on one agreeing probe, which was agreeing about what
        // $186AC and $12896 write and nothing of ours. The frame numbers
        // here are the row.
        //
        // WHAT THIS ROW STILL DOES NOT REACH IS THE SCRIPT PLANT, and
        // breaking it deliberately leaves the row green. A write-watch on
        // record 0's cursor at $400AD2 over the same 9,000 frames shows it
        // written only by $13180 and walked by $128A4, never by $13A4A or
        // $13A5A: no record this window reaches carries flavor $0B or
        // $0D. Those two arms are group E's in tests/test_region.c, and
        // a window that reaches one would be worth finding.
        // AND IT REACHES THE ENEMY ARM, whose cursor is a pointer into
        // our image. $400764 holds the long $186AC stores to say which
        // half of sis_enemy_delaypick the tick reloads through: Atari's
        // code stores $243CE and ours stores our array's address, so
        // probes 2 and 4 reported three bytes differing there - the low
        // three of the pointer, the high one agreeing at zero.
        //
        // IT FAILED BEFORE THE CELL CAME BACK TOO, with FOUR bytes
        // differing rather than three. 1149d92 had made the cursor a
        // free-standing C variable, so our leg wrote $400764 not at all
        // while the planted leg wrote Atari's address over whatever was
        // there; 0a77260 put the cell back and the high byte started
        // agreeing. Neither state was green, and $1844A's own failure
        // was what the gate reported first, which is why this row's
        // finding went unseen until that one was fixed.
        "name": "13966",
        "at": 0x13966,
        "port": "sis_region_entered",
        "nargs": 1,
        // FOUR PROBES IS THE SUPPLY AND THE ROW NOW SAYS SO. It asked
        // for 14 and got 4 in every run of it, before and after the
        // except: the scan gives up at 2000 frames and reports what it
        // found, which is the "fewer probes, still reported ok" loss
        // this file warns about above $1C5F2. Three more calls in the
        // window write nothing at all.
        "movie": "full_playthrough",
        "from": 5990,
        "probes": 4,
        "except": [[0x400764, 0x400768]],
        "density": "bit 0 at frame 6009, bit 1 and the delay at 6297",
    },
    #{
        // $1BB28, the enemy-record publish. One pointer, and it writes
        // the publish pair plus the quantize's five - all seven in the
        // display block, far below the floor - on every call, so no
        // density problem.
        //
        // Movie-only, first entered at frame 7231.
        //
        // THE PORT NAME WAS sis_pubrec UNTIL THE SUBSTITUTION, which is
        // old-ports/ naming and matched nothing here. The row ran anyway,
        // because this oracle resolves the SHIM and reads `port` as a
        // label, so the stale name cost nothing and reported nothing: a
        // dormant row and a passing row print the same line.
        //
        // WHY THE MOVIE IS THE ONLY WAY IN, now that it has been chased:
        // the single caller $186AC has exactly one caller of its own,
        // $13966 at $13A16, inside that routine's `sis_level == 3` arm,
        // and $13966 is reached only from $2591A. So the whole chain is a
        // placement on level 3. Attract never gets there - a breakpoint
        // finds nothing in 4000 frames - and all_levels reaches level
        // word 3 at 6160, with the first call at 7232.
        //
        // 36 OF THE 40 PROBES ARE THE WHOLE TABLE. $186AC's fill loop
        // calls $1878C once per row, and the arguments step $401650,
        // $401660 and on by $10, measured 670 cycles apart, so asking for
        // 40 gets the 36 that exist.
        "name": "1BB28",
        "at": 0x1BB28,
        "port": "sis_publish_enemy",
        "nargs": 1,
        "movie": "all_levels",
        "from": 7231,
        "probes": 40,
        "density": "36 probes from 7231, every call writing",
    },
    #{
        // $1924E, the level-4 marble capture scan. One player record,
        // and when it takes something it writes the enemy record's mode,
        // its two position longs, its sequence pointer, the facing work
        // sis_facing does under it, and the catch tally plus the score
        // pair on the marble - all of it below the floor.
        //
        // THE WINDOW IS THE WHOLE PROBLEM HERE and a census could not
        // give it. `make census` reports entry from frame 179 with the
        // hit counter capped, because every tick on every level enters
        // the routine; the gate at $19258 then sends almost all of them
        // straight back out. A row at 179 would have scanned attract and
        // found nothing that writes.
        //
        // TWO WATCHES FOUND IT INSTEAD. A write watch on $400033 for the
        // value 1 - the record's region, which $19262 demands - fires
        // at 1801, 4930, 9615 and 9617, and only the last pair lands with
        // the level word at 4. Breaking on $192E2, the `move.b #2,(0x1a,
        // A3)` inside the arm, then gives the frames a capture actually
        // happens on: 9634, 9732 and 9842, roughly one per hundred
        // frames. That is well inside the oracle's 300-frame miss bound,
        // so the scan runs on from 9630 rather than stopping at the first
        // quiet stretch.
        //
        // Left at 40 probes: the window supplies far fewer, and the row
        // only fails on none at all.
        // THE ROW IS OLDER THAN THE READING. It was written when the
        // routine was taken for a capture, which is where `sis_snatch`
        // came from; docs/record-format.md settles it the other way, so
        // the port is named for the squash and the row follows it. The
        // window and the two watches above are unaffected: they found
        // the frames a creature's mode goes to 2, whatever the event is
        // called.
        "name": "1924E",
        "at": 0x1924E,
        "port": "sis_mini_squash",
        "nargs": 1,
        "movie": "all_levels",
        "from": 9630,
        "probes": 40,
        // MEASURED WHEN THE PORT LANDED: 5 probes write and 1,292 calls
        // in the same window write nothing, which is the gate doing its
        // job rather than a thin window. TEETH: paying two seconds of
        // clock instead of three fails all 5 at 1 byte.
        "density": "5 probes from 9630, against 1292 calls that return" +
                   " on the gate and write nothing",
    },
    #{
        // $14E92, the caught-by-enemy scan. One player record, and a
        // catch writes the actor's mode, its two velocity longs and
        // their +$1C/+$20 copies, its target word, plus the marble's
        // position pair, velocity pair, script pointer and pacing
        // bytes - all of it below the floor.
        //
        // AN ANSWER ROW TOO, because the return is used: w121b8.c
        // calls sis_rbab2 on a nonzero, and the value is a byte
        // sign-extended twice at $150C2 - either the 1 a catch sets or
        // the low byte of the last record's ground word. Comparing it
        // catches a divergence in the scan that writes nothing.
        //
        // THE WINDOW, from two breakpoints rather than a census. The
        // gate wants level 1, 2 or 5 AND a live record: $14EF8, the
        // `movea.l (0x58,A3),A0` that only a live record reaches, is
        // first hit at frame 1959, which is the attract stretch where
        // the type-4 records get planted. $14FBE, the catch arm, is
        // hit at 4953 and nowhere else between 2000 and 9453 - one
        // catch in the whole window, which is what makes the answer
        // comparison worth having.
        "name": "14E92",
        "at": 0x14E92,
        "port": "sis_caught",
        "nargs": 1,
        "answer": true,
        "movie": "all_levels",
        "from": 4940,
        "probes": 40,
        "density": "one catch at 4953; the answer accepts the" +
                   " write-less calls around it as probes",
    },
    #{
        // $2591A, the per-slot respawn that $25BAE's sub-op 4 arm runs.
        // BRANCHLESS AND SO ALWAYS DENSE: forty-two instructions with no
        // conditional branch, so every call writes all twelve record
        // fields and both tile cells, and there is no arm for a probe to
        // miss. What it cannot do is vary, which is why the host groups
        // carry the arithmetic and this carries the composition.
        //
        // 943 IS $262B2'S AND $25BAE'S FRAME, for the reason $25BAE's row
        // gives: the `jsr $2591A` first stops in frame 944, and the
        // search this calls first is what frame 943 was chosen for.
        "name": "2591A",
        "at": 0x2591A,
        "port": "sis_rsetup",
        "nargs": 1,
        "movie": "all_levels",
        "from": 943,
        // ONE PROBE IS ALL THERE IS, measured rather than chosen: asking
        // for six still reports one, so the window holds a single call.
        // A placement happens once, and in attract it is once in the
        // whole run - a breakpoint on $2591A stops at frame 603 and not
        // again for three thousand frames.
        //
        // THIN BUT NOT VACUOUS, and the teeth say so: reading
        // sis_respawn_y into pos_x fails this row. The host groups are
        // where the arithmetic is checked; this is here because it is the
        // only place the two ROM callees and the real sis_quantize run
        // under the port rather than beside a stub.
        "probes": 1,
        "density": "one placement in the window; it writes all of it",
    },
    #{
        // $25BAE, the spawn planter. TWO ARGUMENTS, and the second is
        // a sub-op byte read at `(0xf,SP)`, so this row is the first
        // here with nargs 2 - the oracle plants both longs and the
        // ROM's own byte read picks the low half.
        //
        // EVERY CALL WRITES, whichever arm it takes: sub-ops 2 and 9
        // park the script pointer and the pacing pair, and sub-op 4
        // runs the whole level-entry setup under it. So no density
        // problem and no need for `answer` - the routine returns
        // nothing.
        //
        // 943 is $262B2's and $2637A's frame, and for the same reason:
        // a breakpoint on $25C32, the `jsr $2591A` inside the sub-op-4
        // arm, first stops in frame 944.
        "name": "25BAE",
        "at": 0x25BAE,
        "port": "sis_rspawn",
        "nargs": 2,
        "movie": "all_levels",
        "from": 943,
        "probes": 40,
        "density": "every call writes; the level-entry arm fires in" +
                   " frame 944",
    },
    #{
        // $25BAE's SUB-OP 2 ARM, which the row above cannot reach. The
        // all-levels movie is a full five-level game to game over and
        // takes sub-op 4 every time: a watch on the low half of the
        // script pointer, $400074 equal to $0FDE, fires NOT ONCE in its
        // 13,400 frames, on either slot. The full playthrough writes it
        // at frames 3632, 6962 and 11836, all slot 0, from $25BF2.
        //
        // WATCH THE WIDTH WHEN REPEATING THAT SEARCH. `move.l` reaches
        // the bus as two word writes, so a 4-byte watch with `equals`
        // $20FDE matches nothing and reports a clean absence. The low
        // word is what distinguishes the two arms; the high word is
        // $0002 for both.
        "name": "25BAE_SUBOP2",
        "at": 0x25BAE,
        "port": "sis_rspawn",
        "shim": "rom3_25bae",
        "nargs": 2,
        "movie": "full_playthrough",
        "from": 3631,
        "probes": 40,
        // ONE PROBE, AND IT IS THE RIGHT ARM. Setting unk_60 to 3 in the
        // sub-op 2 arm fails this row and reports `args [4194328, 2]`,
        // slot 0 and the sub-op, while 25BAE and 25BAE_SUBOP9 both stay
        // green. That is what a single probe has to earn: the row is
        // thin, not vacuous.
        "density": "the script-parking arm; first of three at 3632",
    },
    #{
        // $25BAE's SUB-OP 9 ARM. One call site in the cartridge passes
        // 9, $17692, and this is the only frame any recording on hand
        // reaches it: $400074 takes $1062 once, in frame 4144, from
        // $25C1C. A margin of one call is thin, so if this row ever
        // reports zero probes, re-run the watch before editing the
        // port: the frame moves when anything upstream changes speed.
        "name": "25BAE_SUBOP9",
        "at": 0x25BAE,
        "port": "sis_rspawn",
        "shim": "rom3_25bae",
        "nargs": 2,
        "movie": "full_playthrough",
        "from": 4143,
        "probes": 40,
        // Teeth, the same way: unk_60 5 instead of 4 in the sub-op 9
        // arm fails this row with `args [4194328, 9]` and leaves
        // 25BAE_SUBOP2 passing, so the two rows cover different arms
        // rather than both landing on whatever call comes first.
        "density": "the only sub-op 9 call any recording reaches",
    },
    #{
        // $1493C, the walk over the four actor records. The ONE THING a
        // driver can get wrong is which records it visits, and that is
        // what this row sees: every write the four ticks make, against
        // Atari's own four.
        //
        // A ROW RATHER THAN ONLY A HOST GROUP because the host group
        // stages the records itself. Here they are whatever the
        // recording held at the probe frame, so they differ from each
        // other and from one probe to the next.
        //
        // Frame 2200 is $14966's warmup in cycles_planted, read on the
        // board: record 0 dead, records 1 and 2 at mode 0, record 3 at
        // mode 3. The dead record is the point, a walk that stops at the
        // first one writing nothing here at all.
        //
        // THIS ROW IS WHAT FOUND THE FIELD $264AA READS FOR ITS COLUMN.
        // It was written for the walk and failed on the port underneath
        // it: 40 of 40 probes, up to 42 bytes each, naming $400751 and
        // $40098B and then the triples of the live records. The row
        // above is the single-call confirmation of the same thing.
        // Through the chain to $15460, on all four records. See
        // SEQ_ROM_ADDRS.
        "seqptr": [0x58, 0x5C],
        "seqrecs": SEQ_ACTORRECS,
        "name": "1493C",
        "at": 0x1493C,
        "port": "sis_actor_tick_all",
        "nargs": 0,
        "movie": "all_levels",
        "from": 2200,
        "probes": 40,
        "density": "every call writes; 71 more dropped for crossing a frame",
    },
    #{
        // $14966 ON THE WINDOW THAT CAUGHT THE FIELD BUG, and it had no
        // board oracle at all until then. One call, so the record it
        // gets is whichever the recording's own call passed, and the
        // records differ from probe to probe.
        //
        // TEETH, AND NOT STAGED ONES: before $264AA was fixed to read
        // the record's screen pair rather than its sight buffer, this
        // read `$40098b: rom=1 our=0` on all 40 probes - the low byte of
        // sis_probebias - and the sight triples on the later ones.
        // Through the chain to $15460, on all four records. See
        // SEQ_ROM_ADDRS.
        "seqptr": [0x58, 0x5C],
        "seqrecs": SEQ_ACTORRECS,
        "name": "14966",
        "at": 0x14966,
        "port": "sis_actor_tick",
        "nargs": 1,
        "movie": "all_levels",
        "from": 2200,
        "probes": 40,
        "density": "19 of 74 calls write nothing; 15 crossed a frame",
    },
    #{
        // $1599A, the free marble record. IT WRITES NOTHING AT ALL: two
        // reads through type $02's entry table and an address in D0, so
        // `answer` is the whole of what there is to compare and a row
        // without it could not fail.
        //
        // THE ANSWER IS A LONG and the row says so. $15A42's compare is
        // `cmpi.l #-1`, and the value is a record address, so the high
        // half is not the leftover this gate's word default exists for.
        //
        // WHAT THE WINDOW SUPPLIES, read off the board rather than
        // guessed: at frame 2200 of all_levels record 0 is live and
        // record 1 is free, and both are still so at 2350. So the
        // answer here is record 1's address, and the one combination
        // the probes do NOT reach is both-free, where the ROM answers
        // the SECOND record and a port that stopped at the first would
        // answer the first. Group H of tests/test_marble.c is the whole
        // cover for that, and H1 is the group that breaks on it.
        "name": "1599A",
        "at": 0x1599A,
        "port": "sis_marble_free",
        "nargs": 0,
        "movie": "all_levels",
        "from": 2200,
        "probes": 12,
        "answer": true,
        "answer_bits": 32,
        // TEETH, MEASURED: inverting the liveness test fails all 12
        // probes with "answer $400a20 against $4009a4", which is also
        // where the window's answer is read off. Returning at the first
        // free record instead of the last does NOT fail it, for the
        // reason above, and that is the row's limit rather than its
        // teeth.
        "density": "12 probes from 13 calls; 1 crossed a frame",
    },
    #{
        // $159D8, the path test that goes with it. It writes nothing
        // either, so the row is another `answer` one; the answer is a
        // byte widened twice at $15A08, which is a word's worth.
        //
        // THE WINDOW ANSWERS BOTH WAYS OR IT SAYS NOTHING, and this is
        // where the two routines differ: $1599A's answer is settled by
        // the liveness pair alone, while this one depends on the entry
        // it is handed. At frame 2200 record 0 is live and holds a path,
        // so the entries that name it answer 1 and the rest answer 0.
        // The density line below is measured, not assumed.
        "name": "159D8",
        "at": 0x159D8,
        "port": "sis_marble_path_taken",
        "nargs": 1,
        "movie": "all_levels",
        "from": 2200,
        "probes": 12,
        "answer": true,
        // TEETH, AND THEY MEASURE THE WINDOW AS WELL AS THE PORT: a
        // port that always answered 0 fails 7 of the 12 probes, so 7
        // calls here answer 1 and 5 answer 0. BOTH ARMS ARE REACHED,
        // which is the thing a one-sided window would be lying about.
        "density": "7 of 12 probes answer 1; 2 more calls crossed a frame",
    },
    #{
        // $15BD0, the despawn. THIS ONE WRITES, unlike the two above
        // it: the record's liveness byte and whatever $18F46 does below
        // it, so the ordinary comparison has something to hold.
        //
        // ONE PROBE, AND THE WINDOW IS WHY. A scan of the whole
        // all-levels movie finds THREE calls, at frames 2115, 2627 and
        // 8028, every one of them from $15BBA with (players 0, kill 1).
        // So a row here can ask for one call and nothing more.
        //
        // TWO OF THE THREE CROSS A FRAME and this gate drops those, so
        // the warmup is not a choice between equals: 2000 and 2550 each
        // found their call and dropped it, and 7950 is the one that
        // probes. The teeth are the single probe's own: leaving the
        // record in play reads `$400a38: rom=0 our=1`.
        //
        // A 2200 WARMUP FOUND NOTHING AT ALL, which is how the scan came
        // to be run: this gate reports "no call that writes" the same
        // way whether the routine is silent or absent, and for this one
        // it was absent, the first call being 85 frames behind.
        //
        // THE PLAYERS ARM IS THE ROW BELOW, not this one: all-levels
        // never asks for it, and the full playthrough does once.
        "name": "15BD0",
        "at": 0x15BD0,
        "port": "sis_marble_despawn",
        "nargs": 3,
        "movie": "all_levels",
        "from": 7950,
        "probes": 1,
        "density": "3 calls in the movie: 2115, 2627, 8028, all kill-only",
    },
    #{
        // $15BD0 WITH THE PLAYERS ARM, which is a different recording.
        // Scanning the full playthrough finds five calls: four from
        // $15BBA asking for the kill alone, as all-levels does, and ONE
        // from $126EE at frame 6581 with (players 1, kill 1). That call
        // is the only time either recording runs the sweep over the
        // player records, so this row exists to reach it.
        //
        // IT IS THE SAME PORT AND THE SAME ADDRESS as the row above.
        // What differs is the state the window puts under it, which is
        // the only thing that decides which arm runs.
        "name": "15BD0_PLAYERS",
        "at": 0x15BD0,
        "port": "sis_marble_despawn",
        "shim": "rom3_15bd0",
        "nargs": 3,
        "movie": "full_playthrough",
        "from": 6400,
        "probes": 1,
        // TEETH: skipping the sweep altogether leaves 13 bytes
        // differing on this one probe, so the arm does reach live
        // players here and the row is not an empty pass.
        "density": "1 call, at frame 6581, the only (1, 1) in either movie",
    },
    #{
        // $18F46, the list's REMOVE, and the only cover it has: this
        // file is not in a host test for the same reason $18E6C is not.
        // THE WINDOW IS $15BD0'S, and that is not a coincidence: the
        // frame-8028 despawn is what calls this, so the same warmup
        // reaches both. A 2000 warmup finds one call and drops it for
        // crossing a frame, exactly as the despawn row does.
        //
        // TEETH: leaving the shift out - copying each entry over itself
        // - fails both probes, 2 bytes on the first and 1 on the second.
        // The two calls remove different kinds, (2, 1) and (10, 0), so
        // the row is not one call twice.
        "name": "18F46",
        "at": 0x18F46,
        "port": "sis_mob_remove",
        "nargs": 2,
        "movie": "all_levels",
        "from": 7950,
        "probes": 12,
        "density": "2 calls that write in the window, kinds $02 and $0A",
    },
    #{
        // $19E42, the bird projection. Level 5's band, where $19BAA
        // calls it on every live record as it moves, so the window is
        // the spawn's own: the level word reaches 4 at frame 9020 of
        // all_levels and $400762 opens at 10737.
        "name": "19E42",
        "at": 0x19E42,
        "port": "sis_bird_project",
        "nargs": 1,
        "movie": "all_levels",
        //
        // BOTH ARMS, SIX PROBES EACH, and the window was chosen for it:
        // never entering the sight walk fails probes 1, 3, 5, 7, 9 and
        // 11 at 8 bytes, and writing 1 rather than 0 in the clear loop
        // fails 2, 4, 6, 8, 10 and 12 at 3, one low byte per triple.
        // That second break is the one worth keeping in mind, because a
        // clear of an already-clear triple is invisible to a comparison
        // of state: the six that take it are writing over something.
        "from": 10750,
        "probes": 12,
        "density": "6 probes sight, 6 clear, over 4 records",
    },
    #{
        // $158AC, the sound gate, and the row the note below said could
        // not exist. IT WRITES NOTHING THIS ORACLE COMPARES BY DEFAULT:
        // the cue leaves the 68010 at $4C8A, a `move.w` to $FE0000, and
        // the latch is miles above the stack floor. `also` names it
        // back in, which is the same move the $401C28 rows make for an
        // answer buffer, and the comparison then has exactly the byte
        // pair the routine exists to produce.
        //
        // WHAT IS COMPARED IS THE DECISION. Both legs reach the latch
        // through the same $23C, so what can differ is whether the cue
        // was sent and what number went: a gate read as a byte, or a
        // cue passed without its narrowing, changes those two bytes and
        // nothing else in the machine.
        "name": "158AC",
        "at": 0x158AC,
        "port": "sis_sound_request",
        "nargs": 1,
        "movie": "all_levels",
        "from": 2200,
        "probes": 12,
        //
        // TEETH: adding 1 to the cue fails all twelve probes at one
        // byte each, the low half of the latch word, which is how the
        // witness was confirmed to be the latch and not something
        // incidental the window swept up.
        //
        // THE SUPPRESSED ARM CANNOT BE A PROBE HERE, and that is a
        // property of this gate rather than of the window: a suppressed
        // cue writes nothing, so a row that armed $4003B8 would have
        // twelve probes with no witness and the gate would reject them.
        // Groups E2 and E3 in tests/test_sndcue.c are that arm's only
        // cover. All twelve probes also carry the SAME cue, 7, so the
        // byte read and the sign extension are E4 and E5's alone.
        "also": [[0xFE0000, 0xFE0002]],
        "density": "12 probes, every one cue 7 on the enabled arm",
    },
    #{
        // $13A98, the bounded random, and the best-witnessed row in the
        // file for its size: it writes the seed at $4003A6, which is
        // ordinary RAM and compared by default, AND answers a word, so
        // both the sequence and the reduction are on the line. A port
        // that advanced the right number of times but reduced wrongly
        // agrees on the cell and differs on the answer.
        "name": "13A98",
        "at": 0x13A98,
        "port": "sis_rand",
        "nargs": 1,
        "movie": "all_levels",
        "from": 2200,
        "probes": 12,
        "answer": true,
        //
        // TEETH: taking the feedback from bit 7 instead of bit 6 fails
        // all twelve, one or two seed bytes AND the answer each time,
        // which is the row doing both of its jobs at once.
        //
        // EVERY PROBE CARRIES A BOUND OF $100, so the row witnesses a
        // nine-step advance and a nine-bit mask and nothing else; the
        // other bounds the game uses - $80, $60, 8, 4, 2 - are group
        // C's in tests/test_rng.c. WHICH CALLER supplies it is not
        // recorded here because it was not measured: the routine has
        // twenty call sites, a screenshot at this frame shows level 3
        // under way rather than any of ours, and a plausible guess
        // about the caller would read like a fact about the window.
        "density": "12 probes, all bound $100, answer and seed compared",
    },
    #{
        // $19BAA, the bird tick, and the widest row in the file: it
        // walks all ten records, steps their scripts, moves them and
        // can remove one, so a probe's compared state is the whole
        // $4019F8 block plus whatever the display list's remove and
        // the sound request touch.
        //
        // IT TAKES NO ARGUMENTS, which is what makes the snapshot call
        // exact here: the routine reads the level word, the spawn gate
        // and the frame counter out of cells, and the snapshot carries
        // all three.
        "name": "19BAA",
        "at": 0x19BAA,
        "port": "sis_bird_tick",
        "nargs": 0,
        "movie": "all_levels",
        "from": 10750,
        "probes": 12,
        // WHAT THIS WINDOW ACTUALLY REACHES, measured rather than
        // assumed: adding 2 to the frame counter instead of 1 fails 10
        // of the 12, and resetting the script to $224CA rather than
        // $224D6 fails exactly ONE, probe 8. So the row witnesses the
        // status gate, the counter, the step, the movement and the
        // projection, and ONE terminator. The flap switch, the burst
        // and the removal are not in it at all: a `+ 1` where the fast
        // arm wants `+ 4` passes all twelve. The three rows below are
        // where those arms are covered, and this note is the reason
        // they exist.
        "density": "12 probes, 10 with live records; one terminator",
    },
    #{
        // THE FLAP SWITCH, at the one frame in this recording that
        // takes it. A bird at the slow velocity with nothing below it
        // goes to the fast one, and $19C82 is first reached at frame
        // 10783.
        "name": "19BAA_FLAP",
        "at": 0x19BAA,
        "port": "sis_bird_tick",
        "shim": "rom3_19baa",
        "nargs": 0,
        "movie": "all_levels",
        "from": 10781,
        "probes": 4,
        // TEETH: taking the new countdown from the random plus 1 where
        // the fast arm wants plus 4 fails this row and the two below,
        // and passes the 12-probe row above. That is the whole reason
        // these three exist.
        "density": "4 probes, one of them the switch",
    },
    #{
        // THE BURST, $19D2A, first reached at frame 10835: the ground
        // comes up past a bird and the record is put back, handed the
        // burst script and sounded.
        "name": "19BAA_BURST",
        "at": 0x19BAA,
        "port": "sis_bird_tick",
        "shim": "rom3_19baa",
        "nargs": 0,
        "movie": "all_levels",
        "from": 10833,
        "probes": 4,
        // TEETH OF ITS OWN: handing the record the flight script here
        // instead of the burst script fails probe 1 at 1 byte, while
        // 19BAA_FLAP stays green. So this row is the burst arm and not
        // a second copy of the one above.
        //
        // AND A MEASURED NEGATIVE: dropping $19D20's `andi.l
        // #$FFFC0000` from the position it puts back passes BOTH rows.
        // The bird's position at the burst frames here is already a
        // whole four units, so the board cannot see that mask at all;
        // group K9 in tests/test_birds.c is what covers it, with a
        // position staged off the grid on purpose.
        "density": "4 probes, one of them the burst",
    },
    #{
        // THE REMOVAL, $19CD8, first reached at frame 10883: the burst
        // script runs out and the record leaves the display list.
        "name": "19BAA_REMOVE",
        "at": 0x19BAA,
        "port": "sis_bird_tick",
        "shim": "rom3_19baa",
        "nargs": 0,
        "movie": "all_levels",
        "from": 10881,
        "probes": 4,
        // TEETH OF ITS OWN: dropping the $18F46 call while still
        // clearing the status byte fails probe 1 at 10 bytes, the
        // display list's shift, and leaves 19BAA_BURST green.
        //
        // A SECOND MEASURED NEGATIVE: passing the record's index
        // WITHOUT the sign extension $19CE0 and $19CE2 spell out
        // passes this row and the burst row both. Every index the game
        // puts in these records is a small positive, so the board has
        // no way to tell; K5 stages $B3 to make the difference
        // visible, and the ROM's two `ext` instructions are the
        // authority rather than either test.
        "density": "4 probes, one of them the removal",
    },
    #{
        // $26CFA, THE SCENE PALETTES, and the window took a search
        // rather than a guess. $18CD2 calls it for a kind byte of $FF
        // and for no other value, and of the three screens that spawn
        // these marbles only ONE passes $FF: the congratulations screen
        // at $18A88. Attract's state 2 passes $FE and the high score
        // entry passes a player index, so neither reaches this at all,
        // and a row pointed at attract would have found no call.
        //
        // ONE PROBE, AT THE END OF A PLAYTHROUGH. A breakpoint on
        // $26CFA over the full-playthrough recording first hits at
        // frame 13687, with D3 at $1C and D2 at $FFFF - 28 marbles and
        // the $FF - and does not hit again in the 400 frames after it.
        // The screen is drawn once when the player finishes the game,
        // so one call is all there is to compare; asking for more would
        // report a count the recording cannot reach.
        //
        // THE WITNESS IS THE COLOR RAM, WHICH IS WRITE-ONLY HARDWARE
        // and therefore outside what this gate compares by default:
        // without the `also` below the row would run, find no writes
        // and be rejected for having no witness, which is the gate
        // working rather than a surprise. The range covers the eight
        // banks the routine paints, $B00202 through the last word of
        // bank 7 at $B00300.
        //
        // TEETH: taking set 0 for every bank, rather than the one the
        // random picks, fails the probe at 9 bytes. Six of the banks hold
        // two DIFFERENT color sets, so eight coin flips landing all
        // zero is the only way that break could pass, and the board
        // disagreed as soon as it ran. The two banks that hold
        // identical sets, 0 and 1, are why group G3 in
        // tests/test_attract.c samples bank 2 instead.
        "name": "26CFA",
        "at": 0x26CFA,
        "port": "sis_attract_palettes",
        "nargs": 0,
        "movie": "full_playthrough",
        "from": 13685,
        "probes": 1,
        "also": [[0xB00202, 0xB00302]],
        "density": "1 probe: the congratulations screen, drawn once",
    },
    #{
        // $28624, the score upload, and the row that goes with
        // $28608's: that one sets the request bits and this one spends
        // them. The witness is not in the record at all. What this
        // routine leaves behind is the field the printer filled in and
        // the cleared request byte, both in work RAM below the stack
        // floor, so the default comparison covers them without `also`.
        // FORTY PROBES, THREE OF WHICH DO ANYTHING, and the split is
        // worth knowing before trusting the count: swapping the two
        // modes failed probes 6, 19 and 31 and no others, so those
        // three carry a request bit and the other 37 walk the slots
        // with nothing set. Attract asks for an upload a few times a
        // second, which is what that ratio is.
        //
        // THE 37 ARE NOT WASTED. What they witness is the clear:
        // dropping it failed all 40, because the byte $28608 set is
        // still set when the comparison is taken. A row that only had
        // the three would check the digits and not the handshake.
        "name": "28624",
        "at": 0x28624,
        "port": "sis_score_upload",
        "nargs": 0,
        "from": 410,
        "probes": 40,
        "density": "40 probes, 3 with a request bit set",
    },
    #{
        // $28E3C, THE NUMBER PRINTER, and the one row of the three that
        // sees the digits. Everything it leaves behind is in work RAM
        // below the stack floor: the field the formatter fills, the two
        // position bytes and the cleared link in sis_textdesc. The blit
        // itself goes to $A03000 and is not compared here, which is what
        // $28232's note above is about: a row that compared video would
        // have caught the thunk-for-entry bug, and a row that compares
        // work RAM catches everything else.
        //
        // SIX LONGS. The upload above passes three literals, so what
        // varies between probes is the score, the column and the mode.
        "name": "28E3C",
        "at": 0x28E3C,
        "port": "sis_num_print",
        "nargs": 6,
        "from": 410,
        "probes": 40,
        "density": "40 probes from frame 410, every one writing digits",
    },
    #{
        // $28F28, the trim. One of its two tests is reachable only with
        // a field whose space sits at the limit, which no call the game
        // makes produces, so the host groups are what cover that half:
        // see group I in tests/test_score.c.
        "name": "28F28",
        "at": 0x28F28,
        "port": "sis_num_trim",
        "nargs": 2,
        "from": 410,
        "probes": 40,
        // 34 OF THE 40 ASKED FOR, with no drop note of any kind: the
        // scan simply runs out of calls in the window rather than
        // dropping any for crossing a frame. Worth knowing before
        // reading the count as 40, and worth not padding: every one of
        // the 34 compared and agreed.
        "density": "34 calls in the window from frame 410",
    },
    #{
        // $28F62, the placement. Its whole effect on work RAM is the
        // three bytes bios_desc writes, so a probe where the descriptor
        // already holds that position writes nothing the comparison can
        // see and the oracle skips it as silent.
        "name": "28F62",
        "at": 0x28F62,
        "port": "sis_num_place",
        "nargs": 3,
        "from": 410,
        "probes": 40,
        "density": "40 probes from frame 410, none skipped as silent",
    },
    #{
        // $253EC, THE SLOT STATE MACHINE, AND THE ARMS ITS DIFFERENTIAL
        // CANNOT REACH. diff_253ec stages the slot and plants a call, so
        // it sweeps the oscillator, the gate, the five skipping modes and
        // arms 0, 1 and 5 exactly. What it cannot stage is a slot whose
        // callees have real work to do: arms 2, 3, 8 and $A each end in
        // three or four ported routines reading board state the
        // differential leaves at zero, and arm $A reaches a DRIVE record
        // through $1F016 that a staged slot does not point at.
        //
        // The snapshot plant is what covers those: both runs see the
        // ROM's own slot, and the comparison is every write below the
        // stack floor rather than the four bytes a vector names.
        // ARM 0 ONLY, and a count that says so: a breakpoint over
        // attract's frames 200 to 3152 enters this routine 855 times and
        // the slot's mode is 0 on 752 of them, 4 on 48, 5 on 50 and 6 on
        // 5. A 40-probe window from 378 is therefore arm 0 and nothing
        // else, which a teeth pass proved the hard way: seven mutations
        // through the other arms all passed it. The rows below are the
        // answer, one per arm the game actually enters.
        "name": "253EC",
        "at": 0x253EC,
        "port": "sis_player_step",
        "nargs": 1,
        "from": 378,
        "probes": 40,
        "density": "40 probes from frame 378, arm 0",
    },
    #{
        // ARM 1, first entered at frame 5485 of the full playthrough:
        // the four roll calls with the two counters chasing.
        //
        // ATTRACT CANNOT DRIVE THIS. The same breakpoint over the
        // playthrough reaches modes 0 through 6 and 9; attract reaches
        // only 0, 4, 5 and 6, and the three it shares it enters far
        // later than the arm's own work begins.
        "name": "253EC_ROLL",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 5485,
        "probes": 6,
        "density": "6 probes from frame 5485, mode 1",
    },
    #{
        // ARM 2, first entered at frame 3633 of the full playthrough:
        // the animation step and the shadow's own guard.
        //
        // ATTRACT CANNOT DRIVE THIS. The same breakpoint over the
        // playthrough reaches modes 0 through 6 and 9; attract reaches
        // only 0, 4, 5 and 6, and the three it shares it enters far
        // later than the arm's own work begins.
        "name": "253EC_SHADOW",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 3633,
        "probes": 6,
        "density": "6 probes from frame 3633, mode 2",
    },
    #{
        // ARM 3, first entered at frame 2091 of the full playthrough:
        // the class countdown and its award fork.
        //
        // ATTRACT CANNOT DRIVE THIS. The same breakpoint over the
        // playthrough reaches modes 0 through 6 and 9; attract reaches
        // only 0, 4, 5 and 6, and the three it shares it enters far
        // later than the arm's own work begins.
        "name": "253EC_CLASS",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 2091,
        "probes": 6,
        "density": "6 probes from frame 2091, mode 3",
    },
    #{
        // ARM 4, first entered at frame 3760 of the full playthrough:
        // the reassembly test, read as a WORD.
        //
        // ATTRACT CANNOT DRIVE THIS. The same breakpoint over the
        // playthrough reaches modes 0 through 6 and 9; attract reaches
        // only 0, 4, 5 and 6, and the three it shares it enters far
        // later than the arm's own work begins.
        "name": "253EC_FALL",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 3760,
        "probes": 6,
        "density": "6 probes from frame 3760, mode 4",
    },
    #{
        // ARM 5, first entered at frame 3620 of the full playthrough:
        // the single counter counting down to the orient.
        //
        // ATTRACT CANNOT DRIVE THIS. The same breakpoint over the
        // playthrough reaches modes 0 through 6 and 9; attract reaches
        // only 0, 4, 5 and 6, and the three it shares it enters far
        // later than the arm's own work begins.
        "name": "253EC_SETTLE",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 3620,
        "probes": 6,
        "density": "6 probes from frame 3620, mode 5",
    },
    #{
        // ARM 6, first entered at frame 1033 of the full playthrough:
        // the chase gate on the master word and the status.
        //
        // ATTRACT CANNOT DRIVE THIS. The same breakpoint over the
        // playthrough reaches modes 0 through 6 and 9; attract reaches
        // only 0, 4, 5 and 6, and the three it shares it enters far
        // later than the arm's own work begins.
        "name": "253EC_TIMEUP",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 1033,
        "probes": 6,
        "density": "6 probes from frame 1033, mode 6",
    },
    #{
        // ARM 9, first entered at frame 4144 of the full playthrough:
        // $176D2 ahead of the animation step.
        //
        // ATTRACT CANNOT DRIVE THIS. The same breakpoint over the
        // playthrough reaches modes 0 through 6 and 9; attract reaches
        // only 0, 4, 5 and 6, and the three it shares it enters far
        // later than the arm's own work begins.
        "name": "253EC_M9",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "movie": "full_playthrough",
        "from": 4144,
        "probes": 6,
        "density": "6 probes from frame 4144, mode 9",
    },
    #{
        // $1101E, the master state machine. The differential drives all
        // seven arms by stepping over every callee; this drives the arm
        // ATTRACT ACTUALLY TAKES, with the callees running for real, and
        // compares every write below the stack floor.
        //
        // WHAT IT ADDS OVER diff_1101e: that script never lets a callee
        // run, which is what makes its sweep possible and is also its
        // limit - it pins the dispatch, the call order and the arguments
        // and says nothing about the state the arm leaves behind once
        // nineteen ported routines have written to it. A plant from the
        // ROM's own snapshot is the other half.
        "name": "1101E",
        "at": 0x1101E,
        "port": "sis_game_step",
        "nargs": 0,
        "from": 370,
        "probes": 40,
        "density": "40 probes from frame 370, the state attract holds",
    },
    #{
        // $1AD54, THE STRIP PAINTER, AND THE ONE CHECK ITS DIFFERENTIAL
        // CANNOT BE. diff_1ad54.rhai stages the strip record, the stream
        // table and the stream itself in RAM, which is what lets it
        // sweep the nine quadrant cases and both clip arms; what it
        // cannot stage is the REAL stream, which lives in the level ROM
        // start region at $08xxxx behind the slapstic and is reached
        // through a bank the previous strip's own tail call selected.
        // This row plants the call from the ROM's own snapshot, so both
        // runs read the real data through the real bank.
        //
        // THE FREE-RUNNING COMPARISON IS WHAT THIS REPLACES. Our painter
        // runs at 0.78x, so at any given frame of attract it has painted
        // MORE strips than Atari's: comparing the group block at frame
        // 316 reports 21 words differing with a correct port and would
        // report about the same with a wrong one. A plant from one
        // snapshot is the only way to hand both sides the same input.
        //
        // FRAME 312 IS WHERE ATTRACT ENTERS IT, measured with a
        // breakpoint rather than taken from the level-build windows in
        // build/memmap.h's note: those are the full playthrough's, and
        // attract's first strip is at 312 with the next three on
        // consecutive frames.
        "name": "1AD54",
        "at": 0x1AD54,
        "port": "sis_strip_paint",
        "nargs": 5,
        "from": 312,
        "probes": 40,
        "density": "40 probes from frame 312",
    },
    #{
        // $29CCE, THE DRIVE-RECORD WALK, AND THE ONE WINDOW IN ATTRACT
        // WHERE AN ARM FIRES. The routine is entered from frame 378 and
        // walks 25 records on every frame after it, but the nine
        // records live at frame 400 carry flavors $11 and $1A through
        // $1D - four edges and one the table has no arm for - and the
        // demo marble comes within their windows exactly once per
        // 3095-frame attract pass. Measured, not guessed: a breakpoint
        // on the tail's x-restore at $2B200 and its y twin at $2B216,
        // neither reachable unless an arm raised a flag, first stops at
        // frame 966 and not again until 4061.
        //
        // FIVE ROWS OVER THE PLAYTHROUGH WERE WRITTEN AND DELETED. The
        // live record table does carry $12 and $15 on level 1, $20 and
        // $21 on level 2, $17 and $18 and then the goal with both
        // steering walls on level 3, and rows at 2000, 4400, 5200, 6000
        // and 8000 each collected their full 24 probes and passed. They
        // could not FAIL: a walk that matches no record still writes
        // the entry clear at $29D36, so every probe was collected and
        // every probe compared that clear and nothing else. Breaking
        // the $12 threshold, the $20 launch column, the $17 span, the
        // steer fold's scale and the eater's scale was caught by none
        // of the five.
        //
        // WHAT COVERS THE ARMS INSTEAD is diff_29cce.rhai, whose 114
        // probes a leg stage the records directly and are refereed by
        // Atari's own leg, and tests/test_proxwalk.c for the cues, the
        // goal's two forks and $2648C. Both were teethed: 5 of 5 and
        // 9 of 9.
        //
        // AND THIS ROW'S OWN TEETH ARE TWO OF FOUR. Dropping the entry
        // clear at $29D36 fails it and so does dropping the epilogue's
        // x negation; the y negation and the firing arm's velocity
        // gate are not reached by the twelve calls, so those two edits
        // pass. The ab_sub row catches the x negation as well, which
        // leaves the entry clear as what this row alone can see.
        "name": "29CCE",
        "at": 0x29CCE,
        "port": "sis_proxwalk",
        "shim": "rom3_29cce",
        "nargs": 1,
        "from": 960,
        "probes": 12,
        "density": "12 probes from frame 960, the window holding attract's one firing call at 966",
    },
    #{
        // $288F8, the three-way cue, AND THE ROUTINE THE WITNESS-SHARING
        // TEST TURNED DOWN. routines.rhai records it: Atari's copy
        // changes no work RAM at all, so an ab_sub row had nothing to
        // compare and the candidate was backed out. The cue goes to
        // $FE0000, write-only hardware, and `also` is how a row names
        // it - the same mechanism $158AC's row below uses, and the
        // reason this address is portable now when it was not then.
        "name": "288F8",
        "at": 0x288F8,
        "port": "sis_288f8",
        "nargs": 0,
        "movie": "all_levels",
        "from": 190,
        "probes": 1,
        "also": [[0xFE0000, 0xFE0002]],
        // ONE PROBE, AND IT TAKES THE FIRST ARM. The call is at frame
        // 204, from $288CA inside the deadman $28788, with the count at
        // $30 - 48, two units of twelve and then some, so the cue is
        // $67. THERE IS NO SECOND CALL THROUGH FRAME 11,203, which a
        // breakpoint over the movie settles rather than an estimate:
        // one call, then eleven thousand frames of nothing. So the
        // window is one call wide however it is widened, and the other
        // two arms are group F1's to cover, not this row's.
        //
        // TEETH: asking for $66 instead of $67 fails this probe at 1
        // byte, so the cue id itself is compared and not merely the
        // fact that something was written.
        "density": "1 probe, the first arm, count 48",
    },
];

// $15884 HAS NO ROW YET AND IS NOT BLOCKED, which is a correction: this
// note read "CAN NEVER HAVE A ROW HERE" and gave a reason that was true
// of the default comparison and not of the oracle. The row was written
// and run, found 6 calls from frame 2200 of all_levels, and failed with
// "no probe ran" because every one of them wrote nothing comparable.
//
// WHAT IS ACTUALLY TRUE is the first half of the old note: the whole
// output is two numbers handed to $158AC, which hands them to $23C,
// whose $4C8A puts a word in $FE0000, the sound processor's latch. That
// is hardware, outside the RAM, cart RAM, playfield, motion-object,
// alpha and palette spans this oracle compares BY DEFAULT.
//
// `also` IS THE ANSWER AND IT WAS ALREADY IN THE FILE. $158AC's row
// above names $FE0000 back into the comparison and passes on 12 probes,
// failing all 12 when the cue is bumped by one. The same clause would
// work here; the row is not written because the pair's own content, two
// cues in order with the level gate between them, would then be read
// through the latch's single word, and whether two writes land in a
// window is a weaker statement than tests/test_sndcue.c's A through D
// already make. Write it when a latch-visible divergence is suspected.

// $158CC HAS NO ROW YET, but it is no longer blocked. The reason was
// the LINK rather than its declined shell - a census says the decline
// is free on this path, $121B8 being entered 113 times by frame 662 and
// not once from the marble walk - and the link failed because adding
// w121b8.c dragged sis_proxwalk, sis_pairswap, sis_planehit and sis_ranim live,
// whose struct copies lowered to memcpy. All four of those copies were
// `struct sis_kill k = r->kill` tweaking two ints; clear and grant are
// arguments now and ROM3 links with the whole subtree forced live at
// 50,482 bytes of 128K. src/rom3.c has the measurement. Add the row
// with the shim.

// NO `unreachable` HERE: unlike ab_sub, this oracle resolves the shim
// before anything else, so a row for an unsubstituted routine throws
// rather than being skipped. A withheld routine has to be a note.

// THE TYPE $0F PAIR IS NOT HERE, and the rows were written and run
// rather than reasoned away. A call census found the window first this
// time: $19E42 takes 0 calls in the whole of attract against 6398 under
// the recording, first at frame 10736, and $19BAA 5367 from frame 179
// with its body live only inside the level 5 window.
//
// $19E42's ROW FOUND THREE REAL PORT BUGS before it was taken out, and
// that is the record worth keeping. It opened at 33 of 60 probes
// differing on 20 bytes each, and each round of addresses named the
// next cause - every one read off $264AA's own instructions:
//
//   20 -> 3   the emit cursor belongs in $40074E and the parity in
//             $400988 ($264BA, $264C0), which the port held only in a
//             local, and the zero prologue clears ONE word per
//             six-byte triple ($264F6) where emit3(&cur, 0, 0, 0)
//             cleared three.
//    3 -> 1   the parity cell is a LONG, not a word: ours put the 1 at
//             $400989 where the ROM puts it at $40098B.
//    1 -> 1   the parity FLIP belongs at the top of the inner arm,
//             $26976 right after $26972's test, where the port had it
//             two conditions deeper and so fed the second height call
//             an un-toggled parity. Right on the ROM's listing, green
//             on make check, and it moved this byte NOT AT ALL.
//
// ONE BYTE IS STILL OPEN, AND THE WRITE SEQUENCE IS NOW KNOWN. Both
// sides were printed from one snapshot on record $401A68:
//
//   ROM   $26902->1  $2697c->0   x3, alternating, ending 0
//   OURS  $35baa->1  $35baa->0  $35baa->1, ending 1
//
// SIX WRITES FROM TWO PCs AGAINST THREE FROM ONE. The single PC is
// GCC tail-merging the two identical at_put32 sites - the assignment's
// and the flip's - into one block, which is why ours cannot be told
// apart by address. The count is the finding: our loop reaches the
// parity path three times where the ROM reaches it six, so it runs
// half as many assign/flip pairs, and the record writes agree anyway
// because the rows it skips emit nothing.
//
// COUNTED, AND THE TEST IS FOUND. Marking the two sites apart by VALUE
// - the PC cannot do it, because at_put32 is a static inline and the
// traced PC is its own store, shared by every caller at every -O level
// - shows our side running the assignment three times and THE FLIP NOT
// ONCE. So the arm behind `local_c - 0x10 <= h` is never entered where
// the ROM's $26972 BLT falls through on all three rows.
//
// THE OPERANDS, probed whole: local_c 267 and h -448, so 251 <= -448 is
// false. For Atari, h >= local_c - $10. h is the suspect - it is
// sis_height's answer minus s19, a table lookup and a scroll, where
// local_c is carried in - and $26940's `sub.w -$C(A6),D7` then
// `move.w D7,-$A(A6)` is the ROM's own h, so D7 is what sis_height
// should return. src/phys.c carries this at the test.
//
// TWO TRAPS COST A RUN EACH, noted so the next probe avoids them:
// seeding st->parity from the cell makes it an INPUT, so marker values
// written through it come back as the next call's parity and the row
// window moves between runs; and two adjacent at_put32 calls to one
// address lose the first to dead-store elimination, so a probe can
// carry ONE value per point.
//
// Five theories were wrong before this - a carried cursor, the flip's
// position, the sound delivery, a seeded parity, a persisting s19 -
// and every one was reasoned rather than counted.
//
// The rest of what is known, read off the board:
//
//   - the ROM writes that long at exactly two PCs, $26902 for the
//     `(l6 ^ r) & 1` assignment and $2697C for the `^= 1` toggle, both
//     through the frame pointer $264C0 set up. The port does both.
//   - the arm is not the problem. Per record the class bytes are
//     $4019F8 cx $39, $401A30 cx $37, $401A68 cx $31, $401AA0 cx $2F,
//     so only the first and third take the sight arm - which is what
//     the port computes too, and why the failing probes are the third
//     record and not the second.
//   - EVERY OTHER WRITE IN THE CALL AGREES, the emitted rows included.
//     The ROM's three inner iterations end on 0 and ours on 1, so our
//     scan runs one fewer toggle on a path whose output is identical.
//
// Closing it means comparing $26900..$26AC2 against the loop in
// sis_sight instruction by instruction; the guard before the ROM's
// toggle is a single CMP.L/BLT where the port has two tests. Note also
// that this byte cannot change the game: the ROM recomputes parity from
// (l6 ^ r) before each use, so the cell's carried value is never read.
// It is still a byte, which is why nothing is substituted on it.
//
// SO NEITHER IS SUBSTITUTED, and the three fixes are in and green
// without them. Filed as project-sisyphus-zuc7. Put the row back the
// moment that byte is understood: it is written and it works.
//
// $19A40, the planter, would not have earned a row either way: 86 calls,
// and it writes only when it finds a free record, which is $14C46's
// problem over again.

// $1844A IS NOT HERE YET, AND THE REASON IS THE WINDOW RATHER THAN THE
// PORT. The row was written and run: level 4, `from` 6200, 40 probes.
// 37 agreed and 3 - probes 1, 16 and 21 - reported 16 bytes each where
// the ROM wrote and ours wrote NOTHING. All three name the same cells,
// and none of them is a cell this routine touches: $4003A8 is
// sis_inputdbnc, $4003F2 and $4003F4 sit on sis_heartbeat, and the rest
// are scroll and player bytes. That is the signature of a ROM-side
// window that ran PAST the return and swept up the main loop's own
// work, not of a divergence - and $10FEC's heartbeat bump is outside
// the IRQ_LO/IRQ_HI filter, so nothing catches it.
//
// SO THE ROUTINE STAYS UNSUBSTITUTED. A row that cannot tell an
// over-run from a divergence cannot clear a substitution, and $1844A
// has no other board instrument - attract never enters it. Filed as
// project-sisyphus-7sbj with the probe numbers and the cell list.

// $189E2 AND ITS LEAF $18A1E WERE BOTH OUT, and the note that said so
// stood here. It was right about attract and wrong about the board: the
// HUD records at sis_hudrec are dead for the whole of attract - 477
// calls to $189E2 between frames 300 and 1630 with not one write below
// the stack floor, every record's `live` byte holding $FF and
// sis_textpos returning on its first test - but "attract" was never the
// same thing as "the board". Both are rows above now, driven from the
// recording, where record 0 is live for the entire played game. The
// staged vectors did not become wrong; they stopped being all there is.
//
// THE LESSON IS WORTH MORE THAN THE TWO ROWS. A routine written off as
// having no live window may only have no window IN ATTRACT, and every
// such verdict in this file was reached before a movie could drive it.
// $14C46 was the third and is a row above too. Re-ask the question
// before trusting one of these notes.

// NOT HERE, AND THE REASON IS STRUCTURAL. $1A80A is the sort COMPARE:
// its effect is its RETURN VALUE and it writes nothing of its own, so a
// write-trace oracle is the wrong instrument - 2 of 300 scanned calls
// recorded writes and both were the VBLANK handler's, picked up because
// the window crossed an interrupt. IT NEEDS THE ANSWER COMPARED, NOT
// THE WRITES, and no row here can ever do that.
//
// THAT MATTERS MORE THAN IT USED TO. ab_sub was the only board
// instrument that compared d0, and $1A80A has now retired from it under
// drift - substituting more of its neighbours moved the two machines
// apart. So this routine is down to its host differential alone, and it
// is the concrete case for an instrument that plants the ROM's entry
// against ours on ONE machine and compares the answer.
//
// $14C46 WAS NAMED HERE TOO AND NO LONGER BELONGS. The note read that
// it writes below the stack in none of its 22 calls between frames 300
// and 1628, so no window had been found - which was the attract-only
// verdict the paragraph above warns about. The movie overturned it and
// it has had a row of its own since.

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

fn belong(v) {
    [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]
}

// WHAT THE ROUTINE LEFT BEHIND, not the sequence it took to get there.
// Every comparable write is folded BYTE BY BYTE in order, so the result
// is the final value of each byte the window touched.
//
// COMPARING THE SEQUENCE INSTEAD WAS THE FIRST VERSION AND IT WAS
// WRONG, which $13ADE caught on the first run. Its head reseeds +$57 to
// $30 when it holds $64, and then decrements: the ROM writes 48 and
// then 47, two stores. GCC knows the value and drops the dead first
// store, so our port writes 47 once. The final state is identical and
// nothing can observe the difference - the intermediate value is live
// for a few cycles inside a routine that holds no lock. A sequence
// comparison reports that as a divergence; a final-state comparison
// reports what correctness actually requires.
//
// The PC is not part of the key either - the two routines are different
// code at different addresses - and is used only to drop the interrupt
// handler's own writes.
// A POINTER IS TRANSLATED WHEREVER IT IS WRITTEN, and not only in the
// fields a row declares. `seqptr` names a field because seq_in has to
// write one back into memory before our run; the comparison needs no
// name, because a long whose VALUE lands inside one of our carried
// arrays can only be a pointer into it, and Atari's leg never writes a
// value in that range at all.
//
// WHY IT IS NOT LEFT TO THE ROWS: six gate runs in one night each found
// the next field that happened to hold a list, in a row that had no
// reason to declare anything - the mini cursor, the award frame, the
// enemy sequence, then script_5A in three more. The declaration was
// never the thing being tested.
//
// IT WORKS ON THE ASSEMBLED LONG AND NOT ON EACH WRITE, because a
// cursor is often stored as TWO WORD WRITES: the field carries SIS_BE, so
// gcc splits the store, and $14E92 kept reporting three bytes of
// $020FAA against our $04564A while a value-level translation saw only
// two halves. Assembling each even four-byte run puts the two shapes
// back together.
fn final_state(outcome, also, except, ours) {
    let st = #{};
    let starts = [];
    for w in outcome.writes() {
        if comparable(w.addr, also) &&
           !(w.pc >= global::IRQ_LO && w.pc < global::IRQ_HI) {
            // Big-endian, most significant byte first, which is how the
            // 68000 lays a word or a long down.
            let i = 0;
            while i < w.width {
                let shift = (w.width - 1 - i) * 8;
                let byte = (w.value >> shift) & 0xFF;
                if !excluded(w.addr + i, except) {
                    st["$" + (w.addr + i).to_hex()] = byte;
                }
                i += 1;
            }
            if w.addr % 2 == 0 { starts.push(w.addr); }
        }
    }
    for at in starts {
        let v = 0;
        let whole = true;
        let i = 0;
        while i < 4 {
            let k = "$" + (at + i).to_hex();
            if !st.contains(k) { whole = false; break; }
            v = (v << 8) | st[k];
            i += 1;
        }
        if !whole { continue; }
        let tv = seq_xlate(v, ours, global::SEQ_ROM_ADDRS);
        if tv != v {
            let b = belong(tv);
            i = 0;
            while i < 4 {
                st["$" + (at + i).to_hex()] = b[i];
                i += 1;
            }
        }
    }
    st
}

// The number of comparable writes, kept apart from the state so a probe
// that wrote nothing cannot pass as agreement.
//
// IT COUNTS BYTES THAT SURVIVE `except`, NOT WRITES THAT REACH IT. A
// call whose only comparable write is an excepted pointer has nothing
// left to compare, and counting it as a probe would let it agree with
// anything: both sides reduce to an empty state. Counting it as nothing
// instead makes the scan rewind and look for a call that writes
// something a row can check, which is the same treatment a call that
// wrote nothing at all gets.
//
// NAME THE EDIT THAT MAKES IT FAIL, and it was run rather than argued:
// widening $13966's `except` to the whole RAM band [$400000, $402000)
// empties every probe's state. With this test here all seven calls
// count as writing nothing and the row FAILS "no probe ran". With it
// dropped and kept only in final_state, the same seven become four
// probes agreeing on an empty state against an empty state, and the row
// prints ok. Narrowing the range back to the four cursor bytes restores
// 4 probes agreeing.
//
// IT CHANGES NOTHING AT THE RANGE THE ROW ACTUALLY USES: no call in
// that window writes the cursor and nothing else, so the count is 4
// either way. The stricter rule is here for the row that does.
fn witness(outcome, also, except) {
    let n = 0;
    for w in outcome.writes() {
        if comparable(w.addr, also) &&
           !(w.pc >= global::IRQ_LO && w.pc < global::IRQ_HI) {
            let i = 0;
            while i < w.width {
                if !excluded(w.addr + i, except) { n += 1; }
                i += 1;
            }
        }
    }
    n
}

// Rendered for a finding: every byte the two runs disagree on.
fn diff_state(a, b) {
    let out = [];
    for k in a.keys() {
        if !b.contains(k) { out.push(k + ": rom=" + a[k] + " our=-"); }
        else if a[k] != b[k] { out.push(k + ": rom=" + a[k] + " our=" + b[k]); }
    }
    for k in b.keys() {
        if !a.contains(k) { out.push(k + ": rom=- our=" + b[k]); }
    }
    out.sort();
    out
}

fn joined(xs) {
    let s = "";
    for x in xs { s += x + " "; }
    s
}

// WHO WROTE A SPAN, in one outcome. Not called by the gate: this is
// the handle for a failing row, appended to the fails.push message
// above for as long as a diagnosis needs it.
//
// IT IS WHAT ENDED THE $158CC DIAGNOSIS, after the addresses alone had
// supported two confident and opposite wrong answers. Four bytes of
// `rom=- our=0` in a type $0F record read first as another routine's
// write drifting into the window and then as a real divergence; the
// PCs said neither, naming sis_177f8's ENTRY, which is a push. Reach
// for this before theorising about a set of addresses.
fn pcs_in(outcome, lo, hi) {
    let out = [];
    for w in outcome.writes() {
        if w.addr >= lo && w.addr < hi {
            out.push("$" + w.addr.to_hex() + "<-$" + w.value.to_hex() +
                     "@pc$" + w.pc.to_hex() + "/w" + w.width);
        }
    }
    out
}

// ONE ROUTINE, FOR THE DEVELOPMENT LOOP, and the whole table as the
// gate - the same contract ab_sub.rhai has, for the same reason: each
// row boots its own machine and warms to its own frame, so the table is
// slow serially and trivially parallel per routine.
//
// Unset, empty or absent means all of them, so a build that forgets the
// flag checks everything rather than nothing.
let ONLY = "";
try { if params.only != () { ONLY = "" + params.only; } } catch { ONLY = ""; }
if ONLY != "" { print("effects: ONLY " + ONLY); }

let fails = [];
let summary = [];

let ran = 0;

for r in rows {
    if ONLY != "" && r.name != ONLY { continue; }
    ran += 1;
    // OPTIONAL, AND OFF BY DEFAULT. A row that sets `answer` has its
    // D0 compared as well as its writes, and a call that wrote nothing
    // still counts as a probe - which is the only way a routine whose
    // whole effect is its return value can be covered here. Rows
    // without it behave exactly as before.
    let WANT_ANSWER = false;
    if r.answer != () { WANT_ANSWER = r.answer; }
    // HOW WIDE THE ANSWER IS, and 16 is only the common case. See the
    // comparison below for why the default is a word; $1CC62 is the row
    // that needed the other width, because its answer is a 16.16 height
    // whose HIGH word is the corner height and whose caller at $25A56
    // stores the whole long into a record's `ground`. Comparing a word
    // there would agree on every height in the game and only notice the
    // sub-tile remainder.
    let ANSWER_MASK = 0xFFFF;
    if r.answer_bits != () {
        if r.answer_bits == 32 { ANSWER_MASK = 0xFFFFFFFF; }
        else if r.answer_bits != 16 {
            throw r.name + ": answer_bits is 16 or 32, not " + r.answer_bits;
        }
    }
    // The row's own additions to the compared set, empty for all but
    // the one row whose output sits above the stack floor. See
    // comparable().
    let ALSO = [];
    if r.also != () { ALSO = r.also; }
    let EXCEPT = [];
    if r.except != () { EXCEPT = r.except; }
    let m = open_lenient("marblemadness", SET);
    m.load_elf(ELF);
    // THE WITNESS IS BUILT ON THE TRACE, so this is not optional:
    // without it every outcome reports write_count 0 and each probe
    // looks agreed while establishing nothing.
    m.trace(true);
    m.detect_hangs();

    // PLANT THE SHIM, NOT THE PORT, and that is a correctness fix
    // rather than a preference. A port's signature is not the ROM's:
    // sis_accum takes (slot, delta, FLAG) where $28608's frame holds
    // only the first two, because the score-request cell is a map
    // constant the SHIM supplies. Planting straight to the port left
    // that argument zero and the routine wrote address $0 instead of
    // $40039C - which the live-routine trial caught on 35 of 40 probes
    // and which looked exactly like a port bug.
    //
    // It also closes the one gap this oracle had against ab_sub: the
    // shim's argument marshalling is now on the path, so a shim that
    // passed the wrong constant would show here too.
    // NOT SUBSTITUTED IS SKIPPED, NOT FAILED. Most rows here name
    // routines that moved to old-ports/, so their shims left the image
    // and return one at a time as each is rewritten. Throwing on the
    // first absent one would make this gate unusable for the whole
    // rewrite; deleting the rows would lose their measured warmups and
    // witnesses, which are the expensive part and still true.
    //
    // IT PRINTS, so "did not run" never reads as "agreed". The summary
    // counts these by name, so a routine that quietly stops being
    // substituted still shows up.
    //
    // THE NAME IS NOT ALWAYS THE SHIM. A row may carry a `_SUFFIX` to
    // say which driver it uses, because one routine can want two rows
    // here: planting the call means the same entry can be checked from
    // attract and from a recorded game, which reach different arms.
    // Such a row names its shim with `shim`, since `rom3_1b12a_movie`
    // is not a symbol and the skip above would hide the row forever.
    // EVERY ROW NEEDS THESE NOW, because final_state translates a
    // written pointer whether or not the row declares the field.
    let SEQ_OURS = seq_ours(m);
    let shim_name = if r.shim != () { r.shim } else { "rom3_" + r.name.to_lower() };
    let shim = ();
    try { shim = m.address(0, shim_name); } catch { shim = (); }
    if shim == () {
        print("  $" + r.name + " SKIPPED: no " + shim_name +
              " in the image, so this routine is not substituted");
        continue;
    }
    // A row that names a movie replays it to reach `from`; one that does
    // not warms through attract as before. See movie_path's note for why
    // a played game is safe here and is not in ab_sub.
    if r.movie != () { m.load_movie_lenient(movie_path(r.movie)); }
    m.run_frames(r.from);

    // ARMING THE STATE, FOR A ROUTINE NO SESSION ENTERS. A row with `arm`
    // pokes bytes into the warmed machine before the scan, so Atari's own
    // code goes on to reach a routine the recordings never bring it to.
    // $13D38 is the case that needed it and its row says why.
    //
    // WHAT THIS DOES NOT WEAKEN is the comparison, and that distinction
    // is the whole justification. The poke happens BEFORE the scan, so
    // the snapshot each probe takes is still at Atari's own call with
    // Atari's own arguments, and both runs still start from that one
    // snapshot - byte-identical input by construction, exactly as for
    // every other row. Nothing here plants a call or writes a record
    // field the routine reads back.
    //
    // WHAT IT DOES WEAKEN is REACHABILITY, which a row has to own
    // honestly. An ordinary row proves the game gets here; an armed row
    // proves only that IF it gets here the port agrees. A row must
    // therefore poke the smallest thing that opens the path - a mode
    // byte, a counter - and never a value the routine then reads as
    // input, or it is comparing two runs against a fixture rather than
    // against the game. The bytes a row arms are listed in its own note.
    if r.arm != () {
        for p in r.arm { m.write_bytes(0, p[0], [p[1]]); }
    }

    let probes = 0;
    let agreed = 0;
    let silent = 0;
    let overran = 0;
    let crossed = 0;
    let scanned = 0;

    // THE SCAN CAP IS WHAT A SPARSE ROUTINE NEEDS. A probe costs about
    // 62ms measured, so the count is never time-bound - it is bound by
    // how many calls the window supplies that DO something. $1B5C2
    // writes on 7 calls in 300, so it needs to look at many to collect
    // a few, while $18DCA writes on every one.
    while probes < r.probes && scanned < 2000 {
        scanned += 1;
        let ok = true;
        try { m.run_until(0, [r.at], 300); } catch { ok = false; }
        if !ok || m.pc(0) != r.at { break; }

        let sp = m.regs(0)["A7"];
        let ret = rd(m, sp, 4);
        let args = [];
        let k = 0;
        while k < r.nargs { args.push(rd(m, sp + 4 + k * 4, 4)); k += 1; }

        let base = m.snapshot();

        // ATARI'S RUN. run_until_observed brackets the trace itself;
        // bracketing by hand is what inflates a witness.
        let f0 = m.frame_count();
        let w = m.run_until_observed(0, [ret], 300);

        // DID A VBLANK LAND INSIDE THE WINDOW? If one did, the trace
        // holds everything the HANDLER did as well, and our planted
        // call - which runs with interrupts masked - holds none of it.
        // Every such byte reads as "the ROM wrote this and we did not".
        //
        // THE IRQ_LO/IRQ_HI FILTER CANNOT CATCH THAT, which is what
        // $1844A took three wrong theories to establish. It drops
        // writes whose PC is in the handler's own 48 bytes, and the
        // handler CALLS things: the disputed bytes on its probes were
        // written from $26DB2, $28C46, $1AC46, $28956 and $28844, none
        // of them inside $1844A and none inside the filtered span.
        // Widening the filter to cover them would mask real writes by
        // the routine to the same cells.
        //
        // A ROUTINE LONG ENOUGH TO SPAN A FRAME is the case this
        // affects, which is why $1844A hit it and the short leaves
        // never did: 36 records and four callees. Dropping the probe
        // is right - the window is simply not readable - and a routine
        // that cannot finish inside one frame will report no probes,
        // which is the honest answer rather than a false green.
        // THE HANDLER'S OWN WRITES ARE THE SIGNAL, not the frame count:
        // $10116 bumps $400016 and $400014 on EVERY interrupt, so a
        // write from inside IRQ_LO..IRQ_HI appearing in the trace is
        // proof one ran, whether or not the frame counter ticked. The
        // frame-count test caught three of $1844A's four bad probes and
        // this catches the fourth - an interrupt inside a frame rather
        // than at its boundary.
        let irq = false;
        for x in w.writes() {
            if x.pc >= global::IRQ_LO && x.pc < global::IRQ_HI {
                irq = true;
            }
        }
        if m.frame_count() != f0 || irq {
            m.restore(base);
            try { m.run_until(0, [ret], 300); } catch { }
            if m.pc(0) == r.at { m.step(); }
            crossed += 1;
            continue;
        }

        // DID IT ACTUALLY STOP AT THE RETURN? An observed run that ran
        // out of frames instead leaves the PC somewhere else and its
        // witness holds whatever the main loop did meanwhile, which a
        // comparison cannot tell from a divergence.
        //
        // Nothing has ever been observed to over-run - this was written
        // for $1844A and fired on none of its probes - but it is cheap
        // and the failure it describes is real and silent.
        if m.pc(0) != ret {
            m.restore(base);
            try { m.run_until(0, [ret], 300); } catch { }
            if m.pc(0) == r.at { m.step(); }
            overran += 1;
            continue;
        }

        let rom_fx = final_state(w, ALSO, EXCEPT, SEQ_OURS);
        let rom_n = witness(w, ALSO, EXCEPT);
        // THE ANSWER, FOR ROWS THAT DECLARE ONE. The run stopped AT the
        // return address, so D0 holds what the routine is handing back.
        // Captured before the rewind below, which discards it.
        let rom_d0 = if WANT_ANSWER { m.regs(0)["D0"] } else { 0 };

        // A WRITE-LESS CALL IS STILL A PROBE WHEN THE ANSWER IS THE
        // EFFECT. $17CB8 is the case that forced this: twelve calls,
        // all in frame 943, every one of them missing and so writing
        // nothing to sis_prox_idx - yet each returns 1, 2, 4 or 0, and
        // a walk that tested the wrong array would answer differently.
        // Without this the routine has no row at all, and the same was
        // true of every `int32_t` port over a record.
        //
        // A ROW WITHOUT `answer` IS UNCHANGED, which matters: the
        // write-less skip is what keeps a vacuous window from reading
        // as agreement, and thirty-five rows depend on it.
        if rom_n == 0 && !WANT_ANSWER {
            // A call that did nothing is not a probe. Rewind, let the
            // ROM's own run stand, and look for the next one.
            m.restore(base);
            try { m.run_until(0, [ret], 300); } catch { }
            if m.pc(0) == r.at { m.step(); }
            silent += 1;
            continue;
        }

        // OUR RUN, FROM THE SAME BYTES. The arguments are rebuilt onto
        // the scratch stack rather than reused in place, so what our
        // routine reads is the ROM's own longs.
        m.restore(base);
        let bytes = [];
        for a in args { bytes += belong(a); }
        if bytes.len() > 0 { m.write_bytes(0, CALL_SP + 4, bytes); }
        // See SEQ_ROM_ADDRS: the same object, at a different address in
        // each image.
        if r.seqptr != () {
            for rec in seq_bases(r, args) {
                seq_in(m, rec, r.seqptr, SEQ_OURS);
            }
        }
        // AND THE CELLS THAT HOLD ONE DIRECTLY. A sequence pointer is not
        // always a record field: sis_draw_frame is four bytes of RAM
        // holding a pointer to a drawreq row, which upload.c reads as
        // one. Those have no base to be an offset from, so they are
        // named outright and translated at offset zero.
        if r.seqcells != () {
            for cell in r.seqcells { seq_in(m, cell, [0], SEQ_OURS); }
        }
        let c = m.plant_call(#{
            "entry": shim,
            "stack": CALL_SP,
            "sentinel": SENTINEL,
            "max_frames": 300,
        });
        let our_fx = final_state(c, ALSO, EXCEPT, SEQ_OURS);
        if r.seqptr != () {
            for rec in seq_bases(r, args) {
                our_fx = seq_out(our_fx, rec, r.seqptr, SEQ_OURS);
            }
        }
        if r.seqcells != () {
            for cell in r.seqcells {
                our_fx = seq_out(our_fx, cell, [0], SEQ_OURS);
            }
        }
        let our_d0 = if WANT_ANSWER { m.regs(0)["D0"] } else { 0 };

        probes += 1;
        let d = diff_state(rom_fx, our_fx);
        // THE ANSWER IS COMPARED AS A WORD BY DEFAULT, because that is
        // the width most of the ROM's callers test: $17CB8's result
        // reaches `tst.w` and the high half of D0 is whatever the
        // routine last left there. Comparing the long there would report
        // a difference in bits no caller reads.
        //
        // A ROW WHOSE CALLER READS THE LONG SAYS answer_bits: 32, and
        // $1CC62 is why the choice is per row rather than fixed either
        // way. Both widths are wrong somewhere.
        let ans_bad = WANT_ANSWER &&
                      (rom_d0 & ANSWER_MASK) != (our_d0 & ANSWER_MASK);
        if d.len() != 0 || ans_bad {
            let why = if ans_bad {
                ", answer $" + (rom_d0 & ANSWER_MASK).to_hex() + " against $" +
                (our_d0 & ANSWER_MASK).to_hex()
            } else {
                ""
            };
            fails.push(r.name + " probe " + probes + " args " + args +
                       ", " + d.len() + " bytes differ" + why +
                       (if d.len() != 0 { "\n      " + joined(d) } else { "" }));
        } else {
            agreed += 1;
        }

        // PUT ATARI'S RESULT BACK so the timeline stays genuine: rewind
        // and let the ROM's own routine run, discarding the planted
        // call's state. A planted call's writes must not be what the
        // next probe reads.
        m.restore(base);
        try { m.run_until(0, [ret], 300); } catch { }
        if m.pc(0) == r.at { m.step(); }
    }

    // THE LINE tools/ab_summary.py READS, shaped like ab_sub's so the
    // two gates report the same way: "$NAME ok: N probes agree".
    if probes > 0 && agreed == probes {
        summary.push("  $" + r.name + " ok: " + probes + " probes agree");
    }
    if silent > 0 {
        summary.push("  note: $" + r.name + " saw " + silent +
                     " calls that wrote nothing, not counted as probes");
    }
    if overran > 0 {
        summary.push("  note: $" + r.name + " dropped " + overran +
                     " calls whose window ran past the return, not" +
                     " counted as probes");
    }
    if crossed > 0 {
        summary.push("  note: $" + r.name + " dropped " + crossed +
                     " calls whose window crossed a frame, not counted" +
                     " as probes - the handler's own writes are not" +
                     " the routine's");
    }
    if probes == 0 {
        fails.push(r.name + ": no probe ran - the window at frame " +
                   r.from + " supplied no call that writes (" +
                   r.density + ")");
    }
}

for s in summary { print(s); }
print("effect oracle: " + ran + " routines, " + fails.len() + " findings");
for f in fails { print("  " + f); }
if ran == 0 {
    throw "effect oracle: ONLY " + ONLY + " matched no row in the table";
}
if fails.len() != 0 {
    throw "effect oracle: " + fails.len() + " findings";
}
