// cycles_planted.rhai - cost a routine ab_cycles cannot reach.
//
// WHY THIS EXISTS. ab_cycles warms two machines and times each one's own
// calls, which needs both to be running the same part of the game. For a
// routine gated on the LEVEL WORD that is impossible: $1912C wants it at
// 4 and $1844A at 3, neither runs in attract or the diagnostic menu, and
// driving both from the all-levels recording puts the control machine on
// level word 4 and the substituted one on 1 - the open-loop drift in a
// played game is wide enough to change which level is being played. Our
// port then returns on its gate while Atari's walks nine records, and
// the ratio compares a gate check with a full walk. $1912C read 0.03x
// that way, which is a vacuous number rather than a fast one.
//
// SO BOTH CALLS ARE PLANTED FROM ONE SNAPSHOT, the way
// oracle_effects.rhai compares writes: warm once, snapshot, run Atari's
// entry, restore, run our shim. The two see byte-identical memory, so
// the gate resolves the same way for both and the costs are comparable
// by construction. There is no second run to drift from.
//
// BY HAND RATHER THAN plant_call, because a CallOutcome carries writes
// and no cycle count, and the machine exposes no cycle counter either.
// m.step() steps ONE CYCLE - ab_cycles.rhai's own wrapper split depends
// on that - so counting steps to the sentinel IS the cost.
//
// THE ARGUMENTS ARE PLANTED TOO, AND THEY DID NOT USED TO BE. This file
// began with $1912C and $1844A, which take NO arguments, so planting a
// return sentinel and nothing else was complete - and the omission was
// invisible. The t789 movement family then arrived, every one of which
// takes a record pointer, and each read its argument from whatever the
// snapshot left at CALL_SP+4. That was ZERO, so nine routines were
// costed walking a record at address 0.
//
// IT LOOKED LIKE A PORT BUG, which is how it was found: $198BC read
// 2.15x against its sibling $19692's 0.79x, the two being the same
// search with a different budget. Reading both disassemblies side by
// side ruled out the loop - same guard, same `(b & 3)` gate, same
// `& $0F` wrap, same `#$09` bound, same restore on every exit - and
// $19692 ruled out the shared callees. Counting the rounds is what
// found it: 20 for Atari and 0 for ours from the same plant, with the
// record pointer printing as $0. A ratio between two garbage paths is
// not a measurement, however equal the garbage.
//
// So a row carries `args`, a list of longs pushed above the sentinel in
// call order, and a row that takes none says so by leaving it out.

const SET_STOCK = "build/romset-stock";
const SET_MOD = "build/romset-mod";
const ELF = "build/rom3.elf";
const MOVIE = "tests/phosphor/movies/marblemadness-all-levels-highscore.phmi";

// Shared with oracle_effects.rhai: a scratch stack well clear of
// Atari's, and a ROM address the routine cannot reach by itself, so
// "stopped at the sentinel" means "returned".
//
// AND IT IS ONLY NOW CLEAR OF ATARI'S. $401C00 was inside the game's
// own RAM, 256 bytes above the floor the effects oracle compares from
// and just under SIS_HEIGHTGRID; see that file's CALL_SP note for how
// a chain deeper than the gap reported its own pushes as effects.
// $500000-$5007FF is the machine's "Debug scratch RAM", two kilobytes
// the program does not address, and $500780 leaves 128 bytes for args
// above and 1920 for the chain below.
//
// THE HAZARD HERE WAS NEVER THE COMPARISON, which is of cycles and
// not of writes, so a push landing in record data could not be read
// as an effect. It was worse and quieter: BOTH machines plant, so a
// chain deep enough to reach the records would overwrite data the
// routine then READS, and a path taken on clobbered input still
// yields a number. A wrong measurement that prints looks exactly like
// a right one.
//
// THE MOVE WAS MEASURED, all 35 rows either side of it, and 34 came
// back identical on both sides. That is what says the scratch
// region's timing matches work RAM: a wait-state difference would
// move every row and both legs, not one leg of one row.
//
// $262B2 IS THE ONE THAT MOVED, and only its ROM leg: 118627 cycles
// to 118611, sixteen out of a hundred and eighteen thousand, with our
// 98289 and the 0.82x ratio unchanged. Atari's routine reads memory
// BELOW ITS OWN STACK POINTER on that path, so what it finds there is
// whatever the scratch happens to hold - leftover record data at
// $401C00, this region's contents now. Our port does not read it,
// which is why our leg did not move. The ROM baseline for that row
// has therefore always been slightly a function of its surroundings;
// nothing here depends on the exact figure, and a reading of it that
// drifts by sixteen cycles is not evidence of anything.
const CALL_SP = 0x500780;
const SENTINEL = 0x3FFFFE;

// A planted call that never returns is a hang, not a slow routine, and
// the ceiling only has to tell those apart.
//
// IT WAS 200000 AND $17934 NEEDS MORE THAN THAT. The respawn search
// walks sixty candidates and rebuilds the height window under each, so
// it costs 384059 cycles on the board: six and a half frames for one
// call, and the most expensive thing measured here by two orders of
// magnitude. The old value was chosen when the longest row was under
// 6000, which made four frames look like plenty.
//
// 2000000 is 33 frames. Nothing here approaches it, and a routine that
// did would be reported rather than silently costed, which is the whole
// point of having one.
const CEILING = 2000000;

// Record 0 of the nine mini records, sis_cells + $DF4. $193E8 loads
// that base as an immediate, and the memmap overlap check is what
// established it lives inside sis_cells rather than owning a cell.
const MINI_REC = 0x401890;

let rows = [
    #{
        // $259B4, THE SLOT SETUP. Here rather than in ab_cycles for the
        // reason that table cannot help: it is called at LEVEL START, so
        // attract enters it at frames 375, 2035 and 3471 and nowhere
        // between. ab_cycles pairs twelve calls by index and there are
        // not twelve to pair, let alone twelve at matching phase in two
        // free-running machines.
        //
        // ARMED, BECAUSE WARMING TO 370 WAS NOT ENOUGH. This row first
        // said that frame 370 is four frames from the genuine call at
        // 375, where sis_nslots is 1 and sis_slots[0] has status 3, so
        // the planted call would do one live iteration. THAT WAS READ
        // OFF THE STOCK MACHINE AND IS NOT WHAT THIS GATE RESTORES, and
        // the gate's own numbers refuted it: it costed $259B4 at 379
        // while costing $1BAB2 at 523, and the body cannot be cheaper
        // than the first thing it calls. The row was timing a prologue
        // and a loop test.
        //
        // So the state the body needs is written here instead of hoped
        // for: a slot count of 1, and status 3 in slot 0 so the status
        // test at $259D2 falls through rather than clearing and
        // skipping. REMOVING EITHER MUST DROP THE COST BACK to about
        // 379, which is the check that this arm is doing something.
        //
        // No `args`: the ROM's entry reads nothing off its frame.
        "name": "259B4", "at": 0x259B4, "shim": "rom3_259b4",
        "from": 370,
        "arm": [[0x400397, 0x01], [0x400030, 0x03]],
    },
    #{
        // $2591A, the per-slot respawn. COSTED HERE AND NOT BY ab_cycles
        // for a reason neither $1BB50's nor $259B4's gives: it is not
        // level-gated and its caller is not substituted, it is simply
        // RARE. A placement happens once, so a breakpoint on it stops at
        // frame 603 in attract and not again for three thousand frames,
        // and ab_cycles wants twelve paired calls.
        //
        // NO ARM NEEDED, because the routine is branchless: forty-two
        // instructions with no conditional branch, so there is no state
        // that makes it do more or less work and nothing for an arm to
        // switch on. That is also why one planted call is a fair
        // measurement of it rather than of a prologue - the whole body
        // runs whatever the machine holds.
        //
        // ITS TWO ROM CALLS USED TO RUN IN BOTH LEGS AND NEITHER DOES
        // NOW. $262B2 became sis_rfind and $13966 became sis_region_entered, so
        // the background this row measures against is no longer the same
        // on both sides: what it compares is our forty-two instructions
        // plus our two subroutines against Atari's forty-two plus
        // Atari's. THAT IS WHY THE FIGURE BELOW MOVED, and why a row like
        // this has to be re-read every time a callee is substituted
        // rather than trusted because it is still green.
        //
        // 0.86x, ROM 39,615 AGAINST 34,307, AND READ IT AS A WHOLE-CALL
        // FIGURE. Forty-two instructions cannot account for 39,615
        // cycles: almost all of it is the seven callees, now all seven of
        // them ours. So this row's job is to catch a REGRESSION in the
        // placement itself against a large background, not to report the
        // body's own ratio. A rewrite of these forty-two instructions
        // that doubled their cost would move this figure by about a
        // percent.
        //
        // IT READ 0.95x AGAINST 37,689 WHILE TWO CALLEES WERE STILL
        // ATARI'S, so the 3,382 cycles between then and now are $262B2's
        // and $13966's and not this body's at all. PLANTED WITH THE LEVEL
        // WORD AT 0, where $13966 returns after two compares in both
        // legs: that routine's own levels contribute nothing here, which
        // is why its substitution moved this row by less than $262B2's
        // did.
        // $251DE, the player supervisor. Planted for the same reason
        // as $15E24 below: attract has no players to supervise, so
        // ab_cycles has nothing to pair.
        // 42,000 CYCLES IS NOT THIS ROUTINE. $253EC runs on every live
        // slot and is Atari's still, so both legs spend nearly all of
        // this figure in the same code and 0.99x says the walk around
        // it is a wash rather than that the port is fast. What the row
        // can still catch is a software divide or a multiply where the
        // ROM has neither.
        "name": "251DE", "at": 0x251DE, "shim": "rom3_251de",
        "from": 400, "args": [],
    },
    #{
        // $10110, the interrupt mask. Two instructions, so what this
        // measures is almost entirely the harness: the entry JMP, the
        // shim's jsr and its rts around one `move.w`.
        "name": "10110", "at": 0x10110, "shim": "rom3_10110",
        "from": 370, "args": [],
    },
    #{
        // $1010A, the other half. It ADMITS interrupts before it
        // returns, so the sentinel is reached with the mask at zero;
        // the window is two instructions wide and a vblank landing
        // inside it would show up as a wild figure rather than a
        // quiet one.
        "name": "1010A", "at": 0x1010A, "shim": "rom3_1010a",
        "from": 370, "args": [],
    },
    #{
        // $160AE, the waypoint cursor step. The record argument is a
        // live marble record; index 0 reads the first link byte.
        "name": "160AE", "at": 0x160AE, "shim": "rom3_160ae",
        "from": 370, "args": [0x4009A4, 0],
    },
    #{
        // $160F6, the support scan and ride. THIS ROW EXISTS TO SETTLE
        // A RATIO: ab_cycles reports the port at 1.25x, and that gate
        // cannot be trusted for this routine on its own, because the
        // two legs enter on DIFFERENT CALLS. The entry fires every
        // second frame from 378, and the one caller, $12434, is
        // substituted too, so the stock leg breaks at $160F6 and first
        // lands on frame 378 while ours breaks at sis_support and
        // lands on 376. Planting removes the phase: both legs are
        // called at one point with one pair of arguments.
        //
        // THE ARGUMENTS ARE THE REAL ONES, read off the natural call
        // at frame 378 rather than invented: slot $400018 is player
        // slot 0 and the ground is $40000000. Its class byte is 0,
        // which support_marble_class accepts, so the marble path runs
        // rather than the early out that a poisoned class would take.
        "name": "160F6", "at": 0x160F6, "shim": "rom3_160f6",
        "from": 370, "args": [0x400018, 0x40000000],
    },
    #{
        // $13EE6, the frame's scroll. Planted rather than measured in
        // flight because it IS the frame: it calls sis_upload first on
        // every path and a natural window would cross a frame boundary.
        // Takes nothing, so the plant needs no arguments.
        "name": "13EE6", "at": 0x13EE6, "shim": "rom3_13ee6",
        "from": 370, "args": [],
    },
    #{
        // $28D02, the seam stash, costed in its SAVE direction - the
        // branch with the four stamps rather than the four copies, and
        // the one the service switch enters first.
        //
        // NOTHING IS ARMED. It reads sis_yscroll and the playfield, and
        // both are whatever the snapshot holds; the two legs restore
        // the same one, so they read it alike. The scroll's low three
        // bits are dropped either way, so a frame boundary cannot put
        // the legs on different cursors.
        "name": "28D02", "at": 0x28D02, "shim": "rom3_28d02",
        "from": 370, "args": [1],
    },
    #{
        // $176D2, the pull toward a pool's center, on a staged record.
        //
        // ARMED TO READ A REAL RECORD, because sis_acidrec is all zeros
        // in attract. Unarmed the row still costs the right PATH - a
        // zero anim pointer derefs to zero, which is not the -1
        // sentinel, so the long arm is taken either way - but it takes
        // it by reading its four extent bytes out of the vector table
        // at $000000, which is a measurement nobody can read. The bytes
        // below point pool 0's anim at a staged frame record instead.
        //
        // NOTHING STAGES THE MARBLE, and that is not an omission: the
        // routine has no loop, and the two comparison arms cost a
        // `moveq` and a `bra` whichever way they fall. Both legs
        // restore the same snapshot, so whatever the slot holds, they
        // hold it alike.
        "name": "176D2", "at": 0x176D2, "shim": "rom3_176d2",
        "from": 370, "args": [0x401E00],
        "arm": [
            // sis_acidrec[0].anim = $401D00
            [0x4014BC, 0x00], [0x4014BD, 0x40],
            [0x4014BE, 0x1D], [0x4014BF, 0x00],
            // and that derefs to the frame record at $401D80
            [0x401D00, 0x00], [0x401D01, 0x40],
            [0x401D02, 0x1D], [0x401D03, 0x80],
            // off_x, off_y, ext_x, ext_y
            [0x401D84, 0x04], [0x401D85, 0x04],
            [0x401D86, 0x0A], [0x401D87, 0x0A]
        ],
    },
    #{
        // $1A41E, the palette scatter. No arguments.
        //
        // HERE AND NOT IN ab_cycles for the same reason as $16E8E
        // below: attract never calls it. One site is inside $1A236,
        // whose own note records a breakpoint over 4000 frames that
        // never fired, and the other is inside $1A286.
        //
        // THE TAIL IS PART OF WHAT IS COSTED. $1A43C is a `jsr` to
        // $26B10 with nothing after it but the `rts`, so both legs run
        // the 32-word table copy too, and GCC turns ours into a `jmp`.
        "name": "1A41E", "at": 0x1A41E, "shim": "rom3_1a41e",
        "from": 370, "args": [],
    },
    #{
        // $16E8E, the message band clear, with round.c's own argument.
        // HERE AND NOT IN ab_cycles because attract never calls it:
        // $10E9C is inside the round driver, which nothing enters, and
        // its other two sites are still Atari's. ab_cycles reported
        // exactly that - "asked for but not reported" - which is the
        // shape of a routine with no call to pair rather than a result.
        //
        // 26 ROWS OF 36 WORDS at this argument, so what the two legs
        // compare is almost entirely the inner clear, which is the loop
        // src/display_alpha.c's note says GCC would not give Atari's
        // addressing mode for.
        "name": "16E8E", "at": 0x16E8E, "shim": "rom3_16e8e",
        "from": 370, "args": [4],
    },
    #{
        // $26B10, the palette table copy: 32 words, no arguments.
        "name": "26B10", "at": 0x26B10, "shim": "rom3_26b10",
        "from": 370, "args": [],
    },
    #{
        // $11654, the credits page. No arguments.
        //
        // ARMED TO TAKE NEITHER FLAVOR, and not for convenience: both
        // flavors call sis_frame_hold, which paces frames through the
        // $400016 spin, and a plant runs with interrupts masked, so a
        // measured call that enters either one never reaches the
        // sentinel. Unarmed, this row reported exactly that on BOTH
        // legs, which is a broken measurement rather than a finding.
        //
        // $0B IN sis_snd_timer IS ONE BELOW FLAVOR B'S RANGE, so what
        // is costed is the two headers, the page test and both window
        // tests: every instruction of the routine except the six
        // registrations and the four frames they wait. The flavor
        // bodies are what diff_11654.rhai covers, on both images.
        "name": "11654", "at": 0x11654, "shim": "rom3_11654",
        "from": 370, "args": [],
        "arm": [[0x4003EA, 0x00], [0x4003EB, 0x0B]],
    },
    #{
        // $253EC, THE SLOT STATE MACHINE. Planted on the stock set's own
        // snapshot so both machines run the same arm on the same slot:
        // ab_cycles cannot, because $251DE is ported and the two builds
        // reach different frames of attract by the time a slot is live.
        "name": "253EC",
        "at": 0x253EC,
        "port": "sis_player_step",
        "shim": "rom3_253ec",
        "nargs": 1,
        "from": 400,
        "calls": 12,
    },
    #{
        // $1AD54, the strip painter. Five arguments: a strip record and
        // the band's projection.
        //
        // THE RECORD IS ARMED, because the real ones live in the level
        // blob at an address only the header carries and a row here
        // cannot compute. These eight bytes are level 1's FIRST strip,
        // 13 07 07 07 40 0C 41 0C, read from the blob and recorded in
        // docs/level-format.md: a 7x7 square at column 19, row 7, with
        // the samples NEGATED (dir bit 3) and walked columns-outside
        // (dir & 7 is 4). So the cost below is the cost of real work
        // rather than of a strip invented to be cheap.
        //
        // THEY GO IN sis_work_free's HIGH END, above what sys1.ld's
        // .data and rom3.ld's .bss put at its start and below the stack
        // at $401F00.
        //
        // THE PROJECTION IS BAND 0's, which is what sis_terrain_build
        // passes first: rowbase and diagonal origin both $15, and a
        // diagonal bound of 24. The strip lands inside the window, so
        // every one of its 49 cells paints.
        // $1101E, the master state machine, COSTED ON THE ARM THAT IS
        // ACTUALLY THIS ROUTINE. $7FFF is out of range, so the plant
        // runs the bound at $1103A and $11046, the jump-table index and
        // the return, and nothing else. For a pure dispatcher that is
        // the only measurement that belongs to it: every real arm is
        // dominated by a callee with a row of its own, and a number that
        // moves when somebody speeds up $11654 would be read as a change
        // here. 1.18x, 267 cycles against 225.
        //
        // THE WHOLE-ARM FIGURES, measured the same way and recorded here
        // rather than as rows, so the shape is on record without four
        // numbers that drift for other routines' reasons:
        //
        //   state 0, a tail call to the drive        0.94x  54495/57691
        //   state 1, page 0, so the drive runs       1.04x  86219/82565
        //   state 1, page 2, the credits redraw      1.43x  16301/11323
        //
        // The 1.43x is $11654's 1.21x plus $28232, which has no row:
        // pinning sis_attract_page and sis_chasetimer in A3 and A4 the
        // way Atari does moves it NOT ONE CYCLE, measured with both the
        // pointer and the SIS_REG spellings. The dispatcher's own
        // absolute accesses are not where that path's time goes.
        "name": "1101E", "at": 0x1101E, "shim": "rom3_1101e",
        "from": 370, "args": [],
        "arm": [[0x400390, 0x7F], [0x400391, 0xFF]],
    },
    #{
        "name": "1AD54", "at": 0x1AD54, "shim": "rom3_1ad54",
        "from": 370, "args": [0x401EC0, 0x15, 0x15, 24, 1],
        "arm": [[0x401EC0, 0x13], [0x401EC1, 0x07],
                [0x401EC2, 0x07], [0x401EC3, 0x07],
                [0x401EC4, 0x40], [0x401EC5, 0x0C],
                [0x401EC6, 0x41], [0x401EC7, 0x0C]],
    },
    #{
        // $1706C, the slope push. One argument, a slot record: the
        // first player's, which is where the caller's own record is.
        "name": "1706C", "at": 0x1706C, "shim": "rom3_1706c",
        "from": 370, "args": [0x400018],
    },
    #{
        // $1BBAA, the region mark. Planted from the stock set's own
        // snapshot, where the latch and the roll are whatever the boot
        // left: both runs see the same ones, so the pair costs whichever
        // path that state picks rather than the firing path.
        "name": "1BBAA", "at": 0x1BBAA, "shim": "rom3_1bbaa",
        "from": 370, "args": [],
    },
    #{
        // $26B2A, one level's palette: $C3 words through the scatter
        // table plus $26B10's 32-word tail. Level 0's slice, which is
        // the one the attract screens ask for.
        "name": "26B2A", "at": 0x26B2A, "shim": "rom3_26b2a",
        "from": 370, "args": [0],
    },
    #{
        // $189E2, the HUD walk. Planted at level word 0 its gate is
        // open and it walks; at 4 it returns at once, so the pair of
        // runs costs the gate as well as the loop.
        "name": "189E2", "at": 0x189E2, "shim": "rom3_189e2",
        "from": 370, "args": [],
    },
    #{
        // $18A1E, one HUD record projected. The record is the first of
        // the two at sis_hudrec, whose style byte the boot leaves at
        // something other than $FF, so the arithmetic runs.
        "name": "18A1E", "at": 0x18A1E, "shim": "rom3_18a1e",
        "from": 370, "args": [0x40098C],
    },
    #{
        // $17230, the acid walk: seven calls into $1725A, which stays
        // Atari's on both sides, so nearly all of the cost measured
        // here is the callee's and the ratio is a statement about the
        // loop around it rather than about the work.
        "name": "17230", "at": 0x17230, "shim": "rom3_17230",
        "from": 370, "args": [],
    },
    #{
        // $1B5B4, minus the magnitude. Its twin's note applies: no ROM
        // caller reaches the patched entry, so planting is the only
        // way to cost it. A positive argument, so the neg.l runs.
        "name": "1B5B4", "at": 0x1B5B4, "shim": "rom3_1b5b4",
        "from": 370, "args": [0x00200000],
    },
    #{
        // $1B5A6, the magnitude of a long at Atari's second copy. No
        // ROM caller reaches the patched entry - $1B5C2 is ours - so
        // planting is the only way to cost it.
        "name": "1B5A6", "at": 0x1B5A6, "shim": "rom3_1b5a6",
        "from": 370, "args": [0xFFE00000],
    },
    #{
        // $1216A, the magnitude of a long: four instructions, measured
        // because a leaf this small is where a shim's own cost shows.
        "name": "1216A", "at": 0x1216A, "shim": "rom3_1216a",
        "from": 370, "args": [0xFFE00000],
    },
    #{
        // $15DB6, the path-stop match that chooses between $15D10 and
        // $15E24. PLANTED FOR THE SAME REASON ITS CALLEE IS: its one
        // call site is sis_roll_steer, a port, so the shim is entered
        // by nothing and ab_cycles has no pair to make. Marble 0 at
        // frame 1700, the same record and frame the $15E24 row uses,
        // so the two figures are of the same marble.
        "name": "15DB6", "at": 0x15DB6, "shim": "rom3_15db6",
        "from": 1700, "args": [0x4009A4],
    },
    #{
        // $15E24, the chase's mode chooser. PLANTED BECAUSE ATTRACT
        // NEVER ENTERS IT: $15DB6 reaches it only once a marble has a
        // player to chase, so ab_cycles has no pair of calls to put
        // side by side and this recording is the only place it runs.
        //
        // THE FLAG IS 1 SO THE TAIL RUNS. With the flag clear the
        // routine stops after the mode ladder and the figure would be
        // of the walk alone, leaving out the speed write and $1605C.
        // The record is marble 0, which this recording has live from
        // the first level.
        "name": "15E24", "at": 0x15E24, "shim": "rom3_15e24",
        "from": 1700, "args": [0x4009A4, 1],
    },
    #{
        "name": "2591A", "at": 0x2591A, "shim": "rom3_2591a",
        "from": 370, "args": [0x400018],
    },
    #{
        // $25BAE, the spawn planter that calls $2591A above. PLANTED
        // WITH SUB-OP 4 BECAUSE THAT IS THE EXPENSIVE ARM: the other
        // two are six and four stores, while this one runs the whole
        // slot setup, so costing 2 or 9 would report the dispatch and
        // call it the routine.
        //
        // READ IT AGAINST $2591A's ROW ABOVE, which is nearly all of
        // this figure. What is left over is the prologue, the two
        // clears, the mode test, three compares and the sound request,
        // and the sound is Atari's $158AC on both sides.
        //
        // 0.95x IS THE SETUP UNDER IT, NOT THIS ROUTINE. Subtracting
        // that row leaves about 592 ROM cycles against 612 of ours, so
        // the dispatch we actually replaced is roughly 1.03x: SLOWER.
        // Twenty cycles on a path that runs once per plant is not worth
        // chasing, but the headline figure would have hidden the sign
        // of it, which is the reason both rows exist.
        //
        // THE ARM IS CHOSEN BY THE ARGUMENT, so unlike every other row
        // here this one's `args` picks the path. The low byte is what
        // the routine reads: $25BB4 is `move.b (0xf,SP)`, and the ROM's
        // own sites push it with `pea (0x4).w`.
        "name": "25BAE", "at": 0x25BAE, "shim": "rom3_25bae",
        "from": 370, "args": [0x400018, 4],
    },
    #{
        // $286B0, the string printer. Its one call site is a port, so
        // the shim is entered by nothing and ab_cycles has no pair to
        // make. The arguments are score.c's own: the "HIGH ROLLERS"
        // pointer cell, column $F, row 9, mode $1400. The descriptor's
        // buffer pointer is whatever $28580 wrote at init, which is
        // what the live routine reads too.
        //
        // ATARI'S CELL AND NOT OUR sis_hiroller, THOUGH score.c NOW
        // PASSES OURS. Both legs are handed the one argument, and
        // Atari's $286B0 can only dereference a pointer Atari laid
        // down; swapping in our symbol would cost its leg on our data.
        // That is safe only because the strings are the same LENGTH,
        // which is the whole of what this row's cost depends on, and
        // romcells.py's check_strtabs is what holds them equal.
        "name": "286B0", "at": 0x286B0, "shim": "rom3_286b0",
        "from": 370, "args": [0x22EA2, 0x0F, 9, 0x1400],
    },
    #{
        // $132E0, the frame-cursor step. Both its call sites are ports,
        // so the shim is entered by nothing in attract and ab_cycles
        // has no pair to make; planting is what is left. The record is
        // drive record 0, which the snapshot has animating by this
        // frame.
        "name": "132E0", "at": 0x132E0, "shim": "rom3_132e0",
        "from": 370, "args": [0x400A9C],
    },
    #{
        // $121B8, THE ROLLING SHELL, COSTED HERE BECAUSE NOTHING ELSE
        // CAN. Its row is barred from ab_sub and ab_cycles alike: the
        // game enters it only from a played session, so attract pairs
        // no calls at all, and oracle_effects.rhai says in its own
        // words that this routine must not have a row of its own there.
        // Planting is what is left, and it costs the whole chain of 28
        // calls rather than a shim, which is the number that matters.
        "name": "121B8", "at": 0x121B8, "shim": "rom3_121b8",
        "from": 370, "args": [0x400018],
    },
    #{
        // $1BAB2, THE TERRAIN QUERY, and $1CC62 and $1B5C2 below it.
        // All three were costed by ab_cycles until $121B8 was
        // substituted, and all three stopped being entered the moment
        // it was: a read watch on each over frames 300-420 of attract
        // fires zero times now. The shell's chain was the only thing
        // reaching their ROM entries, because every other caller is a
        // port already and a port calls a port directly.
        //
        // Planting is the same answer $1BB50 below got for the same
        // reason, one level down: it does not ask the game to enter
        // the routine, so a caller going to C cannot silence it.
        "name": "1BAB2", "at": 0x1BAB2, "shim": "rom3_1bab2",
        "from": 370, "args": [0x400018],
    },
    #{
        // Sub-op 0, which is what $121B8 pushes with `clr.l -(SP)`:
        // the arm that answers from the cache rather than rebuilding
        // it. Costing the rebuild would report a different routine.
        "name": "1CC62", "at": 0x1CC62, "shim": "rom3_1cc62",
        "from": 370, "args": [0],
    },
    #{
        "name": "1B5C2", "at": 0x1B5C2, "shim": "rom3_1b5c2",
        "from": 555, "args": [0x400018],
    },
    #{
        // $1BB50, the quantize. COSTED HERE AND NOT BY ab_cycles
        // because its caller $1BAB2 is substituted: in ROM3 that caller
        // reaches sis_quantize as a C call inside one file and never
        // enters the shim, so the two sides would count different
        // populations of calls. Planting sidesteps that entirely.
        //
        // NO ARM, AND THE REASON IS THAT IT HAS NO EARLY RETURN. Every
        // one of its eighteen instructions runs on every call: four
        // cells written unconditionally, then a comparison that picks
        // which value the fifth gets. There is no state that makes it
        // decline to work, which is what arming exists to prevent, so
        // whatever the snapshot holds the measurement is of the whole
        // routine. The published point it reads only changes which
        // numbers go in, not how many instructions run.
        "name": "1BB50", "at": 0x1BB50, "shim": "rom3_1bb50",
        "from": 370,
    },
    #{
        // $1BB08, the publish. PLANTED FOR A DIFFERENT REASON THAN THE
        // QUANTIZE ABOVE: its seven call sites are all still Atari's, so
        // the two sides would count the same population and ab_cycles
        // could in principle pair them. What stops it is WHEN. The
        // routine is not entered once in the first 1200 frames of
        // attract - a breakpoint on all seven JSRs first stops at frame
        // 2447 - and by two thousand-odd frames of free-running attract
        // the two machines hold different state, which is the phase
        // drift that retired $1BAB2's row. Planting from one snapshot of
        // the stock set costs both sides the same work regardless.
        //
        // NO ARM, for a stronger reason than $1BB50's. That routine has
        // no early return; this one has no BRANCH. Seven instructions,
        // straight through, the last a `jsr $1BB50`: there is no state
        // that can make it decline, so no arming is needed and the cost
        // is of the whole routine plus the quantize it calls.
        //
        // THE ARGUMENT IS THE POINTER THE ROM'S OWN CALL PASSES, read
        // off the board rather than chosen: the $14CFC call at frame
        // 2447 hands it $401422, and the calls around it $4013C2 and
        // $401362, a $60 stride apart. Those are not player records,
        // which sit at $400018 on a $E2 stride, so this routine takes a
        // kind this port has not declared and the cost is of reading two
        // longs at +$C and +$10 of whatever it is given.
        "name": "1BB08", "at": 0x1BB08, "shim": "rom3_1bb08",
        "from": 2440, "args": [0x401422],
    },
    #{
        // $1CABA, the height walker. Planted for the same reason as the
        // quantize: $1BAB2 is substituted and reaches it as a C call,
        // so the shim sees only the ROM's other caller, $1CC92.
        //
        // NO ARM. Its four corners each take one of five arms, and
        // which one is a property of the terrain under the marble at
        // the snapshot frame rather than of a state gate. There is no
        // byte to poke that makes it do more work; what a snapshot can
        // get wrong here is being OUT OF THE LEVEL, and frame 370 is
        // not - the gate's own cost proves the body runs, since an
        // early return could not reach four figures.
        "name": "1CABA", "at": 0x1CABA, "shim": "rom3_1caba",
        "from": 370,
    },
    // $1A80A HAS NO ROW HERE for the same reason, decided before one was
    // written. ab_cycles pairs 12 of 12 calls from frame 1010 and reads
    // 413 against 411, and the routine is not level gated: $1A7A8 calls
    // it throughout attract, so there is nothing here for a planted call
    // to reach. It is also the kind of routine that would read WORSE
    // planted than live, because the path depends entirely on the two
    // boxes and a planted pair would be whichever two records happened
    // to sit at $4001DC and $4001EA.
    //
    // $1CC62 HAS NO ROW HERE, and briefly did. ab_cycles reaches it on
    // 12 of 12 calls and reads 593 against 419, while a planted row read
    // 601 against 435: the same 0.72x from both, because the routine is
    // 52 instructions with one branch and its cost does not depend on
    // the data. This file exists for routines ab_cycles CANNOT reach,
    // so a second measurement of an already-measured routine only adds
    // runtime and another row for the early-return audit to carry.
    #{
        // $1A7A8 DOES GET ONE, and the $1CC62 rule above is why rather
        // than why not: its cost depends ENTIRELY on the data. ab_cycles
        // reaches it on 12 of 12 calls at a warmup of 1010 and reads 189
        // against 233 with a spread of exactly zero - every call takes
        // the same path, because attract's list at that frame hits a
        // terminator on the first test and the loop body never runs. So
        // that number prices the entry and the exit of an EMPTY pass and
        // says nothing about the walk, the comparisons or the swaps.
        //
        // FRAME 9100 IS WHERE THE PASS DOES WORK, and it is the
        // oracle_effects row's own window for the same reason: 18 of the
        // 40 calls there write. Level 4 is where the list has objects in
        // it. A gap of 1 is the first of the three the caller makes.
        //
        // IT READS 4261 AGAINST 5233, the same 1.22x the empty pass
        // reads, which is the answer this row was added to get: the
        // difference is in the body and not in the entry. See the
        // routines.rhai row for what in the body.
        "name": "1A7A8", "at": 0x1A7A8, "shim": "rom3_1a7a8",
        "from": 9100, "args": [1],
    },
    #{
        // $177F8, AND HERE FOR A REASON NONE OF THE OTHERS HAVE: no
        // level gate hides it and no call is sparse. Its only caller is
        // $264AA, which is substituted, so sis_sight calls sis_height
        // directly and the ROM entry is reached by nothing at all.
        // ab_cycles waits at that entry and waits forever.
        //
        // FRAME 4900 IS $264AA'S OWN WINDOW, which is this routine's
        // window by construction: both call sites are inside that
        // routine, so wherever the builder runs this runs twice a
        // column with it. THREE ARGUMENTS, and the row supplies none of
        // them: the planted call takes what the snapshot left, which is
        // a real row, column and direction rather than three zeros.
        //
        // IT READS 479 AGAINST 583, so 1.21x. The routine is 93
        // instructions with four ways out and most of the cost is the
        // tilemap extract, which is the same handful of table reads
        // whichever arm follows it.
        // $18CD2's cost, and the only gate that can take it: every
        // real call crosses a frame, which the effects oracle drops
        // and ab_cycles would charge the interrupt to whichever side
        // the phase put it in. Planted, both sides enter at the same
        // point with the same LFSR.
        //
        // THE ARGUMENTS ARE A REAL CALL SITE'S, $115B4's: three objects
        // of kind $FE. WITHOUT THEM THE ROW MEASURED NOTHING - the
        // stack above the sentinel reads zero, the loop runs no
        // iterations, and the first run of this row reported 223
        // cycles against 271 for a routine whose whole cost is its
        // loop. $18AA2 pushes $1C and $FF instead, which is 28 objects
        // AND the scene clear: $26CFA is 4,818 bytes of someone else's
        // work and would bury what this measures. $115B4 is the site
        // that exercises the loop and the random without it.
        "name": "18CD2", "at": 0x18CD2, "shim": "rom3_18cd2",
        //
        // IT READS 20,047 AGAINST 20,033, so 0.99x: ours is marginally
        // the faster, which at three objects is 14 cycles in 20,000 and
        // means the two are the same work. Most of that figure is not
        // this routine at all - $13A98 four times and $18E6C once per
        // object - which is the right thing for a cost row to include,
        // since the ROM pays it too.
        "from": 1300, "args": [3, 0xFFFFFFFE],
    },
    #{
        // $175C8 is LEVEL-GATED, which is the shape this file exists
        // for: $175D4 and $175DE return at once unless the level word
        // is 2 or 5, and attract is neither. The first run of this row
        // had no arm and reported 287 against 219: that is the cost of
        // the gate deciding to do nothing, on both sides.
        //
        // THE SECOND BYTE IS WHAT MAKES THE WALK DO ANYTHING. $401482
        // is all zeros through attract, so with the level word alone
        // the loop skips all seven pools on $17612 and the box
        // arithmetic, which is the routine, never runs. Waking pool 0
        // makes one iteration reach the frame indirections and the four
        // comparisons. REMOVING EITHER ARM MUST CHANGE THE NUMBER, and
        // both were tried: without the level bytes the ROM reads 287,
        // without the pool byte 755, against 973 with all three.
        //
        // IT READS 973 AGAINST 899, so 0.92x.
        "name": "175C8", "at": 0x175C8, "shim": "rom3_175c8",
        "from": 1300, "args": [0x400018],
        "arm": [[0x400394, 0x00], [0x400395, 0x02], [0x40149A, 0x01]],
    },
    #{
        // $19A40, planted. No arguments and no answer, so there is
        // nothing to pass: what it costs is two passes of a ten-record
        // scan per candidate, up to five candidates each, plus a
        // placement.
        //
        // IT READS 22,287 AGAINST 22,027, so 0.98x. The figure also
        // says the call did real work: a routine that took the early
        // exits everywhere would be a few hundred.
        "name": "19A40", "at": 0x19A40, "shim": "rom3_19a40",
        "from": 1300,
    },
    #{
        // $186AC, planted. No arguments and no answer. The level word
        // has to read 3 or it returns at once, and a slot has to be
        // live in region 4 or 5 or the latch never arms, so the arm
        // writes both: $400394 is the level zero based, so 2, and slot
        // 0's status and region.
        //
        // WHAT IT COSTS DEPENDS ON WHICH ARM RUNS, and this plants the
        // arming one, which is the expensive one: 36 records filled,
        // each calling $1BB28. IT READS 25,281 AGAINST 20,151, so
        // 0.79x.
        //
        // EVERY ARM BYTE WAS DROPPED IN TURN and the measurement
        // collapses without it: 183 cycles with no level word, where
        // the routine returns at the first compare, and 439 with no
        // region byte, where the scan runs and finds nothing to arm.
        // Either number would have been reported as a cost with no
        // sign that nothing had happened, which is what a row without
        // this paragraph is worth.
        "name": "186AC", "at": 0x186AC, "shim": "rom3_186ac",
        "from": 1300,
        //
        // THE SLOT COUNT IS A WORD AND BOTH BYTES ARE ARMED. $18700
        // compares it with cmp.w, and a count of $0100 is one the byte
        // counter can never reach: the scan would run forever on the
        // board exactly as it would here.
        "arm": [[0x400394, 0x00], [0x400395, 0x03],
                [0x400396, 0x00], [0x400397, 0x01],
                [0x400030, 0x01], [0x400033, 0x04],
                [0x400760, 0x00]],
    },
    #{
        // $15A12, planted. Two longs read as bytes, the region moved
        // from and the one moved to.
        //
        // THE ARGUMENTS COME FROM THE ROM'S OWN LEVEL 1 LIST. Its first
        // entry at $22726 is $00 to $1F, so a `to` of $1F arrives at
        // the high bound and a `from` of $30 is outside the range: the
        // entry fires and a marble is placed, which is the only way the
        // number below is of a spawn and not of a walk that matched
        // nothing.
        //
        // THE ARM FREES BOTH RECORDS. There are two, and the allocator
        // gives up on the whole list the moment neither is free, so a
        // snapshot with a live marble measures the early exit.
        //
        // IT READS 10,179 AGAINST 9,131, so 0.89x. Each of the three
        // was dropped in turn and the measurement collapses without
        // it: 1,809 cycles with no arguments, where the stack above the
        // sentinel is zero and no entry matches; 753 with both records
        // left live, where the allocator answers -1 at once; and 339
        // with no level word, where the list is level 0's lone
        // terminator. Three ways to print a number for a routine that
        // did nothing.
        //
        // THIS ROW AND ab_cycles' ROW MEASURE DIFFERENT WORK, and the
        // two ratios disagree on purpose: attract's twelve calls read
        // 1,763 cycles at 1.06x, because none of them spawns anything,
        // and this plants a call that does at 0.89x. Neither is the
        // other's check. The live row is the common case and this one
        // is the path the common case never takes.
        "name": "15A12", "at": 0x15A12, "shim": "rom3_15a12",
        "from": 1300, "args": [0x30, 0x1F],
        "arm": [[0x400394, 0x00], [0x400395, 0x01],
                [0x4009BC, 0x00], [0x400A38, 0x00]],
    },
    #{
        // $25FC2, planted. One record pointer, and the record is slot 0
        // so the slot-only arms are the ones measured.
        //
        // THE ARM DRIVES IT DOWN THE LONGEST PATH: mode 2 with the
        // script pointer one frame short of sis_anim_break's frame 9
        // and the rate at 1, so the call takes the aux arm, steps,
        // lands on frame 9 exactly, arms the second pointer and fires a
        // sound. A record parked mid-script costs the tick and nothing
        // else.
        //
        // IT READS 833 AGAINST 745, so 0.89x, and each of the three
        // parts was dropped in turn: 287 cycles with no mode byte,
        // where both mode 2 arms are shut; 373 with no script pointer,
        // where the bracket fails and the terminator read lands on
        // whatever the snapshot held; and 311 with the rate left at
        // 100, where the frame is held and the routine returns after
        // the tick. A third of the full cost is what a row that armed
        // nothing would have reported.
        "name": "25FC2", "at": 0x25FC2, "shim": "rom3_25fc2",
        "from": 1300, "args": [0x400018],
        //
        // THE ARM IS SLOT 0 PLUS AN OFFSET, every byte of it: $400032 is
        // its mode at +$1A, $400072 through $400075 its script pointer
        // at +$5A, set to $20FFE which is frame 8, and $400077 and
        // $400078 the tick and the rate at +$5F and +$60.
        "arm": [[0x400032, 0x02],
                [0x400072, 0x00], [0x400073, 0x02],
                [0x400074, 0x0F], [0x400075, 0xFE],
                [0x400077, 0x00], [0x400078, 0x01]],
    },
    #{
        // $14966, planted on actor record 0 at $401302.
        //
        // THE ARM DRIVES THE CHASE, which is the block worth measuring:
        // the pacing block is a counter and a compare, and the chase is
        // two publishes, two ground queries and a divide. Mode 1 at
        // $40131C, a phase of 6 at $401329 so the window is open, a tick
        // under its limit at $401326 and $401327 so the sequence does
        // not step, and a target index of 0 at $401358.
        //
        // IT READS 13,231 AGAINST 11,887, so 0.89x, and each part of the
        // arm was dropped in turn: 151 cycles with no status, where the
        // record is dead and the routine leaves at once, and about 9,050
        // either without the mode or with the phase outside the window,
        // where the pacing block runs and the chase does not. That last
        // pair is the measurement worth having: a row that armed neither
        // would have reported two thirds of the cost as if it were the
        // whole routine.
        "name": "14966", "at": 0x14966, "shim": "rom3_14966",
        "from": 2200, "args": [0x401302],
        "arm": [[0x40131A, 0x01], [0x40131C, 0x01],
                [0x401326, 0x00], [0x401327, 0x0A],
                [0x401329, 0x06],
                [0x401358, 0x00], [0x401359, 0x00]],
    },
    #{
        // $1937C, the blocked test, on mini record 0 at $401890.
        //
        // THE ARM IS WHAT MAKES THE WALK REAL. The records are dead
        // outside level 5, and $193D8 skips a dead one, so without this
        // the measurement is nine iterations of two byte tests and a
        // pointer bump: the cheap path, timed as if it were the work.
        // Marking records 1 and 2 live and placing them off the point
        // costs the box arithmetic on both without ending the walk
        // early, which is the shape the game actually runs.
        //
        // AND THE POSITION IS INSIDE THE GRID, $2D0 by $2D8, so the wall
        // test reaches its table read rather than returning from the
        // range check. Both halves of the routine are then on the clock.
        //
        // IT READS 1681 AGAINST 1397 ON LEVEL 1, so 0.83x, and 1271
        // against 1111 on level 5, so 0.87x. The gate times this row at
        // both, and the two differ because the walk's early exits depend
        // on which records the level left live.
        "name": "1937C", "at": 0x1937C, "shim": "rom3_1937c",
        "from": 200, "args": [0x401890],
        "arm": [[0x401890 + 0x0C, 0x02], [0x401890 + 0x0D, 0xD0],
                [0x401890 + 0x10, 0x02], [0x401890 + 0x11, 0xD8],
                [0x4018B8 + 0x18, 0x01], [0x4018B8 + 0x0C, 0x09],
                [0x4018E0 + 0x18, 0x01], [0x4018E0 + 0x0C, 0x0A]],
    },
    #{
        // $19976, the heading step, on mini record 0 at $401890.
        //
        // NO ARM IS NEEDED AND THAT IS THE MEASUREMENT. This routine has
        // no branch on a record's state: it indexes two tables, adds two
        // longs and tests the kind. Every call does the same work
        // whatever the level left live, which is why the row below is
        // the whole routine rather than its cheap path, and why it says
        // nothing about which records are live.
        //
        // THE HEADING AND THE KIND ARE SET ANYWAY, because the default
        // zeros pick heading 0 and kind 0: heading 0 is the one entry
        // whose y step is zero, and kind 0 skips the quartering. A row
        // timed there would miss the only branch in the routine. Heading
        // 3 and kind 7 take it.
        //
        // IT READS 357 AGAINST 295 ON LEVEL 1, so 0.82x, and 321 against
        // 275 on level 5, so 0.85x. The two levels differ only in what
        // the interrupt phase does to a call this short.
        "name": "19976", "at": 0x19976, "shim": "rom3_19976",
        "from": 200, "args": [0x401890],
        "arm": [[0x401890 + 0x26, 0x03], [0x401890 + 0x25, 0x07],
                [0x401890 + 0x0C, 0x02], [0x401890 + 0x0D, 0xD0],
                [0x401890 + 0x10, 0x02], [0x401890 + 0x11, 0xD8]],
    },
    #{
        // $198BC, the turn, on the same armed record as $19976 above.
        //
        // THE ARM IS WHAT MAKES IT A MEASUREMENT. The record sits at a
        // map point inside the grid, so the probe takes $1937C's
        // computed arm; heading 3 and kind 7 put it on the fine ladder,
        // where a blocked first step costs eight more probes rather
        // than two. A record left as the warmup found it would be
        // measuring whatever the level 1 map happens to say there.
        //
        // IT READS 2109 AGAINST 1977 HERE, so 0.93x, and 6377 against
        // 5523 on the level 5 row below, so 0.86x. The two are not the
        // same work and the gap says which: on level 1 the armed point
        // is clear and the entry probe ends it, while on level 5 the
        // nine attempts run. A ratio read off one of them alone would
        // be a ratio for whichever arm that level's map chose.
        "name": "198BC", "at": 0x198BC, "shim": "rom3_198bc",
        "from": 200, "args": [0x401890],
        "arm": [[0x401890 + 0x26, 0x03], [0x401890 + 0x25, 0x07],
                [0x401890 + 0x0C, 0x02], [0x401890 + 0x0D, 0xD0],
                [0x401890 + 0x10, 0x02], [0x401890 + 0x11, 0xD8]],
    },
    #{
        // $14DEC, the nearest-stop search, on the same actor record
        // $15148's own row uses.
        //
        // THE CHAIN IS ARMED, AND IT HAS TO BE. $14DEC is reached only
        // from $15148's mode 5 and 6 arm, so at the 2200 warmup this
        // record's +$4E holds whatever was last there rather than a
        // path: unarmed, the walk ran 119,091 cycles against our 85,253
        // before it found a byte that looked like a terminator. Those
        // are real numbers for a walk over nothing, which is worse than
        // no row at all.
        //
        // $22642 IS A CHAIN mobrec.h RECORDS FROM THE BOARD, read at a
        // breakpoint on $15148 at frame 2001 of the all-levels
        // recording, where actor 2 carried it in both +$4A and +$4E. Six
        // stops and a `next` of 0 on the last, so it loops.
        //
        // AND THE WALK READS 45 STOPS, NOT 6, which is why this reads
        // 4461 against 3373 and not a few hundred. The search is bounded
        // by an $FF byte and the `next` chain is not: the stops are
        // concatenated in ROM with no terminator between chains, and the
        // first $FF $FF after $22642 is at $226F6, 180 bytes on. So it
        // scores 45 stops, most of them belonging to other chains, and
        // can answer with one of those. That is the ROM's behavior and
        // not a staging error - src/actor.c says the same from the
        // routine's side. 0.75x.
        "name": "14DEC", "at": 0x14DEC, "shim": "rom3_14dec",
        "from": 2200, "args": [0x401302],
        "arm": [[0x401302 + 0x4E, 0x00], [0x401302 + 0x4F, 0x02],
                [0x401302 + 0x50, 0x26], [0x401302 + 0x51, 0x42]],
    },
    #{
        // $13334, the projection, on drive record 0 at $400A9C.
        //
        // NO ARM, LIKE $12896 BELOW IT and for the same reason: what
        // this routine costs is decided by the flavor and the draw_as
        // the record already carries, and an arm would be measuring a
        // record the board does not hold. By 200 this file's recording
        // has placed the level 1 records.
        //
        // IT READS 311 AGAINST 263, so 0.84x. Record 0 at this frame is
        // neither flavor 3 nor 6 and its draw_as is 0, so the figure is
        // the projection alone: the isometric pair, the two biases and
        // the halving, with no tail under it.
        "name": "13334", "at": 0x13334, "shim": "rom3_13334",
        "from": 200, "args": [0x400A9C],
    },
    #{
        // $12896, the script interpreter, on drive record 0 at $400A9C.
        //
        // NO ARM AT ALL, and that is the measurement rather than a gap:
        // what this routine does is decided by the script its cursor
        // points at, and a cursor an arm chose would be measuring a walk
        // over a script the board does not hold. The warmup is what
        // arranges the work: by 200 this file's own recording has placed
        // the level 1 records and their cursors are where $13180 left
        // them.
        //
        // IT READS 1853 AGAINST 1473, so 0.79x. That is a run of several
        // opcodes rather than one: the cursor at this frame is mid-script
        // and the dispatch goes round until something sets a mode, so the
        // figure is the loop's cost and not one arm's.
        "name": "12896", "at": 0x12896, "shim": "rom3_12896",
        "from": 200, "args": [0x400A9C],
    },
    #{
        // $15148, the state machine under it, on the same record.
        //
        // THE ARM PINS THE WALK RATHER THAN SETTING IT. Record 0 already
        // holds mode 0 at frame 2200, so dropping the mode byte reads
        // the same 2071 against 1875; it is here so that a later warmup
        // cannot quietly move the row onto a different arm. The path
        // pointers at $40134C and $401350 are left as the snapshot has
        // them, an arm pointing them somewhere of its own being a walk
        // over a path the game never has.
        //
        // WHICH ARM IS MEASURED IS WORTH 0.05x. Arming mode 2 instead
        // reads 2061 against 1975, so 0.95x where the walk reads 0.90x:
        // that arm's two ground queries and its publish are work neither
        // side can shorten, and they dilute what our C saves. The walk
        // is the arm the game spends its frames in, which is why the row
        // measures that one.
        "name": "15148", "at": 0x15148, "shim": "rom3_15148",
        "from": 2200, "args": [0x401302],
        "arm": [[0x40131A, 0x01], [0x40131C, 0x00]],
    },
    #{
        // $1493C, the driver above it: no arguments, four records.
        //
        // THE ARM IS $14966's, FOUR TIMES. It reads 65683 against 55741,
        // so 0.84x, where the tick's own row reads 0.89x: the four
        // crossings this closes are the difference.
        //
        // WHAT THE ARM BUYS IS THE CHASE, not the walk. Frame 2200 was
        // read on the board and holds record 0 dead, records 1 and 2
        // live at mode 0, record 3 live at mode 3, so the unarmed row
        // measures three pacing blocks and no chase: 27305 against
        // 18329, which is 0.67x. BOTH NUMBERS ARE REAL WORK and the
        // arm's job is to make the four calls the same work, since a
        // row whose records drift apart would report a ratio of two
        // different jobs. The pacing block is where our C is furthest
        // ahead, which is why dropping the arm IMPROVES the ratio.
        //
        // HERE ATTRACT WOULD NOT HAVE DONE. The census reads `attract
        // none` for this entry against 61 calls for $28DEA, so the demo
        // never drives the actor table at all; the movie reaches it from
        // frame 179. The warmup is $14966's own 2200 because the records
        // have to be somewhere our arm can find them, and that frame is
        // where the row above established they are.
        "name": "1493C", "at": 0x1493C, "shim": "rom3_1493c",
        "from": 2200,
        "arm": [[0x40131A, 0x01], [0x40131C, 0x01],
                [0x401326, 0x00], [0x401327, 0x0A],
                [0x401329, 0x06],
                [0x401358, 0x00], [0x401359, 0x00],
                [0x40137A, 0x01], [0x40137C, 0x01],
                [0x401386, 0x00], [0x401387, 0x0A],
                [0x401389, 0x06],
                [0x4013B8, 0x00], [0x4013B9, 0x00],
                [0x4013DA, 0x01], [0x4013DC, 0x01],
                [0x4013E6, 0x00], [0x4013E7, 0x0A],
                [0x4013E9, 0x06],
                [0x401418, 0x00], [0x401419, 0x00],
                [0x40143A, 0x01], [0x40143C, 0x01],
                [0x401446, 0x00], [0x401447, 0x0A],
                [0x401449, 0x06],
                [0x401478, 0x00], [0x401479, 0x00]],
    },
    #{
        // $17934, planted on player slot 0 at $400018.
        //
        // NO ARM BUT THE LEVEL. The routine has no early return, so it
        // walks the level's candidate table whatever state it is handed,
        // and the level is what decides which table that is.
        // IT READS 384059 AGAINST 356995, so 0.92x, and the absolute
        // numbers are the story: the search costs six and a half frames
        // and our port gives 27064 cycles of that back. It is affordable
        // only because it runs once, when a marble has already fallen
        // off the board and the screen is not waiting on it.
        //
        // The cost is almost entirely the ground query: sixty candidates
        // in level 0's table at $1F1D8, each one publishing a point and
        // rebuilding the height window under it, which is about 6400
        // cycles apiece. That also says only ONE of the two walks is
        // doing the measuring here, the other having nothing to visit.
        //
        // THE LEVEL ARM PINS THE MEASUREMENT AND DOES NOT CREATE IT.
        // Dropping it reads the same 384059, attract being on level 0 at
        // frame 1300 already, so it is staging rather than a check and
        // this says so rather than letting the row look like it proved
        // something. What it is worth is visible in the other direction:
        // arming level 5 instead reads 804326, that level's table being
        // twice as long, so a row whose warmup moved to a frame on
        // another level would be measuring different work under the same
        // name.
        //
        // The argument has real teeth. Dropping it, so the record reads
        // as null, gives 394345 against 382891, which is 1.03x: the
        // proximity scan then rejects a different set of candidates and
        // the two builds no longer walk the same work.
        "name": "17934", "at": 0x17934, "shim": "rom3_17934",
        "from": 1300, "args": [0x400018],
        "arm": [[0x400394, 0x00], [0x400395, 0x00]],
    },
    #{
        "name": "177F8", "at": 0x177F8, "shim": "rom3_177f8",
        "from": 4900,
    },
    #{
        // $15884, THE CUE PAIR. Its output is two numbers that reach
        // $FE0000, the sound processor's latch, which check-effects
        // does not compare unless a row asks for it with `also`;
        // oracle_effects.rhai carries that measurement and why no row
        // follows it there. This paragraph used to call that the only
        // board instrument the routine can have, and $158AC's row next
        // door disproves it.
        //
        // WHAT THIS ROW STILL SAYS is that the call returns, through the
        // sentinel, and what it costs. The level word is 1 here, so both
        // cues go; a warmup on level 3 would measure one.
        //
        // 635 AGAINST 669, WHICH IS 1.05x AND OURS IS THE SLOWER. The 34
        // cycles are the harness: an entry JMP into ROM3, the shim's own
        // frame, and a call from it into the port, against a ROM body
        // that is two `pea`s and two `jsr`s. There is nothing in this
        // routine to win back, which is worth having measured once:
        // every other row's ratio carries the same overhead, and here it
        // is the whole of the difference.
        "name": "15884", "at": 0x15884, "shim": "rom3_15884",
        "from": 2200,
    },
    #{
        // $158AC, the gate under it, planted with the cue the window's
        // own probes carry. The level word does not reach this one; the
        // suppression word does, and at frame 2200 it is clear, so both
        // legs take the enabled arm and the cost includes $23C's write
        // and its busy-bit wait. A warmup where $4003B8 were set would
        // measure a `tst.w` and an `rts`, which is not the work.
        //
        // 247 AGAINST 223 IS 0.90x, and the comparison with $15884's
        // 1.05x above is the interesting part rather than the number:
        // the same harness overhead is in both, so a routine with any
        // body at all absorbs it, and the pair's did not.
        "name": "158AC", "at": 0x158AC, "shim": "rom3_158ac",
        "from": 2200, "args": [7],
    },
    #{
        // $13A98, the bounded random, planted with the bound its own
        // probes carry. THE BOUND IS THE COST: the advance loop runs
        // once per bit of it, so $100 is nine turns of the LFSR and 4
        // is three, and a row without `args` would have measured
        // whatever the stack held. Both legs start from the same seed
        // because the snapshot is restored between them.
        "name": "13A98", "at": 0x13A98, "shim": "rom3_13a98",
        "from": 2200, "args": [0x100],
    },
    #{
        // $19BAA, the bird tick, and the row $19E42's own cannot stand
        // in for: this one walks all ten records and calls the
        // projection on each live one, so most of its cost is its
        // callees' and the comparison is of the whole frame's worth of
        // bird work. NO ARGUMENTS, which is why `args` is empty: the
        // level word, the gate and the frame counter all come from the
        // snapshot, and a snapshot from level 5 is what makes the walk
        // do anything at all.
        // 42683 against 38277, 0.89x, AND THE ROW CANNOT SAY WHOSE
        // GAIN IT IS. Ten records' worth of projection is most of
        // either figure and sis_bird_project was measured at 0.92x on
        // its own row, so this one is consistent with the tick itself
        // being a wash.
        "name": "19BAA", "at": 0x19BAA, "shim": "rom3_19baa",
        "from": 10783, "args": [],
    },
    #{
        // $26CFA, the scene palettes. NO ARGUMENTS AND NO STATE: eight
        // banks, every one of them painted on every call, and the only
        // thing the snapshot supplies is the random seed, which the
        // restore gives both legs identically. That makes this one of
        // the few rows where the frame does not matter, so it takes
        // the same 2200 the rows above use rather than the frame
        // 13687 its effects row had to search for.
        //
        // THE WORK IS EIGHT CALLS INTO $13A98, and that routine
        // measured 1.30x on its own row with a bound of $100. A bound
        // of 2 is one turn of the LFSR rather than nine, so this row
        // carries eight of the cheapest version of that call plus the
        // forty words it writes.
        //
        // 4465 AGAINST 4767, WHICH IS 1.06x, and the eight calls are
        // where to look before the loop: at 1.30x each they account
        // for the whole of the gap on their own.
        "name": "26CFA", "at": 0x26CFA, "shim": "rom3_26cfa",
        "from": 2200, "args": [],
    },
    #{
        // $28608, the score add, planted with the slot and the amount
        // its own probes carry: $400018 is the first player's record
        // and 10 is what the attract demo awards. Six instructions
        // against a shim that marshals two arguments, so most of
        // either figure is the harness and the row is here for the
        // comparison with $15884's note rather than for its own
        // number.
        //
        // 113 AGAINST 157, WHICH IS 1.38x and the largest ratio here
        // because the routine is the smallest: $15884's row measured
        // the harness at 34 cycles, which on a 113-cycle body is a
        // third of the difference before the first instruction of the
        // port runs. The guarded shift is most of the rest, and it is
        // not negotiable - a bare `1u <<` is undefined C.
        "name": "28608", "at": 0x28608, "shim": "rom3_28608",
        "from": 2200, "args": [0x400018, 10],
    },
    #{
        // $285B0, the award, planted with award 10: one of the two the
        // effects row's probes carry, and a paying one, so both table
        // lookups and the call into $28608 are in the figure. The
        // $28608 row above is the same measurement without them.
        //
        // 427 AGAINST 445, WHICH IS 1.04x, and reading it beside the
        // row above is the point: $28608 alone was 1.38x on a body of
        // 113 cycles, and the same fixed harness cost over a body
        // three times the size is a tenth of the ratio. Our call into
        // our own $28608 does not pay the entry patch twice.
        "name": "285B0", "at": 0x285B0, "shim": "rom3_285b0",
        "from": 2200, "args": [0x400018, 10],
    },
    #{
        // $28624, the score upload. NO ARGUMENTS, and the snapshot
        // decides the whole of the work: the slot count, the request
        // byte and the scores. Frame 2200 is one player with a bit
        // usually clear, so this measures the walk and the clear
        // rather than a print; the three probes that do print are in
        // the effects row, and a cost row cannot pick them out.
        //
        // 273 AGAINST 309, WHICH IS 1.13x. The 34-cycle harness is
        // most of the 36, so what the loop itself costs is about the
        // same either way: ours keeps the index in a byte and the
        // record as a pointer, which is what Atari's does.
        "name": "28624", "at": 0x28624, "shim": "rom3_28624",
        "from": 2200, "args": [],
    },
    #{
        // $288F8, the three-way cue. NO ARGUMENTS, and the arm it takes
        // is whatever sis_snd_timer holds in the snapshot: at frame
        // 2200 that is the attract count, so both sides walk the same
        // two comparisons and raise the same cue.
        //
        // THIS IS A COST ROW FOR A ROUTINE WHOSE LIVE CALLS ARE 3,000
        // FRAMES APART, which is the case check-cycles cannot measure
        // at all: its twelve paired calls never arrive. Most of what it
        // reports is $158AC's work below, since the cue it raises is
        // most of the cycles either way.
        //
        // 347 AGAINST 321, WHICH IS 0.92x: ours is the faster of the
        // two, and the reason is in the ROM's shape rather than in
        // ours. Atari pushes the cue as a long with `pea` and cleans
        // the stack after each of three calls; our two arms compile to
        // a compare, a branch and a move into D0, and the call below is
        // already ours. A win this small on a body this small is not
        // worth defending, but it is worth recording, because the next
        // reader will otherwise assume the row was never measured.
        "name": "288F8", "at": 0x288F8, "shim": "rom3_288f8",
        "from": 2200, "args": [],
    },
    #{
        // $12F44 sub-op 1, the drive record's stop. The record is
        // sis_driverec[0] and the snapshot decides the rest: its flavor
        // picks whether the count falls and its +$1E whether the list
        // entry goes, so this costs one arm and not the routine.
        //
        // SUB-OP 0 IS NOT COSTED and does not need to be: three stores
        // against three stores, with no call below either.
        //
        // 1391 AGAINST 1393, WHICH IS 1.00x, and most of both numbers is
        // $18F46 below: the list walk dwarfs the four pieces of
        // bookkeeping above it. A ratio this flat says the dispatch
        // costs nothing either way, not that the port is a transcription
        // of the ROM's instructions.
        "name": "12F44", "at": 0x12F44, "shim": "rom3_12f44",
        "from": 2200, "args": [0x400A9C, 1, 0],
    },
    #{
        // $1599A, the free marble record. Frame 2200 has record 0 live
        // and record 1 free, so both sides walk the whole table and
        // answer on the second entry: the costed path is the one that
        // tests twice, not an early exit.
        //
        // 293 AGAINST 117, WHICH IS 0.39x. Atari's loop keeps the index
        // in a byte and rebuilds the offset every pass, `ext.w`, `ext.l`
        // and `asl.l #2` before each `movea.l`, where ours indexes the
        // table twice from a constant. The harness overhead this row's
        // $15884 note measures is in the 117.
        "name": "1599A", "at": 0x1599A, "shim": "rom3_1599a",
        "from": 2200,
    },
    #{
        // $159D8, the path test. ITS ARGUMENT IS A SPAWN ENTRY and the
        // planted call has to supply one, so this row names the entry
        // the oracle's probes record the game passing here: $2272E,
        // bounds $0F and $28 on path $227C2. RECORD 0 HOLDS THAT PATH
        // at frame 2200, both read off the board, so the costed call is
        // the one that MATCHES and returns on the first record.
        //
        // AN ENTRY THAT MATCHES NOTHING COSTS MORE, and the first
        // version of this row had one: $22766 is the list's $FFFF
        // terminator, whose path is 0, and the full walk it forces came
        // out at 235 against 147. The matching call below is 159
        // against 125, so 0.78x: a shorter path for both, and ours
        // keeps less of its lead because the harness overhead the
        // $15884 note measures is a fixed part of a smaller number.
        "name": "159D8", "at": 0x159D8, "shim": "rom3_159d8",
        "from": 2200, "args": [0x2272E],
    },
    #{
        // The mini ticker. Level 5 runs frames 9020 to 13310, measured
        // off the level word, and the first call after a 9040 warmup is
        // at frame 9332 - sparse, which is its own reason ab_cycles
        // could not reach it.
        //
        // NO ARM, AND THAT IS WHAT THE `from` BUYS. The routine returns
        // in four instructions unless the level word holds 4, so a
        // reading taken anywhere else would compare two early returns.
        // Arming the cell is not enough either, and a second row that
        // did measured why: from a frame-9040 snapshot with the word
        // poked to 4 the walk cost 795 cycles, because level 5 has not
        // spawned the minis yet and all nine records are dead, so the
        // reading was of nine skips. This row starts at 9340, inside
        // the level with the records live, and costs 5,735.
        "name": "1912C", "at": 0x1912C, "shim": "rom3_1912c",
        "from": 9340,
    },
    #{
        // The bird projection, planted on a bird. $4019F8 is record 0
        // of the ten, which the effects row's own probes show the game
        // passing at 10750; the arithmetic runs whatever is in it, and
        // which arm follows depends on the record's tile column, so the
        // cost is of one of the two and the row says which: the effects
        // row reports this record on the SIGHT arm, which is the arm
        // that does the work.
        //
        // TEN THOUSAND CYCLES IS NOT THIS ROUTINE, and reading 0.92x as
        // a figure for the projection would be wrong: $264AA is most of
        // it and $264AA is already ours, so what the row measures is a
        // dozen instructions of arithmetic in front of a walk that both
        // legs run the same port of. It still has to be measured, since
        // the arithmetic could have cost a software divide; what it
        // cannot do is attribute the gain.
        "name": "19E42", "at": 0x19E42, "shim": "rom3_19e42",
        "from": 10750, "args": [0x4019F8],
    },
    #{
        // The level 4 wave driver, gated on the level word holding 3
        // AND the arm byte at $400760. Level 4 runs 6160 to 9020.
        //
        // THE ARM IS WHAT MAKES THIS A MEASUREMENT. Without it the row
        // read 205 cycles, which is two gates and an `rts`: the latch is
        // only set while a marble is in region 4 or 5, and frame 6200 is
        // not such a frame. Poking it lets the walk run, and taking the
        // poke away must put the row back to 205 or the arm is doing
        // nothing.
        "name": "1844A", "at": 0x1844A, "shim": "rom3_1844a",
        "from": 6200, "arm": [[0x400760, 0x01]],
    },
    #{
        // The region-crossing detector. It walks a per-level list of
        // boundary lines and fires on the one the marble stepped off,
        // so its cost is "how far down the list" and varies by more
        // than most rows: level 3 has 22 records and level 0 has 10.
        //
        // PLANTED FROM A FRAME WHERE THE TWO TILE CELLS DIFFER, which
        // is what gets past $136A6; a frame where the marble has not
        // changed tile measures an early return and nothing else.
        "name": "1365C", "at": 0x1365C, "shim": "rom3_1365c",
        "from": 2400, "args": [0x400018],
    },
    #{
        // The type $29 projection, the same isometric transform three
        // families run and the only one whose position is two signed
        // tile BYTES rather than a pair of fixed-point longs. Record 0
        // on the same snapshot as the driver above, which calls it.
        //
        // IT IS A DOZEN INSTRUCTIONS, so read the ratio against that and
        // not against a routine's worth of work: what it can show is a
        // scale or a halving that turned into a software divide.
        "name": "18972", "at": 0x18972, "shim": "rom3_18972",
        "from": 6200, "args": [0x401650],
    },
    #{
        // The enemy facing pick. Here not because a level gate hides it
        // from ab_cycles but because ATTRACT NEVER ENTERS IT AT ALL -
        // the demo plays level 1 and these enemies are not there. Same
        // consequence either way: no pairing, so no ab_cycles row.
        // Shares $1912C's window, firing from frame 9183.
        // ITS 0.82x WAS MEASURED WITHOUT AN ARGUMENT and is withdrawn:
        // this routine takes a record and got whatever was at CALL_SP+4,
        // which was zero.
        //
        // FROM A REAL RECORD IT IS 127 AGAINST 153, 1.20x. Record 0 is a
        // kind 7 at this frame, which is the shortest path through the
        // routine - one store and no velocity test reached - so the 26
        // cycles are the C prologue against Atari's `move.l D2,-(SP)`
        // rather than anything the body does differently.
        "name": "1953E", "at": 0x1953E, "shim": "rom3_1953e",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        // The list's REMOVE. Movie-only like $1953E.
        //
        // IT IS NO LONGER THE ONLY MEASUREMENT IT HAS, and this comment
        // used to say it was: oracle_effects now has a row on frame
        // 7950, where $15BD0's own despawn supplies two calls that
        // write. The claim was true when the port was in old-ports and
        // was not re-checked when it came back.
        //
        // THE PAIR DECIDES THE COST, so the row names one: a miss walks
        // to the terminator and returns, while (1, 0) is the player,
        // which is in the list whenever a game is running, so the walk,
        // the free and the shift all happen. Without `args` the planted
        // call got whatever CALL_SP+4 held, which was (0, 0) and a miss:
        // 975 against 1073 then, 1107 against 1209 now, so 1.09x.
        //
        // THE $1F0E2 TABLE IS NOT WHERE THAT 9% GOES, which was worth
        // knowing before accepting it: the port reaches the object as
        // `&sis_olist[entry]` where the ROM reads a long out of the
        // table, and a version that read the table instead measured
        // 1199, ten cycles of eleven hundred. The array form stays, as
        // in $18E6C beside it.
        "name": "18F46", "at": 0x18F46, "shim": "rom3_18f46",
        "from": 2110, "args": [1, 0],
    },
    /* THE MINI MOVEMENT FAMILY, all movie-only on $1953E's window, and
     * all of them take a RECORD - which is what forced `args` into this
     * file. MINI_REC is record 0 of the nine, at sis_cells + $DF4,
     * which the movie has live from about frame 9400; the level word
     * reads 4 at the 9040 warmup these rows use.
     *
     * The two coordinates for $19460 and $193D8 are a map point inside
     * the 16-by-16 grid rather than outside it, so the solid test takes
     * its computed arm and not the range-check shortcut - the same
     * check routines.rhai makes before trusting a row. */
    #{
        "name": "19460", "at": 0x19460, "shim": "rom3_19460",
        "from": 9040, "args": [0x2D0, 0x2D8],
    },
    #{
        "name": "193D8", "at": 0x193D8, "shim": "rom3_193d8",
        "from": 9040, "args": [global::MINI_REC, 0x2D0, 0x2D8],
    },
    #{
        "name": "1937C", "at": 0x1937C, "shim": "rom3_1937c",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        "name": "19976", "at": 0x19976, "shim": "rom3_19976",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        "name": "198BC", "at": 0x198BC, "shim": "rom3_198bc",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        /* Mode 0's head, and both figures are almost all $19692, the
         * 162-byte tail it runs: 9223 against 9343, 1.01x. The head's own
         * work is four draws and a byte, so there is little of it to
         * make faster, and the measurement is here to catch a port that
         * makes it SLOWER. */
        "name": "1960E", "at": 0x1960E, "shim": "rom3_1960e",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        /* The heading search: 8225 against 8033, 0.97x. Nearly all of
         * that is its two callees, which are still Atari's, so the row
         * is measuring the loop around them rather than the work; what
         * it can catch is a port that turns more times than the ROM. */
        "name": "19692", "at": 0x19692, "shim": "rom3_19692",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        "name": "198BC", "at": 0x198BC, "shim": "rom3_198bc",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        /* The chase: 7203 against 7033, 0.97x. Like $19692 above, most
         * of that is $198BC and the two routines it turns around, all
         * three still Atari's; the slot walk itself is two records.
         *
         * THE WINDOW DOES NOT HAVE TO ENTER IT. Mode 1 does not run at
         * frame 9040 - the effects row had to move to 9600 for that -
         * but this gate plants the call rather than catching one, so the
         * snapshot only has to supply a usable record. */
        "name": "1973C", "at": 0x1973C, "shim": "rom3_1973c",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        /* The dispatch, 9557 against 9603, 1.00x. Record 0 is in mode 0
         * at this frame, so the figure is the mode 0 arm: three hundred
         * cycles of dispatch on top of the head and the tail above. */
        "name": "194BA", "at": 0x194BA, "shim": "rom3_194ba",
        "from": 9040, "args": [global::MINI_REC],
    },
    #{
        /* The point publish. Movie-only, from frame 5099, and the
         * argument is an ACID record - $401482, seven on a $42 stride -
         * because acid is live on level 3 where attract never goes.
         *
         * IT DOES NOT RUN ON ACTOR RECORDS. This said it did, and that
         * its parameter was therefore a shared prefix. All three
         * callers pass an acid pool: $1725A hands over the record it
         * was given, and $17346's two calls take theirs from $172C2,
         * which searches $401482 for the first of the seven with a
         * zero status. $17346 then walks that same array on the $42
         * stride to close. sis_project takes struct sis_acid_rec for
         * that reason, and src/mobrec.h's map refuses a prefix type
         * anyway. */
        "name": "1778E", "at": 0x1778E, "shim": "rom3_1778e",
        "from": 5080, "args": [0x401482],
    },
    /* $1725A AND ITS TWO CALLEES, on the same level-3 window and with
     * the same acid record.
     *
     * THE NOTE HERE SAID ab_cycles COSTS $1725A AND IT DOES NOT COST
     * THE BODY. That row reads 1.00x at 69 cycles with a flat
     * 69..69 spread, which is the dead-pool early-out and nothing
     * else: no acid pool is live in any frame of attract, so every
     * call it sees returns on the first test. This window is where the
     * record is live, so this is the row that prices the work.
     *
     * $1D1EC STILL MEASURES NOTHING. Its shim exists only once it is
     * ported, and this script skips an absent shim in silence, so the
     * row has sat here reporting no finding and no figure. $1778E's
     * twin of that problem is fixed: sis_project is in, and its row
     * above now reports a figure. */
    #{
        "name": "1725A", "at": 0x1725A, "shim": "rom3_1725a",
        "from": 5080, "args": [0x401482],
    },
    #{
        "name": "1D1EC", "at": 0x1D1EC, "shim": "rom3_1d1ec",
        "from": 5080, "args": [0x401482],
    },
    #{
        /* The particle trail, and the FIRST ROW GATED ON A STATE RATHER
         * THAN A LEVEL. Its one call site is `case $0A` of the mode
         * dispatcher $253EC, and the only thing that sets that mode is
         * src/collide.c on contact with a drive record of flavor $0B or
         * $0D - the marble being eaten. Neither recording loses a marble
         * that way, so it is one of the eleven in
         * docs/reachability-census.md that nothing reaches, and ab_cycles
         * has nothing to pair. tests/phosphor/oracle_effects.rhai reaches
         * it the same way, by arming, and its row carries the fuller
         * account.
         *
         * THE RECORD IS $400018, player 0, live at this warmup with real
         * screen coordinates (102, 71) read off +$1E, and its cls byte
         * already holds 0 - which sis_drivetab resolves to the live drive
         * record at $400A9C. So only the countdown is armed.
         *
         * $14 PUTS A MIX OF PARTICLES ON EVERY PATH, which is the whole
         * reason it is not left alone. The phase is $20 less the
         * countdown, so $14 gives 12, and the eight particles sit at 12,
         * 10, 8, 6, 4, 2, 0 and -2: three are past the span and skipped,
         * four interpolate along a leg, one waits at the source. Left at
         * the 0 the snapshot holds, the phase would be $20 and ALL EIGHT
         * would be skipped - eight branches and not one multiply, which
         * is a number for work the routine does not do. */
        "name": "13D38", "at": 0x13D38, "shim": "rom3_13d38",
        "from": 5080, "args": [0x400018],
        "arm": [[0x40006F, 0x14]],
    },
    #{
        "name": "1D242", "at": 0x1D242, "shim": "rom3_1d242",
        "from": 5080, "args": [0x401482],
    },
    #{
        /* The marble re-target. Movie-only and not by a level gate:
         * the census over the 15457-frame playthrough reports attract
         * none and six calls from frame 1595, so ab_sub has nothing to
         * pair and this is the only cost it can have.
         *
         * THE ARGUMENT IS A MARBLE RECORD - $4009A4, the first of the
         * two on a $7C stride that $15A12's sweep walks. It has to be a
         * real one: the routine's work is almost all sis_nearest's walk
         * over the path_start list at +$72, so a zero record would cost
         * the walk nothing and compare two empty paths.
         *
         * THIS ROW MEASURED NOTHING UNTIL $160D4 WAS PORTED. rom3_160d4
         * did not exist, and the harness passes over a row whose shim
         * is absent without printing a word, so for as long as only the
         * callee $15D10 was substituted the row sat here looking like
         * coverage. Check that a planted row's shim is in the image
         * before counting it. */
        "name": "160D4", "at": 0x160D4, "shim": "rom3_160d4",
        "from": 9040, "args": [0x4009A4],
    },
    #{
        /* The despawn. Movie-only, and barely that: a scan of the whole
         * all-levels recording finds THREE calls, at frames 2115, 2627
         * and 8028, every one from $15BBA asking for the kill alone.
         * ab_sub has nothing to pair and this is the only cost it can
         * have.
         *
         * BOTH ARMS ARMED, 1 and 1, because each is most of the work
         * and they are independent. `kill` reaches $18F46 and `players`
         * runs the sweep over the $400396 player records calling
         * $285B0 on each one that is neither dead nor in state 2; a 0
         * in either would cost nothing and compare two early returns.
         * The order is (record, players, kill): $15BD8 reads the
         * players byte from (0x17,SP) and $15BDC the kill byte from
         * (0x1B,SP).
         *
         * THE RECORD IS A MARBLE, $400A20, because the ROM says the
         * kill arm's record is a type $02 one: $15BF2 pushes a literal
         * 2 as the type that goes with the index it reads. This row
         * used to plant $400018, a PLAYER record, which described a
         * call no caller makes; the swap moved the pair from 1509
         * against 1525 to 1993 against 2079, both 1.0x, because the
         * cost here is the two callees and not the record.
         *
         * 1993 AGAINST 2079 IS 1.04x, and nearly all of it is $18F46
         * and $285B0 running identically on both sides: this routine's
         * own body is a byte test, a clear and a two-record loop. */
        "name": "15BD0", "at": 0x15BD0, "shim": "rom3_15bd0",
        "from": 9040, "args": [0x400A20, 1, 1],
    },
    #{
        /* The proximity swap. It IS attract-reachable - the census
         * reports >=8 hits from frame 378 - so this is a second
         * reading beside the ab_sub row rather than the only one.
         * Planted cost is the drift-proof half.
         *
         * THE ARGUMENT IS PLAYER SLOT 0, one of the four records in
         * the $24AC6 table and the one the identity tests recognise,
         * so the `cVar9 == 1` arm is the one taken. A record outside
         * the table would still walk all four candidates; using one
         * inside it is what makes the `cnd == rec` skip reachable. */
        "name": "1BC88", "at": 0x1BC88, "shim": "rom3_1bc88",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* $15460, the sequence picker, on actor record 0. WHICH ARM IT
         * MEASURES IS THE SNAPSHOT'S CHOICE, since the mode comes from the
         * record: no arm is long, and what the ratio reads is the dispatch
         * and the common tail, which every call pays. NO ARM NEEDED, the
         * routine touching nothing outside the record and the waypoint its
         * +$4A names. */
        "name": "15460", "at": 0x15460, "shim": "rom3_15460",
        "from": 9040, "args": [0x401302],
    },
    #{
        /* $1D06A, the triplet filler, with the argument that fills four
         * triplets: the remap answers 0, whose opcode run is four zeros, so
         * this is the longest walk the routine has. NO ARM AND NO WARMUP
         * BEYOND REACH: everything it reads is ROM, so the two machines
         * agree on its input whatever the snapshot holds, and the only
         * state it touches is the buffer it writes. */
        "name": "1D06A", "at": 0x1D06A, "shim": "rom3_1d06a",
        "from": 9040, "args": [0],
    },
    #{
        /* $26196, the cap picker, on player slot 0. ELEVEN
         * INSTRUCTIONS IN FRONT OF $261BC, so what this row measures is
         * almost all the routine it calls, which has its own row below
         * with the same `from` and the mode-0 cap: the pair of numbers
         * is what separates the wrapper's own cost from its callee's.
         * NO ARM, for the same reason the row below has none. */
        "name": "26196", "at": 0x26196, "shim": "rom3_26196",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* $261BC, the speed limit, on player slot 0 with the cap the
         * $26196 wrapper passes for mode 0. NO ARM: the routine reads
         * the record and nothing else, and both machines read the same
         * snapshot.
         *
         * THE CLAMP IS THE EXPENSIVE HALF and whether it runs depends on
         * how fast the marble was going at 9040. The odometer runs
         * either way, interpolation included, because the record is a
         * slot: that part is measured whatever the snapshot holds. */
        "name": "261BC", "at": 0x261BC, "shim": "rom3_261bc",
        "from": 9040, "args": [0x400018, 0x40000],
    },
    #{
        /* $18FFA, the mini spawner. NO ARM AND NO ARGUMENTS: whether
         * it does anything depends on the nine statuses the snapshot
         * holds, and both machines read the same nine.
         *
         * THE COST IS DOMINATED BY THE RETRY LOOP, which draws until
         * $1937C accepts a point, so the measurement is of however
         * many draws that snapshot's grid needed. Both runs make the
         * same draws from the same seed, which is what makes the two
         * costs comparable at all. */
        "name": "18FFA", "at": 0x18FFA, "shim": "rom3_18ffa",
        "from": 9040, "args": [],
    },
    #{
        /* $199D6, the mini projection, on record 3 of sis_minirec.
         *
         * NO ARM. The routine has no branch at all: the same eleven
         * reads and one write whatever the record holds. */
        "name": "199D6", "at": 0x199D6, "shim": "rom3_199d6",
        "from": 9040, "args": [0x401890 + 3 * 0x28],
    },
    #{
        /* $190EE, the mini teardown, on whatever the snapshot holds.
         *
         * NO ARM. The walk runs nine times unconditionally, so nothing
         * a poke could do makes it take a different path; what the
         * state decides is how far into the display list each of the
         * nine removals walks, and both machines read the same list. */
        "name": "190EE", "at": 0x190EE, "shim": "rom3_190ee",
        "from": 9040, "args": [],
    },
    #{
        /* $15FE6, the pair comparison, on the two player slots.
         *
         * NO ARM, AND THE SNAPSHOT DECIDES WHICH PATH RUNS. The routine
         * has three exits of different lengths: either player not live
         * at exactly 1 leaves at $15FFA, differing regions take the
         * two-instruction compare at $16042, and matching regions take
         * the four shifts and two adds. A snapshot in play has both
         * players live in one region, which is the LONG path and the
         * fair reading; both machines see the same one. */
        "name": "15FE6", "at": 0x15FE6, "shim": "rom3_15fe6",
        "from": 9040, "args": [0x400018, 0x4000FA],
    },
    #{
        /* $14C0C, the already-out test, on level 1's third list entry.
         * ARMED TO LEVEL 1 only so the argument is a real entry: the
         * routine never reads the level, and what it does read is the
         * four records, which the snapshot supplies to both machines
         * alike. It SHORT-CIRCUITS on a match, so its cost depends on
         * which record matches, and a snapshot where none does is the
         * long way round and the fair comparison. */
        "name": "14C0C", "at": 0x14C0C, "shim": "rom3_14c0c",
        "from": 9040, "args": [0x2267A - 2],
        "arm": [[0x400394, 0x00], [0x400395, 0x01]],
    },
    #{
        /* $14BCE, the free record, on whatever the snapshot's four
         * records hold. NO ARM, AND NOTHING AN ARM COULD DO: the walk
         * runs four iterations whatever the statuses are, because
         * $14BE4 assigns and falls through rather than breaking, so
         * there is no state that makes it do more or less work. The
         * only thing the statuses change is which address comes back,
         * and both machines read the same snapshot. */
        "name": "14BCE", "at": 0x14BCE, "shim": "rom3_14bce",
        "from": 9040, "args": [],
    },
    #{
        /* $14C46, the actor placer, on a band move of one. ARMED TO
         * LEVEL 1, because three of the six levels have no entries at
         * all and the walk over an empty list is a single compare: a
         * reading taken wherever the snapshot happened to be would be
         * measuring a terminator. */
        "name": "14C46", "at": 0x14C46, "shim": "rom3_14c46",
        "from": 9040, "args": [5, 6],
        // THE LEVEL IS A WORD and the arm pokes bytes, so both halves
        // are named: $400394 high, $400395 low. A three-element arm
        // entry was the first try and read 26.98x, the harness taking
        // the 2 as the value and leaving a level word nothing in
        // romdata.h's six-entry directory answers for.
        "arm": [[0x400394, 0x00], [0x400395, 0x01]],
    },
    #{
        /* $15670, the target search. ACTOR 0, and the cost is almost
         * all in the two nested loops: the player walk runs once per
         * live slot and the claim loop four times inside each. A window
         * where no player passes the five filters would read the walk
         * and nothing else. */
        "name": "15670", "at": 0x15670, "shim": "rom3_15670",
        "from": 9040, "args": [0x401302],
    },
    #{
        /* The velocity fold. MODE 3 and not 2, because 3 is the only
         * arm that computes two different scale factors - every other
         * mode shares one - so it exercises both divides. The record
         * is player slot 0, whose velocity pair is non-zero in a
         * running game; a zero pair would clamp the magnitude to $100
         * and cost the same on both sides for the wrong reason. */
        "name": "25E7C", "at": 0x25E7C, "shim": "rom3_25e7c",
        "from": 9040, "args": [0x400018, 3],
    },
    #{
        /* The SLOPE PUSH, and the row used to call it the trackball
         * impulse. The pair it reads is the GROUND GRADIENT $1CC62
         * writes from four corner heights of the grid, which
         * tools/memmap.py has said all along; nothing here reads an
         * input at all. The row was dormant, so the wrong name cost
         * nothing until the routine was substituted.
         *
         * ATTRACT CANNOT REACH IT, and the reason is the master word
         * rather than the controls: $121B8 gates the one call site on
         * the slot being a player AND on $400390 not being 1, and 1 is
         * attract. PLANTING DOES NOT NEED REACH. The routine reads the
         * pair and rewrites the velocity on every call, so this is a
         * real reading of a routine no row can cover. */
        "name": "25DF6", "at": 0x25DF6, "shim": "rom3_25df6",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The plane collision, tube-gated. Same argument as $25DF6:
         * no session on disk dispatches into it, and planting still
         * costs it honestly. Index 0 is a real plane group - $FF is
         * the early return - and the drive record is the first of the
         * 25 at the base of sis_cells, which is what $29CCE's walk
         * hands it. */
        "name": "1CD00", "at": 0x1CD00, "shim": "rom3_1cd00",
        "from": 9040, "args": [0x400018, 0x400A9C, 0],
    },
    #{
        /* The collision dispatch, and the most expensive thing in
         * this family: ~40 cases over 25 drive records, calling
         * $1CD00 from six of them. Player slot 0, which is what the
         * shell passes. */
        "name": "29CCE", "at": 0x29CCE, "shim": "rom3_29cce",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The publish entry. Player slot 0, the record $251DE and
         * $29CCE both hand it. COSTED HERE RATHER THAN BY ab_cycles
         * because the branch that dominates it - sis_rcaba, run only
         * when the quantize moved the tile the point sits on - fires
         * on whether the slot crossed an eight-unit boundary this
         * frame, so two machines timing their own calls would not be
         * timing the same work. From one snapshot both sides see the
         * same tile pair and resolve the compare the same way. */
        "name": "1BAB2", "at": 0x1BAB2, "shim": "rom3_1bab2",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The same publish without the Z word or the rebuild, so this
         * one is the straight line: three word moves and the
         * quantize. Same record, for a comparable reading. */
        "name": "1BB08", "at": 0x1BB08, "shim": "rom3_1bb08",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The wind rose seed. PLANTED BECAUSE IT RUNS AT LEVEL START
         * AND NOWHERE ELSE: $259B4 is its only caller, so a free
         * running pair would have to catch the same level transition on
         * both builds, and by frame 9040 the two are not on the same
         * frame at all. The same slot as the rows above, which is also
         * the record the ROM's own call passes.
         *
         * NO `arm`: the routine has no branch to reach. Its eight
         * iterations run whatever the level word or the record holds,
         * so there is no state to poke and no path to miss. */
        "name": "25B40", "at": 0x25B40, "shim": "rom3_25b40",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The shadow gate. THE COST IS THE BUILDER'S, mostly: the gate
         * itself is a clear, a word read and two compares, and then it
         * calls $264AA, which both sides enter for real. So the ratio
         * here is diluted by work neither build owns, and a reading
         * near 1.00x is what a correct port looks like rather than a
         * port that saved nothing. Same slot as the rows above, whose
         * screen y is inside the window, so the call does reach the
         * builder rather than returning early. */
        "name": "1281C", "at": 0x1281C, "shim": "rom3_1281c",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The spawn queue. THE COST IS MOSTLY $1B12A's, which both
         * sides enter for real: this routine's own work is two byte
         * stores, a scan that stops on the first terminator, and a
         * walk for a free record. So a ratio near 1.00x is what a
         * correct port looks like here, not a port that saved
         * nothing, and the planted call is the only way to price it
         * at all - attract enters this routine once.
         *
         * ARGUMENTS ARE THE ROM'S OWN, read off the stack at the
         * frame-374 call: type 1 and slot index 0, which is $259B4's
         * `pea (0x1).w` and the slot it was walking. */
        "name": "18E6C", "at": 0x18E6C, "shim": "rom3_18e6c",
        "from": 9040, "args": [1, 0],
    },
    #{
        /* The projection and its history, which is $1BAB2 plus the pack
         * and the shift. FLAG 0, the arm that does NOT invalidate the
         * tile pair first: with the pair left alone the publish
         * usually finds it unmoved, so the rebuild stays out of the
         * reading and what is costed is the pack. Player slot 0.
         *
         * AB_CYCLES REACHES THIS ROUTINE, so by the $1A80A rule above
         * this row would be redundant - and it is kept because the two
         * disagree: 0.88x in attract against 0.78x here at level 4,
         * from the same code. The cost depends on the data, as $1A7A8's
         * row does, because the dedup can return before the shift and
         * the publish can skip the rebuild. The spread between the two
         * readings is the evidence for that, not an inconsistency.
         *
         * IT WAS DORMANT UNTIL THE SUBSTITUTION, reporting nothing
         * rather than failing: a row whose shim is missing from the
         * closure is skipped, and rom3_1b9cc did not exist. The summary
         * counts those now ("row(s) whose routine is not substituted"),
         * which is what makes the skip visible. */
        "name": "1B9CC", "at": 0x1B9CC, "shim": "rom3_1b9cc",
        "from": 9040, "args": [0x400018, 0],
    },
    #{
        /* Marble against marble, and the cost is the WALK rather than
         * the hit. Player slot 0 against a board where nothing is near
         * it, which is four records tested and rejected on the first
         * position gate: the arm a frame takes almost every frame.
         *
         * THE LEVEL WORD DECIDES THE COUNT, and the snapshot's level
         * decides which. Whatever it holds, both legs walk the same
         * number, which is what a cost comparison needs; the arm with
         * four is the one the odd levels take.
         *
         * NO ARM IS NEEDED and one was measured not to help: the gates
         * this routine reads are record fields rather than a level
         * gate, so a planted call enters the body whatever the
         * snapshot holds. $1844A's row needs one and this does not,
         * which is the difference between a gate on the level word and
         * a gate on the argument. */
        "name": "1BC88", "at": 0x1BC88, "shim": "rom3_1bc88",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The proximity scan, and its cost is the WALK: up to 25
         * players, 2 marbles and 4 type-4 records, each a status byte
         * and a position pair. Player slot 0 is the identity argument,
         * which the walk skips - so this times the full sweep rather
         * than an early hit. The point is far enough from everything
         * that no record matches, which is the expensive path and the
         * one worth measuring. */
        "name": "17CB8", "at": 0x17CB8, "shim": "rom3_17cb8",
        "from": 9040, "args": [0x400018, 0x7FFF, 0x7FFF, 0x180],
    },
    #{
        /* The forward respawn search. One player record, and the cost
         * is the walk over that level's point list - 144 entries on
         * level 5, the longest - each one a group compare and, on a
         * match, a proximity scan. Level word 4 is in effect at 9040,
         * so this times the level-4 list.
         *
         * 0.97x, AND IT WAS 1.06x FIRST. The metric compiled to a 16-bit
         * shift widened afterwards with `andi.l #$FFFF`, six bytes per
         * point where $26418 widens before shifting and spends none;
         * writing the pick and the sum as separate statements got the
         * ROM's order back and 816 cycles with it. The shape of that fix
         * is in proximity.h, since $17CB8 shares the metric and is
         * unchanged at 0.92x either way. */
        "name": "2637A", "at": 0x2637A, "shim": "rom3_2637a",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The reverse search, which calls the forward one first and
         * only walks when that found nothing - so this times BOTH
         * passes, and is the honest cost of a respawn point lookup.
         *
         * 0.89x, AND BOTH PASSES ARE NOW OURS. It read 1.00x while
         * $2637A was Atari's and almost the whole figure; substituting
         * the forward pass and the scan under it took 118,841 to
         * 106,305 against an unchanged ROM leg of 118,611.
         *
         * THE SAVING IS THE SCAN'S, NOT THIS ROUTINE'S. The walk here is
         * not entered on this input - see oracle_effects.rhai's note,
         * which found no recording that enters it at all - so what this
         * row times is the forward pass plus about 230 cycles of clears
         * and an early return. A change in the number is a change in
         * $17CB8 or $2637A before it is a change in this port. */
        "name": "262B2", "at": 0x262B2, "shim": "rom3_262b2",
        "from": 9040, "args": [0x400018],
    },
    #{
        /* The enemy-record publish. $401650 is the 36-record block on a
         * $10 stride that $18714 and $187D0 fill, so record 0 is the
         * argument. Two byte reads, two shifts and the quantize - the
         * shortest of the publish family.
         *
         * THE ENEMIES ARE TORN DOWN BY 9040 and the bytes at $401650 are
         * stale, which does not matter HERE and would matter in the
         * effects row: $186AC builds them only while the level word is 3
         * and a live slot carries region 4 or 5, and this warmup is
         * on level 4. The cost survives it because the routine is
         * branchless, and that is measured rather than assumed - a row
         * aimed at 7231, where the enemies are live and the ROM's own call
         * is handed $401650, reports the same 383 and 347 to the cycle.
         * Do not copy this `from` into a row that reads the DATA.
         *
         * 0.90x, AND IT DECOMPOSES against $1BB50's own row above: the
         * quantize alone costs 243 and 231, so the eleven instructions
         * this adds are 140 of the ROM's figure against 116 of ours,
         * 0.83x on the part actually replaced. Neither number alone says
         * which half moved, which is why both rows stay. */
        "name": "1BB28", "at": 0x1BB28, "shim": "rom3_1bb28",
        "from": 9040, "args": [0x401650],
    },
    #{
        /* The level-4 marble capture scan. Nine records, each one two
         * byte tests and, past those, two absolute differences against
         * the display pair - so the cost is the walk, and the walk runs
         * to nine whether or not anything is in reach.
         *
         * 9620, NOT THE 9040 THE ROWS ABOVE USE, and the frame is the
         * whole measurement. $19262 gates on the record's region
         * being 1 and at 9040 that byte is $0C, so the planted call
         * returned in 185 ROM cycles having tested two things - a
         * number that says nothing about the walk. A watch on $400033
         * for the value 1 across the recording fires at 1801, 4930,
         * 9615 and 9617; 9620 is inside the last window with the level
         * word still 4 and all nine records live at $401890.
         *
         * 3929 AGAINST 3787, WHICH IS 0.96x, measured when the port
         * landed. The figure is the walk plus one squash plus $194BA,
         * which is still Atari's on both sides: what our half of it
         * replaces is nine iterations of two byte tests and two word
         * differences. */
        "name": "1924E", "at": 0x1924E, "shim": "rom3_1924e",
        "from": 9620, "args": [0x400018],
    },
    #{
        /* The level-4 landing scan. Thirty-six records, each a word
         * test and then two byte compares, so the cost is the walk.
         *
         * 7231 IS $1BB28's FRAME AND FOR ITS REASON: the enemy records
         * are built only while the level word is 3 and a live slot
         * carries region 4 or 5, and by 9040 they are torn down. A row
         * at 9040 would walk 36 records whose code is 0 and report the
         * `bne` and nothing else.
         *
         * 7240 AND NOT 7231, WHICH IS $1BB28's OWN FRAME. The second
         * gate is the latch at $400760, and a breakpoint on $1883E -
         * the first instruction past both gates - first lands at frame
         * 7234. At 7231 the planted call returned in 259 ROM cycles
         * having tested two things, which is the same trap the $1924E
         * row above records and is why the number is written down here
         * rather than quietly replaced.
         *
         * At 7240 record 0 is the one detached of the 36, its code
         * $FFFF and its tile ($45,$37), so the walk runs to 36 and one
         * iteration takes the tile compares.
         *
         * 2669 AGAINST 2567, WHICH IS 0.96x. The gated call at 7231 was
         * 259 against 241: the same 0.93x on a tenth of the work, which
         * is what a cost row for a gated routine reports when the gate
         * is shut, and why the ratio alone never says the window is
         * right. */
        "name": "1881C", "at": 0x1881C, "shim": "rom3_1881c",
        "from": 7240, "args": [0x400018],
    },
    #{
        /* The impact. The quiet arm is the one the planted call takes
         * from here, the same arm the effects row's three probes land
         * on, so this is a cost for the midpoint test and a script
         * plant rather than for the planter underneath.
         *
         * 803 AGAINST 639, 0.79x. The ROM reaches the midpoint through
         * four sign extensions and a `movem` of five registers; the C
         * sign-extends two bytes and keeps the pair in registers. */
        "name": "25C74", "at": 0x25C74, "shim": "rom3_25c74",
        "from": 7730, "args": [0x400018, 0],
    },
    #{
        /* The level-4 catch test. Ten type-$0F records, each a status
         * test and then four box compares against the display pair.
         *
         * THEY ARE BIRDS. This row and the differential both called
         * them holes, after the port in src/slots.c that $19D94's
         * rewrite replaced; $4019F8 is sis_birdrec, from Atari's own
         * type table, and the four fields a trigger writes are the
         * four a bird spawn writes.
         *
         * 10800 FOR THE SAME REASON 1924E TOOK 9620: the array has to
         * be LIVE or the walk is ten `tst.b`s and nothing else. At 9040
         * every one of the ten status bytes is 0, because $10392 clears
         * the array at level entry and $19AF4 only plants later. A
         * write watch on record 0's status for the value 1 fires at
         * 10737, 10977, 11217, 11473, 11729 and 11985; 10800 is inside
         * the first window, with the level word still 4 and records 0
         * and 1 both live and untriggered. */
        "name": "19D94", "at": 0x19D94, "shim": "rom3_19d94",
        "from": 10800, "args": [0x400018],
    },
    #{
        /* The caught-by-enemy scan. Four actor records, and the cost
         * past the status test is a double pointer dereference per
         * record and then three box compares in x, y and z - the
         * widest of the three catch scans.
         *
         * 2000 AND THE LEVEL WORD IS 1. A breakpoint on $14EF8, the
         * `movea.l (0x58,A3),A0` that only runs for a live record, is
         * first reached at frame 1959 - which is the attract stretch
         * where the type-4 records are planted. At 2000 record 1 is
         * live in mode 0 with its box pointer at $20C30, so the walk
         * does the full dereference and box test. */
        "name": "14E92", "at": 0x14E92, "shim": "rom3_14e92",
        "from": 2000, "args": [0x400018],
    },
    #{
        /* The color RAM clear, which is one loop of $200 longs and
         * therefore the same work from any frame: nothing it reads can
         * change what it writes. 306 is where the census first sees it,
         * and the plant from that frame is the whole routine.
         *
         * A SHAPE GAP AND NOT A WORK GAP. Both bodies are one `clr.l
         * (A0)+`; the difference is the 512 loop ends around it. The
         * ROM closes with `dbf`, and the first version of this port
         * closed with the `cmpa.l #$B00800,A0` GCC reaches for once it
         * has eliminated the counter in favor of the end address: 1.63x,
         * 36 cycles an iteration against the ROM's 22. SIS_REG pinning
         * the counter to D0 gets `subq.w #1,D0` and `bne` instead,
         * which is 1.18x. GCC does not emit `dbf` from any shape tried,
         * so the last four cycles an iteration are not reachable from
         * C and the gap is this instruction and nothing else. */
        "name": "121A6", "at": 0x121A6, "shim": "rom3_121a6",
        "from": 306, "args": [],
    },
    #{
        /* $11AC2, the sis_rlinks seed: 66 words out of ROM and into
         * cart RAM, with no input and no branch. Costed because a block
         * copy is where codegen shows up multiplied - a loop body two
         * instructions worse than the ROM's `move.w (A1)+,(A0)+` pays
         * that 66 times - and because there is nothing else to get
         * wrong, so the number IS the port.
         *
         * Planted rather than paired: $11AC2 runs when $12FD0 finds
         * sis_reccount nonzero, which no attract frame does, so
         * check-cycles has nothing to pair and this gate is the only
         * one that can price it. */
        "name": "11AC2", "at": 0x11AC2, "shim": "rom3_11ac2",
        "from": 306, "args": [],
    },
    #{
        /* The playfield clear, $121A6's twin: four times the longs over
         * four times the region, and the same loop around the same
         * store. 307 is where the census first sees it, one frame after
         * the color RAM clear, both being level-entry work.
         *
         * THE TWO RATIOS SHOULD AGREE and that is the point of costing
         * both. The per-iteration gap is one instruction - the ROM's
         * `dbf` against a `subq.w` and a `bne` - so a routine with four
         * times the iterations should show the same ratio, not a worse
         * one. A divergence between these two rows would mean something
         * other than the loop end differs. */
        "name": "12174", "at": 0x12174, "shim": "rom3_12174",
        "from": 307, "args": [],
    },
    /* $18FD0 HAS NO ROW HERE ON PURPOSE. A planted one was written and
     * then taken out: ab_cycles reaches the expander in attract and
     * costs it at 0.99x, the same figure the plant gave, and this table
     * is for what ab_cycles CANNOT reach. Two rows measuring one
     * routine by two mechanisms agree by construction and fail
     * together, so the second buys nothing but gate time. The clears
     * above are here because their ab rows are retired and gone. */
    #{
        /* The spawn planter, costed on SUB-OP 4 - the full level-entry
         * setup, which is the only one of the three that does work
         * worth timing. Sub-ops 2 and 9 are six stores each.
         *
         * TWO ARGUMENTS, and the second is read as a BYTE at
         * `(0xf,SP)` - the low byte of the pushed long - so a 4 here
         * is the sub-op the ROM sees.
         *
         * 943 is the frame the two respawn rows above use, and for the
         * same reason: a breakpoint on $25C32, the `jsr $2591A` inside
         * the sub-op-4 arm, first stops there. The setup underneath
         * reaches sis_rfind, the windrose seed, the scroll and the
         * requester, so this is the deepest planted call in the
         * table. */
        "name": "25BAE", "at": 0x25BAE, "shim": "rom3_25bae",
        "from": 943, "args": [0x400018, 4],
    },
    #{
        /* The switch fold: one board port read, three bytes of work RAM
         * and nineteen instructions, with no branch in it at all.
         *
         * NO ARM AND NO ARGUMENTS, and nothing to gate: every address
         * is an absolute in its own instruction stream and the one
         * input comes from $F60001, which no poke can reach. So the
         * only thing the frame decides is what the port happens to
         * read, and the routine is branchless, so it cannot decide the
         * cost either. 600 is a warmed attract frame. */
        "name": "2893C", "at": 0x2893C, "shim": "rom3_2893c",
        "from": 600,
    },
    #{
        /* The palette cycle, ARMED ONTO ITS LONG PATH ON PURPOSE.
         *
         * Six calls in seven return after three instructions, and the
         * round prep leaves the prescaler at $FF, which returns after
         * two. So an unarmed row here would time a `tst.b` and a
         * branch, agree to the cycle on both images, and say nothing
         * about the carry, the wrap or the push that are the whole
         * routine. Poking the prescaler to 6 puts both legs on the
         * seventh call: the carry runs, the phase steps, and $26B66
         * is entered. Taking the arm away must collapse the number,
         * or the arm is doing nothing.
         *
         * The cursor is armed with it so the push has somewhere
         * bounded to land and both legs do the same work. THE CURSOR
         * IS A LONG and the arm pokes bytes, so all four are named:
         * $0040040C is the queue floor, and arming only the low byte
         * would leave the top three to whatever the snapshot held.
         * This times the PAIR, since the stock leg's $26D4E calls
         * Atari's $26B66 and ours calls ours. */
        "name": "26D4E", "at": 0x26D4E, "shim": "rom3_26d4e",
        "from": 600,
        "arm": [[0x400460, 0x06],
                [0x400408, 0x00], [0x400409, 0x40],
                [0x40040A, 0x04], [0x40040B, 0x0C]],
    },
    #{
        /* The drain, ARMED WITH ONE QUEUED SET. Left to the live
         * cursor this row reads 151 cycles, which is a short drain of
         * whatever frame 600 happened to leave queued; armed it reads
         * 1043. Seven times the work, and the difference is the point:
         * the number has to be of a KNOWN record or it is of nothing
         * in particular.
         *
         * Set 4 is the arm because it is the larger of the two records
         * the differential reads: 11 words through 11 destination
         * longs, against record 0's 4. The cursor goes one byte above
         * the floor, which is a queue of exactly one.
         *
         * THE INNER LOOP IS THE COST, and both legs walk the same
         * record out of the same ROM table, so this is a straight
         * comparison of two ports of one walk. */
        "name": "26B88", "at": 0x26B88, "shim": "rom3_26b88",
        "from": 600,
        "arm": [[0x40040C, 0x04],
                [0x400408, 0x00], [0x400409, 0x40],
                [0x40040A, 0x04], [0x40040B, 0x0D]],
    },
    #{
        /* The marble color pulse, ARMED SO BOTH SLOTS PUBLISH AND BY
         * DIFFERENT ARMS. The walk runs sis_nslots records and does
         * nothing for a slot whose cursor is $FF, which is what
         * setup.c seeds, so an unarmed row would time a walk that
         * skips everything.
         *
         * Slot 0 is armed with +$19 clear and slot 1 with it set, so
         * one call takes BOTH sides of the two branches: sis_pulsetab0
         * into palette word 3 and sis_pulsetab1 into word 7. That is
         * the cost of the routine doing all the work it can do.
         *
         * $400018 and $4000FA are the two slot bases, $E2 apart. The
         * count is a WORD at $400396 and the arm pokes bytes, so both
         * halves are named. */
        "name": "26BEE", "at": 0x26BEE, "shim": "rom3_26bee",
        "from": 600,
        "arm": [[0x400396, 0x00], [0x400397, 0x02],
                [0x400088, 0x04], [0x4000F0, 0x00], [0x400031, 0x00],
                [0x40016A, 0x04], [0x4001D2, 0x00], [0x400113, 0x01]],
    },
    #{
        /* $26BEE's twin, armed the same way and for the same reason:
         * both slots publishing, one by each arm. The cursor is +$71
         * here, at $400089 and $40016B, and there is no +$D8 gate to
         * clear. Two rows rather than one because the routines differ
         * in their shift and their bound, so their costs are not the
         * same measurement. */
        "name": "26C78", "at": 0x26C78, "shim": "rom3_26c78",
        "from": 600,
        "arm": [[0x400396, 0x00], [0x400397, 0x02],
                [0x400089, 0x04], [0x400031, 0x00],
                [0x40016B, 0x04], [0x400113, 0x01]],
    },
    #{
        /* $28C38, planted on a timer staged in scratch rather than on
         * either of the two the game keeps. The record is the whole
         * input, so where it lives says nothing about the cost, and a
         * staged one is the only way to choose WHICH of the three
         * paths is measured.
         *
         * THE EXPENSIVE PATH IS THE ONE IN SIXTY, and that is what
         * this arms: both prescalers at 0, so the call carries both
         * stages and moves the seconds word. The other fifty-nine
         * calls decrement one byte and return, which is a real cost
         * but not the one a port can get wrong expensively.
         *
         * THE ARM IS WORTH FOUR CYCLES HERE AND THAT WAS MEASURED,
         * NOT ASSUMED. Removing it reads 213 against 213 rather than
         * 209 against 213, because the snapshot holds ZEROS at
         * $401200: unarmed the call already takes the full-carry path,
         * and all the arm changes is putting the seconds word above
         * zero so the measured tick is an ordinary second rather than
         * the expiring one, which is one `ori` more.
         *
         * IT IS KEPT FOR A DIFFERENT REASON THAN COST. The row would
         * otherwise be measuring whatever the movie happened to leave
         * at a scratch address, which is a property of the warmup
         * frame and not of the routine: moving `from` would silently
         * change which of the three paths this reports. Every byte is
         * armed, the two reserved ones included, so the input is
         * stated rather than inherited.
         *
         * WHICH ALSO MEANS THIS ROW CANNOT BE THE TEETH FOR THE STOP
         * SENTINEL OR THE PRESCALER BOUNDARIES. A cost row reports a
         * number; diff_28c38 is what fails on those, and it does.
         *
         * AND IT IS THE ONLY ROW THAT COSTS THE REAL TICK. The
         * ab_cycles row on this routine reads 63 cycles on all twelve
         * calls with ZERO SPREAD, because the recording's live record
         * is one in sixty and the other is disabled: what it times is
         * the stop sentinel, five instructions and a return. A ratio
         * from that says nothing about the arithmetic, which is why
         * this row exists for a routine that already has one. */
        "name": "28C38", "at": 0x28C38, "shim": "rom3_28c38",
        "from": 600, "args": [0x401200],
        "arm": [[0x401200, 0x00], [0x401201, 0x64],
                [0x401202, 0x00], [0x401203, 0x5A],
                [0x401204, 0x00], [0x401205, 0x5A]],
    },
    #{
        /* $1AC18, planted. THE PORTS ARE THE INPUT AND THEY CANNOT BE ARMED, which is
         * what makes this a cost row and nothing more. $F20000 answers
         * no debug write, so both runs read whatever the board gives
         * and the correction path is not reachable from here. The
         * ARMED bytes are the stored samples and deltas, which decide
         * which way the comparison goes against a port of 0: slot 0 is
         * set up so both axes see a large negative delta against a
         * positive stored one, which is the correcting path, and slot
         * 1 so both are in range, which is the short one. One call
         * then walks both.
         *
         * WHAT THE ARM IS WORTH, MEASURED: 847 cycles against 797
         * unarmed on the ROM side, 511 against 469 on ours. So it does
         * reach the correcting path, and it is 50 cycles rather than a
         * different routine. Kept because without it the row measures
         * whatever the warmup frame left in two records, which is a
         * property of the recording.
         *
         * A ROUTINE WITH NO ARGUMENTS AND NO ANSWER, so the row says
         * nothing about correctness: diff_1ac18 and test_trackball do
         * that, and between them they reach what this cannot. */
        "name": "1AC18", "at": 0x1AC18, "shim": "rom3_1ac18",
        "from": 600,
        "arm": [[0x400018 + 0xC6, 0x01], [0x400018 + 0xC7, 0x01],
                [0x400018 + 0xC8, 0x70], [0x400018 + 0xC9, 0x70],
                [0x400018 + 226 + 0xC6, 0x01],
                [0x400018 + 226 + 0xC7, 0x01],
                [0x400018 + 226 + 0xC8, 0x10],
                [0x400018 + 226 + 0xC9, 0x10]],
    },
    #{
        /* $1A8D2, the sprite emitter. PLANTED BECAUSE NOTHING CALLS IT
         * DIRECTLY: all 23 of its sites are `jsr (A4)` against the
         * entry that $26F46 loads once, so there is no call for
         * substitute.py to rewrite and no `before` for ab_cycles to
         * pair on. The entry JMP is the whole redirect, which is also
         * why this row is the only cost figure the routine has.
         *
         * THE ARM STAGES THE WHOLE INPUT, because the emitter reads
         * nothing the machine has: a frame descriptor at $401400, a
         * format A part list of 8 at $401420, the four stream cursors
         * pointed into motion object RAM and the sequence counter
         * zeroed. Eight parts rather than one so the figure is of the
         * loop and not of the prologue.
         *
         * WHAT THE ARM IS WORTH is the entire measurement here and not
         * a correction to it. Unarmed, the four cursors hold whatever
         * the warmup left and the frame pointer is read out of
         * uninitialized RAM, so the run either emits a different number
         * of parts or walks a list that is not there. There is no
         * meaningful unarmed number to compare against, which is the
         * opposite of $1AC18's 847-against-797. */
        "name": "1A8D2", "at": 0x1A8D2, "shim": "rom3_1a8d2",
        "from": 600, "args": [0x401400, 0x10, 0x20, 0x4000],
        "arm": [[0x401400, 0x02], [0x401401, 0x03],
                [0x401408, 0x00], [0x401409, 0x40],
                [0x40140A, 0x14], [0x40140B, 0x20],
                [0x401420, 0x08], [0x401421, 0x01],
                [0x401422, 0x00], [0x401423, 0x02],
                [0x401424, 0x11], [0x401425, 0x11],
                [0x401426, 0x12], [0x401427, 0x12],
                [0x401428, 0x13], [0x401429, 0x13],
                [0x40142A, 0x14], [0x40142B, 0x14],
                [0x40142C, 0x15], [0x40142D, 0x15],
                [0x40142E, 0x16], [0x40142F, 0x16],
                [0x401430, 0x17], [0x401431, 0x17],
                [0x401432, 0x18], [0x401433, 0x18],
                [0x4003F6, 0x00], [0x4003F7, 0xA0],
                [0x4003F8, 0x20], [0x4003F9, 0x00],
                [0x4003FA, 0x00], [0x4003FB, 0xA0],
                [0x4003FC, 0x20], [0x4003FD, 0x80],
                [0x4003FE, 0x00], [0x4003FF, 0xA0],
                [0x400400, 0x21], [0x400401, 0x00],
                [0x400402, 0x00], [0x400403, 0xA0],
                [0x400404, 0x21], [0x400405, 0x80],
                [0x400406, 0x00], [0x400407, 0x00]],
    },
    #{
        /* $26E14, the page flip. ONLY THE SEQUENCE STREAM DECIDES THE
         * COST: the loop has no other branch, the y transform is
         * straight-line, and x, attr and y are copied whatever they
         * hold, so what the warmup left in those three streams changes
         * the numbers not at all and is deliberately not armed.
         *
         * WHAT IS ARMED IS THE TERMINATOR. $4003AE is set to 0, which
         * puts the read bank at $A02000 and the write bank at $A02200,
         * and the read bank's sequence words are $7FFF for k 0 to 10
         * and then 11 at k=11. The routine stops after the entry whose
         * sequence word equals its own index, so that is TWELVE
         * iterations, pinned rather than inherited.
         *
         * NAME THE EDIT: drop the [0x A02196, 0x00] / [0x A02197, 0x0B]
         * pair and the terminator never matches, the loop runs its full
         * 60, and the cost changes by a factor of five. Set $4003AE to 8
         * instead and the arm lands in the bank the routine WRITES
         * rather than the one it reads, so the sentinel is overwritten
         * before it is tested. Either way the row reports a different
         * number, which is what makes this an arm and not decoration. */
        "name": "26E14", "at": 0x26E14, "shim": "rom3_26e14",
        "from": 600, "args": [2],
        "arm": [[0x4003AE, 0x00], [0x4003AF, 0x00],
                [0xA02180, 0x7F], [0xA02181, 0xFF],
                [0xA02182, 0x7F], [0xA02183, 0xFF],
                [0xA02184, 0x7F], [0xA02185, 0xFF],
                [0xA02186, 0x7F], [0xA02187, 0xFF],
                [0xA02188, 0x7F], [0xA02189, 0xFF],
                [0xA0218A, 0x7F], [0xA0218B, 0xFF],
                [0xA0218C, 0x7F], [0xA0218D, 0xFF],
                [0xA0218E, 0x7F], [0xA0218F, 0xFF],
                [0xA02190, 0x7F], [0xA02191, 0xFF],
                [0xA02192, 0x7F], [0xA02193, 0xFF],
                [0xA02194, 0x7F], [0xA02195, 0xFF],
                [0xA02196, 0x00], [0xA02197, 0x0B]],
    },
    #{
        /* $26F3E, THE DISPLAY-LIST BUILDER, and the one routine here
         * whose cost is mostly other people's: it calls $1B12A once per
         * queued object, $1A7A8 three times over the whole queue, and
         * $1A8D2 up to twenty times. All three are ours, so the number
         * below is the whole chain and not this routine's own shell.
         *
         * NO ARGS AND NO ARM. Every address it touches is an immediate,
         * and unlike $26E14 it needs no sentinel planted: the snapshot
         * carries a live display list, which is the input. Warmed to
         * 900 so the attract course has objects in it - at 600 the
         * queue is short enough that the three sort passes dominate and
         * the arms barely run.
         *
         * NAME THE EDIT THAT MAKES IT FAIL: this gate reports rather
         * than asserts a ratio, so what fails is a planted call that
         * misses - drop the shim name and the row cannot pair, which
         * the summary rejects. */
        "name": "26F3E", "at": 0x26F3E, "shim": "rom3_26f3e",
        "from": 900, "args": [],
    },
    #{
        /* $12D46, AND THE NUMBER IS MOSTLY NOT OURS. Fourteen
         * instructions around two calls: $12D6E, which is still
         * Atari's and which BOTH runs enter through the same reverse
         * entry, and sis_drive_op, which is ours already and has its
         * own row. What is left to measure is a sentinel test and
         * three pushes, so a ratio near 1.00x here says the wrapper
         * costs nothing and nothing more than that.
         *
         * MEASURED BECAUSE THE RULE SAYS TO, and recorded with this
         * caveat so the figure is not read as covering the chain.
         *
         * A LITERAL AND NOT sis_script_plant, because this table is
         * built before the ELF is loaded below and the routine only
         * stores what it is handed: any stable pointer-shaped value
         * measures the same work. diff_12d46.rhai stages our stream's
         * pointer, which is what asserts the storing. */
        "name": "12D46", "at": 0x12D46, "shim": "rom3_12d46",
        "from": 600, "args": [0x1D854],
    },
    #{
        /* $28DB8 WITH NOTHING TO WAIT FOR, which is the only call this
         * gate can make. The routine's cost is n frames of $28DEA by
         * construction, and $28DEA ends only when an interrupt runs, so
         * a masked plant with any count above 0 parks there until the
         * watchdog resets the board. A count of 0 never enters the
         * loop and returns, so what is measured is the prologue, the
         * argument read, the saved byte and the loop's entry test.
         *
         * SAY WHAT THAT IS WORTH: it is the wrapper, not the hold, and
         * it would catch work added before the loop rather than
         * anything about the waiting. The hold itself is checked by
         * diff_28db8.rhai, which counts the waits exactly.
         *
         * AND THE 1.25x IT REPORTS IS A TRADE, READ IN THE WRONG
         * DIRECTION HERE. GCC hoists sis_frame_wait's address into A2,
         * which costs a third register in the movem and a lea before
         * the loop, about the 30 cycles this row sees; in exchange
         * every iteration calls `jsr (a2)` and compares a value already
         * widened in D3, where the ROM reloads and sign-extends the
         * byte on each pass. So the fixed cost is higher and the
         * per-frame cost is lower, and this row measures only the half
         * that got worse. It is 30 cycles against the 4,500 a single
         * frame of waiting takes, and the port is 46 bytes to Atari's
         * 50, so nothing is being chased: forcing an abs.l call to
         * flatter this number would make the real path slower. */
        "name": "28DB8", "at": 0x28DB8, "shim": "rom3_28db8",
        "from": 600, "args": [0],
    },
    #{
        /* $28FA0, which is argument marshalling and two BIOS calls.
         * Both runs enter the SAME BIOS, out of the same ROM, so what
         * this ratio measures is the three narrowings and the two
         * argument pushes and nothing else: the blitter's own work is
         * common to both sides and cancels. A row that says so is
         * worth more than one that lets the number be read as covering
         * the glyph blit.
         *
         * THE 902 CYCLES IT REPORTS ARE THE BIOS SEAM, ALREADY KNOWN
         * AND ALREADY FILED. $28F62's row in routines.rhai measures 916
         * for the same step: Atari reaches a blitter with
         * `pea; pea; jsr $142; addq` and we go through bios_stage_blit
         * and bios_perform, three nested calls where the ROM has one.
         * Its 1.77x and this 1.32x are the same overhead against
         * different amounts of shared BIOS work in the denominator, so
         * this row adds a second witness to project-sisyphus-dbr9
         * rather than a finding of its own. */
        "name": "28FA0", "at": 0x28FA0, "shim": "rom3_28fa0",
        "from": 600, "args": [5, 7, 0x3400],
    },
    #{
        /* $28EB2, which is the formatter plus the placer above. Its
         * twin $28E3C carries a cost-only row in routines.rhai at
         * 1.85x, and for the same reason: two BIOS services reached
         * through bios_stage_blit and bios_perform where the ROM uses
         * one `jsr` through the low table. Expect this to land near the
         * twin's figure; a number far from it would mean something in
         * this port and not in the seam.
         *
         * FLAGS 2 SO THE TRIM RUNS, because a row that took the gate's
         * short arm would measure the formatter and the placer and skip
         * the third call entirely. */
        "name": "28EB2", "at": 0x28EB2, "shim": "rom3_28eb2",
        "from": 600, "args": [1234, 2, 5, 7, 7, 0x3400],
    },
    #{
        /* $12DAE, THE DUPLICATE CHECK, measured on its LONGEST path.
         * The argument is $1DEC0, the spawn directory itself: the
         * routine reads only the long at +$2 of what it is handed, and
         * the directory's +$2 is the middle of a ROM pointer, which no
         * live record carries as a script. So the answer is a miss and
         * all 25 records are walked, where a hit would stop at
         * whichever index the snapshot happened to put it at and
         * measure a different amount of work on each side of a later
         * change. Both runs read the same bytes either way; this makes
         * the amount of work read the same too. */
        "name": "12DAE", "at": 0x12DAE, "shim": "rom3_12dae",
        "from": 600, "args": [0x1DEC0],
    },
];

let ONLY = "";
try { if params.only != () { ONLY = "" + params.only; } } catch { ONLY = ""; }
if ONLY != "" { print("cycles_planted: ONLY " + ONLY); }

/* AN ONLY THAT NAMES NO ROW MUST FAIL, and until this was here it did
 * not: the filters below `continue` past every row, the summary prints
 * "0 routine(s), 0 findings" and the gate exits clean. That is the same
 * hazard ab_summary.py's --expect closed for check-sub and
 * check-cycles, reached a different way, because this gate is one
 * process over the whole table rather than one process per routine.
 *
 * The check is against the TABLE, not against what ran. A row whose
 * shim is absent from the current image is reported as absent and is
 * not a typo, so matching the name here and failing only when nothing
 * matches keeps those two apart.
 *
 * NAME THE EDIT: `make check-cycles-planted ONLY=nosuchrow` fails here
 * and passed before. */
if ONLY != "" {
    let found = false;
    for r in rows { if r.name.to_upper() == ONLY.to_upper() { found = true; } }
    if !found {
        throw "cycles_planted: ONLY " + ONLY + " names no row in the table";
    }
}

fn belong(v) {
    [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]
}

// Plant one call and return the cycles it took, or -1 if it never
// reached the sentinel.
fn cost(m, entry, args) {
    /* The sentinel is the return address at 0(A7); the arguments follow
     * it in call order, which is where the m68k C convention puts them
     * and where every one of these routines reads them from. */
    let frame = belong(global::SENTINEL);
    for a in args {
        for b in belong(a) { frame.push(b); }
    }
    m.write_bytes(0, global::CALL_SP, frame);
    m.set_reg(0, "A7", global::CALL_SP);
    m.set_reg(0, "PC", entry);
    let n = 0;
    while n < global::CEILING {
        m.step();
        n += 1;
        if m.pc(0) == global::SENTINEL { return n; }
    }
    -1
}

let fails = [];
let lines = [];
/* Rows whose shim is not in the current ROM3 image: see the note at the
 * lookup for why those are skipped rather than failed. */
let absent = [];

/* ROWS ARE GROUPED BY WARMUP FRAME, AND THE REPLAY IS WHY. Costing a
 * planted call is cheap - the ceiling is 200000 cycles and the longest
 * row here spends under 10000 - but GETTING to the state costs a movie
 * replay, and this file used to pay one per row. Ten of the sixteen
 * rows warm to frame 9040, so the gate replayed 9040 frames ten times
 * over: 123290 frames against the 31770 the five distinct warmups
 * actually need. It ran for minutes with nothing printed, which reads
 * exactly like a hang - it was interrupted as one - and a gate nobody
 * wants to run is a gate that stops being run.
 *
 * THE GROUPING STRENGTHENS THE COMPARISON RATHER THAN WEAKENING IT. A
 * row's two costs still come from one snapshot; now every row sharing a
 * warmup comes from the SAME snapshot, so two rows on frame 9040 are
 * costed against provably identical memory instead of two replays that
 * merely ought to have matched. */
let warmups = [];
for r in rows {
    if ONLY != "" && r.name.to_upper() != ONLY.to_upper() { continue; }
    let seen = false;
    for w in warmups { if w == r.from { seen = true; break; } }
    if !seen { warmups.push(r.from); }
}

/* ASCENDING, BECAUSE THE WARMUPS ARE NESTED AND ONE REPLAY PASSES ALL
 * OF THEM. Grouping by frame cut sixteen replays to five, but those
 * five still started from frame 0 apiece - 2110, 5080, 6200, 9040 and
 * 9340, which is 31770 frames to reach a deepest mark of 9340. Frame
 * 2110 was replayed five times over.
 *
 * So the movie is replayed ONCE, monotonically, snapshotting as it
 * passes each mark: 9340 frames total, and every later mark is reached
 * by CONTINUING rather than restarting. Nothing about a snapshot's
 * contents changes - frame 9040 reached by running 9040 frames is the
 * same machine either way, because a movie replay is deterministic and
 * these are the same frames in the same order. Sorted by hand; the
 * list is five long and a sort predicate is one more thing to be
 * wrong about. */
for i in 0..warmups.len() {
    for j in 0..(warmups.len() - 1 - i) {
        if warmups[j] > warmups[j + 1] {
            let t = warmups[j];
            warmups[j] = warmups[j + 1];
            warmups[j + 1] = t;
        }
    }
}

// ONE MACHINE, ONE SNAPSHOT PER MARK, BOTH COSTS, and the STOCK set is
// what makes that possible: it carries the ROM3 chips in the empty
// sockets but NOT the patched entries, so Atari's $1912C is still
// Atari's and rom3_1912c is still resolvable. Planting the first runs
// the ROM and planting the second runs ours, from memory that is
// byte-identical because the snapshot is the same one.
//
// TWO MACHINES WAS THE FIRST ATTEMPT AND IT CANNOT WORK. Warmed to the
// same frame, the stock set read level word 4 and the mod set 1 - so
// the gate resolved differently and the costs were of different work.
// That is the same failure ab_cycles has, moved.
let m = open_lenient("marblemadness", global::SET_STOCK);
m.load_elf(global::ELF);
m.load_movie_lenient(global::MOVIE);
m.detect_hangs();

let bases = [];
let base_lvls = [];
let at = 0;
for warm in warmups {
    m.run_frames(warm - at);
    at = warm;
    base_lvls.push(m.read(0, 0x400394) * 256 + m.read(0, 0x400395));
    bases.push(m.snapshot());
}

for wi in 0..warmups.len() {
    let warm = warmups[wi];
    let base = bases[wi];
    let lvl = base_lvls[wi];

    for r in rows {
        if ONLY != "" && r.name.to_upper() != ONLY.to_upper() { continue; }
        if r.from != warm { continue; }

        /* A ROW WHOSE SHIM IS NOT IN THE IMAGE IS SKIPPED AND COUNTED,
         * not a failure. Most of this table's rows describe routines
         * that moved to old-ports/, so their shims are gone and will
         * come back one at a time as each routine is rewritten. Failing
         * on the first absent one would make this gate unusable for the
         * whole rewrite, and deleting the rows would throw away the
         * measured windows and warmups they carry, which are the
         * expensive part and are still true.
         *
         * IT IS REPORTED RATHER THAN PASSED OVER, because "no rows ran"
         * and "every row agreed" must not print the same way. The count
         * below says how many were absent, so a routine that silently
         * stopped being substituted shows up as the table shrinking. */
        let shim = ();
        let have_shim = true;
        try { shim = m.address(0, r.shim); } catch { have_shim = false; }
        if !have_shim { absent.push(r.name); continue; }

        /* A row with no `args` takes none - $1912C and $1844A are both
         * context-only - and gets an empty frame, which is what this
         * file planted for everything before the t789 family arrived. */
        let args = [];
        try { if r.args != () { args = r.args; } } catch { args = []; }

        /* BOTH COSTS RESTORE FIRST NOW. The old code let the ROM's call
         * run straight off the warmed machine and restored only before
         * ours, which is correct for one row per machine and wrong the
         * moment a second row follows on the same one: it would have
         * inherited whatever the previous row's shim wrote. */
        /* ARMING, APPLIED AFTER EVERY RESTORE AND TO BOTH SIDES. A row
         * with `arm` pokes bytes into the restored snapshot before the
         * call, which is how a routine behind a STATE gate rather than a
         * level gate gets costed at all: $13D38 runs only while the
         * dispatcher holds mode $0A, and nothing in either recording
         * puts it there.
         *
         * IT MUST BE INSIDE THE LOOP AND NOT BESIDE THE SNAPSHOT. These
         * routines write the cells they read - $13D38 decrements its own
         * countdown - so arming once before `bases` was taken would have
         * left the second call reading what the first one left. Re-armed
         * per call, both sides are costed from the same bytes, which is
         * the only property this whole file rests on.
         *
         * THE VALUE IS A BRANCH SELECTOR, not a number to make pretty.
         * Cost here is decided by which arm each of the eight particles
         * takes, so a row arms the counter that puts a representative
         * mix of them on each path and says so in its own note. */
        let arm = [];
        try { if r.arm != () { arm = r.arm; } } catch { arm = []; }

        m.restore(base);
        for p in arm { m.write_bytes(0, p[0], [p[1]]); }
        let rom = cost(m, r.at, args);
        m.restore(base);
        for p in arm { m.write_bytes(0, p[0], [p[1]]); }
        let our = cost(m, shim, args);

        if rom < 0 || our < 0 {
            fails.push(r.name + ": a planted call did not reach the" +
                       " sentinel (rom " + rom + ", ours " + our + ")");
            continue;
        }

        // Hundredths, printed as a whole part and a padded fraction. The
        // first version was `"0." + ratio`, which read 281 against 205 as
        // 0.137x instead of 1.37x - every ratio over parity came out ten
        // times too small, and $1844A is over parity.
        let ratio = (our * 100) / rom;
        let whole = ratio / 100;
        let frac = ratio % 100;
        lines.push("  $" + r.name + ": ROM " + rom + " cycles, ours " +
                   our + " -- " + whole + "." +
                   (if frac < 10 { "0" } else { "" }) + frac +
                   "x   (planted, level word " + lvl + ")");
    }
}

for l in lines { print(l); }
print("cycles_planted: " + lines.len() + " routine(s), " +
      fails.len() + " findings, " + absent.len() +
      " row(s) whose routine is not substituted");
for f in fails { print("  " + f); }
if fails.len() != 0 {
    throw "cycles_planted: " + fails.len() + " findings";
}
