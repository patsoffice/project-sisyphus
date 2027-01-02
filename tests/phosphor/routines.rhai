// The substituted routines, and the facts a test needs about each.
//
// SHARED SOURCE, not generated: addresses come from the map but the
// per-routine facts - how many stack arguments, what to read before
// and after, whether D0 is an answer, when the routine first becomes
// reachable - cannot be derived from anything. They are knowledge.
//
// ONE TABLE, TWO CONSUMERS. ab_sub.rhai compares behaviour and
// ab_cycles.rhai measures cost, and both need the same list. Two
// copies would mean adding a routine in two places, which is the
// duplication tools/memmap.py exists to prevent one level down.
//
// FIELDS:
//   name     the ROM address in hex, which also names the shim:
//            rom3_<name lowercased>. The substituted address is
//            resolved from build/rom3.elf, never written here.
//   control  the ROM entry, an address of Atari's nothing derives.
//   port     the symbol the shim forwards to - the jsr or jmp target
//            in rom3_<name>, taken from the disassembly. ab_cycles.rhai
//            breaks there to split each call into the wrapper (entry to
//            port) and the body (port to return), so a row reports how
//            much of its gap is argument shuffling the ROM never does.
//            DISTINCT FROM `watch`, which REPLACES the entry: `watch`
//            is for a row whose shim is never reached because its
//            caller is substituted too, and such a row measures the
//            port already, so it pays no wrapper and carries no `port`.
//            Omitting it leaves a row measured exactly as before.
//   delivery a shim that does not RETURN through itself but tail-jumps
//            onward - $158AC into a BIOS slot. The body ends where the
//            port returns, so the onward call lands on the wrapper side
//            of the split and that row's wrapper is not a collapsible
//            cost. Reported as a caveat rather than silently believed.
//   warmup   when the routine first becomes reachable. PER ROUTINE,
//            because it varies by more than 4x: $1ABD4 runs
//            throughout attract and $26B66 not until frame 1321.
//   nargs    stack arguments, as longs after the return address. The
//            m68k C convention IS the ROM's for these.
//   inputs   cells read BEFORE the call, as [address, width].
//   before   regions read BEFORE the call at an ARGUMENT, as
//            [argument index, length] - `outputs` on the way in. A
//            routine that mutates a record it is handed needs it, or
//            the comparison cannot tell a wrong answer from the same
//            answer to a differently-phased input. Joins `reads`.
//   outputs  regions WRITTEN, as [argument index, length] - the base
//            is whatever that argument holds. An optional third element
//            is an OFFSET into it, for a routine that writes deep
//            inside a big record: without it the only way to witness
//            slot+$BC is to read all 192 bytes up to it and report
//            whatever else the record churns. `before` takes it too.
//   after    fixed addresses read AFTER the call, for a routine whose
//            effect is not at an address it was handed.
//   stackargs argument indices holding a pointer into the CALLER's
//            stack frame, masked out of the comparison. A ported
//            caller cannot reproduce Atari's frame layout - $18E6C
//            opens `link.w A6,-0xe` and a C frame has its own size -
//            so the address differs by a fixed amount while every
//            byte at it agrees. Same reasoning as `answer: false`,
//            and narrower, since it names the argument. PAIR IT WITH
//            a `before` or `outputs` spec on the same index, so the
//            bytes are compared where the pointer no longer is; the
//            value is still printed when a call fails.
//   answer   whether D0 carries a result. FALSE FOR A VOID ROUTINE:
//            our C and the ROM leave different scratch there when
//            nothing is returned, so comparing it would fail a
//            routine that is perfectly correct.

// THE MAP COMES IN AS AN ARGUMENT rather than being imported here: a
// nested import does not resolve from a module the way it does from the
// entry script, so the caller - which already imports the map for its
// own use - hands it over.
fn routines(AT, LEN) {
    [
    #{
        "name": "1ABD4",
        "control": 0x1ABD4,
        // A WATCH AGAIN, AND THE REASON HAS NOW FLIPPED THREE TIMES.
        // This field is not a style choice and not a weaker `port`: it
        // is a statement about WHICH SIDE OF THE PATCH RUNS, and the
        // answer changes whenever the only caller changes hands.
        //
        // The only call site is $1ABBE inside $1AA38. It watched
        // sis_1abd4 while that caller was substituted in the old ports,
        // became a `port` when the caller went back to Atari, and is a
        // watch once more now that $1AA38 is ours as sis_tclassify: the
        // call is an ordinary C call inside one translation unit, the
        // patched entry at $1ABD4 is never executed, and a `port` row
        // fails outright with "never reached rom3_1abd4".
        //
        // THAT FAILURE IS THE GATE WORKING. A row naming the wrong side
        // does not quietly measure less; it stops. Porting a caller
        // takes its callees' entries with it, and this row is where
        // that shows up.
        "watch": "sis_tsearch",
        "nargs": 1,
        "inputs": [[AT.sis_tsearch_bounds, 4],
                   [AT.sis_tsearch_bounds + 4, 4]],
        "outputs": [],
        "after": [],
        "answer": true
    },
    #{
        "name": "2BC5C",
        "control": 0x2BC5C,
        // THE ANSWER IS THE WHOLE ROW. The routine's visible effects are
        // all inside the slapstic PAL, which ab_sub cannot see: an
        // `inputs` window on $080000 compares the value the window reads
        // back, which is $FFFF on both legs whatever either did. What is
        // comparable is the flag word coming in and the bank word going
        // out, over attract's own calls rather than planted ones, and
        // the word varies: 31 distinct flag values in 200 calls, every
        // arm both taken and skipped.
        //
        // The access SEQUENCE is pinned in diff_2bc5c's J5 with a
        // read-watch, which is the only thing that can see it.
        //
        // RETIRED, AND PERMANENTLY. $2BC5C has exactly ONE caller in the
        // cartridge - $1AD54, at $1B11A - and that routine is now
        // sis_strip_paint, which calls this port directly. So the ROM
        // entry at $2BC5C is not reached by anything, ever, and the shim
        // reports zero calls rather than a smaller number. That is the
        // gate working: a row naming a side nothing executes stops
        // instead of quietly measuring less.
        //
        // WHAT CARRIES IT: diff_2bc5c, whose J5 read-watch pins the
        // access sequence and which is the only check that could ever
        // see inside the slapstic PAL anyway. The 200 attract calls this
        // row compared were the flag word in and the bank word out, and
        // diff_1ad54 now pins that same flag word, assembled from the
        // strip record, on both images.
        "port": "sis_bank_select",
        // Neither entry is executed, so ab_cycles skips this too, where
        // a drift-retired row would still be costed.
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": [],
        "answer": true
    },
    #{
        "name": "2FFB8",
        "control": 0x2FFB8,
        // WATCHED AND NOT A SHIM. All four callers - $1344C, $16EC6,
        // $16F6C and $1A444 - are ports, so nothing enters rom3_2ffb8
        // and a `port` row would report zero calls. Our symbol is what
        // gets entered; Atari's entry still is, on the stock leg, by
        // Atari's own callers, which is what lets the two pair.
        //
        // NO ANSWER COMPARED, and the reason is why this one is
        // assembly. $2FFD0 writes D0's LOW half and leaves the high
        // half as the caller's own leftover, so the long in D0 is a
        // function of who called - and on the two legs that is a
        // different caller. The low half does match, instruction for
        // instruction, but ab_sub compares the register and not the
        // word. The access sequence is what this routine is for, and
        // diff_2ff28's J5 is what pins it.
        "watch": "sis_bank_read",
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": [],
        "answer": false
    },
    #{
        "name": "2FF28",
        "control": 0x2FF28,
        // $16EC6 is the one caller and it is a port, so this is watched
        // and not a shim.
        //
        // NO ANSWER COMPARED. $2FF2A loads the argument into D0 and the
        // routine never touches it again, so Atari's leaves it there;
        // ours is void, because nothing on either side reads it. What
        // the row pins is the ARGUMENT, through nargs, and what the
        // routine DOES is its two accesses, which diff_2ff28's J5
        // watches.
        "watch": "sis_bank_write",
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": [],
        "answer": false
    },
    #{
        "name": "2FF40",
        "control": 0x2FF40,
        // THE ROW THAT CAME BACK. It stood here, was removed when the
        // routine was called unportable, and the note that replaced it
        // said as much: "it cannot be ported at all". It is ported now,
        // as sis_bank_write_at over the proven fragments in
        // src/slapswitch.S, so the row returns with it.
        //
        // WATCHED, LIKE ITS TWO NEIGHBORS, because both callers are
        // ports and nothing enters a shim. Same shape as $2FF28 and for
        // the same reasons: the argument is what nargs pins, no answer
        // exists on our side to compare, and what the routine DOES is
        // its two accesses. Those are diff_2ff28's J5, which had to
        // start watching READS of the select address as well as writes
        // - our fragments end in a compare where Atari's ends in a
        // move, and the chip decodes the address, not the direction.
        "watch": "sis_bank_write_at",
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": [],
        "answer": false
    },
    #{
        "name": "13D38",
        "control": 0x13D38,
        // ONLY WHILE THE DISPATCHER HOLDS MODE $0A, which nothing in
        // attract enters: the marble has to be eaten by a drive record
        // first. oracle_effects arms that mode and the class byte to
        // reach it at all, and its row says why the window stops short
        // of the tick that answers 1.
        //
        // THREE THINGS COVER IT. diff_13d38 has five vectors over the
        // three path zones, both flavor arms and the answer;
        // oracle_effects compares 24 probes against Atari's own image;
        // and cycles_planted costs it at 0.80x. The differential is the
        // one that checks the offset table's alignment across a skipped
        // particle, which is this routine's own trap.
        "port": "sis_trail_step",
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "28D02",
        "control": 0x28D02,
        // NOT ENTERED UNLESS THE SERVICE SWITCH IS HELD. Both call
        // sites are inside sis_service_poll, which is ported, so our C
        // reaches the port directly and the shim is dead; and the arm
        // that calls it at all only runs while the switch is down,
        // which nothing in attract does.
        //
        // diff_28d02 IS THE COVERAGE, 23 vectors over both directions,
        // the eight-row scroll granularity, the independent wraps and
        // the fifth word of a row it must not touch.
        "port": "sis_seam_stash",
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "176D2",
        "control": 0x176D2,
        // DEAD IN ATTRACT, and for a reason the map records rather than
        // one measured here: sis_acidrec at $401482 is all zeros at
        // frames 400 and 3000, so no marble is ever in the state that
        // reaches this. It needs a movie that gets to level 4.
        //
        // diff_176d2 IS THE COVERAGE, planting the entry over six
        // staged pools: the -1 record, the stride at a non-zero index,
        // a dirty fraction on an already-centered marble, and a
        // negative extent for the arithmetic halving.
        "port": "sis_acid_pull",
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "1A41E",
        "control": 0x1A41E,
        // NO CALL IN ATTRACT. $1A27A is inside $1A236, whose own note
        // in src/setup.c records a breakpoint at that entry over 4000
        // frames of the stock set that never fired, and $1A2A0 is
        // inside $1A286, which is not ported and is not entered
        // either. The shim is still reachable in principle through
        // that second site, which is why this row is here at all
        // rather than deleted.
        //
        // diff_1a41e IS THE COVERAGE, planting the entry and checking
        // all 192 scattered words plus the 32-word tail against staged
        // destinations; cycles_planted carries the cost at 1.00x.
        "port": "sis_palette_scatter",
        "unreachable": true,
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "1ACE0",
        "control": 0x1ACE0,
        // THE BIOS IS THE ONLY CALLER, and it arrives through the
        // $4EF9 at $10054 rather than through any call in the
        // cartridge: $1ACE0 appears as a longword exactly once in
        // the whole program, at $10056, behind that JMP. The BIOS
        // reaches it at frame 27, during its power-on self test.
        //
        // TOO EARLY FOR THIS GATE, which is why `unreachable` is
        // here and is not a guess: without it ab_sub stops with
        // "the control never reached $1ace0". Frame 27 is before
        // its window opens, and the BIOS never calls the hook
        // again, so the one call in a run is one the gate cannot
        // see. That is a window problem, not a dead entry.
        //
        // NO OUTPUTS TO COMPARE EITHER. It writes only the watchdog
        // and answers in D0. diff_1ace0 IS THE COVERAGE: its J2
        // runs both images and compares the two verdicts, and its
        // J0 pins the bank numbering on each.
        "port": "sis_board_selftest",
        "unreachable": true,
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "19FF4",
        "control": 0x19FF4,
        // THE BIOS IS THE ONLY CALLER, through slot $10036 and behind
        // the same `cmpi.w #$4EF9` guard as the two hooks below and
        // above. Nothing in the cartridge calls it.
        //
        // AND IT NEVER RETURNS inside any window this gate can open:
        // the loop leaves only when bit 0 of sis_inport goes clear,
        // and on a board nobody is pressing, that bit is set. So
        // `unreachable` here is two reasons at once, the operator
        // menu and the spin, either of which would be enough.
        //
        // THE SCREEN IS THE MOTION OBJECT OBSCURING TEST: $22A3E
        // reads 'MOTION  OBJECT' and chains to $22A4A, 'OBSCURING
        // TEST'. Two steerable sprites pass over five fixed bars.
        //
        // diff_19ff4 IS THE COVERAGE. It plants the entry on both
        // images and compares all 28 motion-object words, the two
        // cells behind the BIOS pointer table, and the sequence
        // stream's self-reference terminator.
        "port": "sis_obscure_screen",
        "unreachable": true,
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "1A286",
        "control": 0x1A286,
        // THE BIOS IS THE ONLY CALLER and it arrives through slot
        // $1003C, guarded by `cmpi.w #$4EF9` on the slot exactly as
        // the self-test hook at $10054 is guarded. Nothing in the
        // cartridge calls it: $1A286 appears as a longword once in
        // the program, at $1003E, behind that JMP.
        //
        // AND THE OPERATOR MENU IS WHERE THE BIOS GOES FOR IT, not
        // the attract loop, so no window this gate can open reaches
        // it. `unreachable` is what that costs, the same as $1ACE0
        // above and for the same kind of reason.
        //
        // THE SCREEN IS THE COLOR PALETTE TEST: $238F0 reads "COLOR
        // PALETTE TEST" and $23904 "Press PLAYER 1 START". It holds
        // on bit 0 of sis_inport at both ends, so even reached it
        // would never return inside a window.
        //
        // diff_1a286 IS THE COVERAGE. It plants the entry on both
        // images and compares all 36 motion-object words, the two
        // cells behind the BIOS pointer table, and the sequence
        // stream's self-reference terminator.
        "port": "sis_paltest_screen",
        "unreachable": true,
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "16E8E",
        "control": 0x16E8E,
        // NO CALL IN ATTRACT, and unlike $2648C below that is not
        // because our C swallowed it: two of the three call sites,
        // $16C8A and $16DD0, are both inside $16A20, which is still
        // Atari's and still on the frontier, so the shim would be
        // entered if that routine ran. It does not. The third, $10E9C,
        // is inside the round driver, which nothing enters. ab_cycles
        // said "asked for but not reported", which is what a routine
        // with no call looks like rather than a result.
        //
        // COSTED BY A PLANT INSTEAD. cycles_planted carries a $16E8E
        // row with round.c's own argument of 4, reading 0.87x; that is
        // where the inner loop's addressing mode is held, and
        // diff_16e8e is what checks the words.
        "port": "sis_alpha_clear_rows",
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "2648C",
        "control": 0x2648C,
        // NO CALL TO PAIR, EVER. The one `jsr` at $29E94 wants both
        // marbles standing on the goal, which is one call per
        // two-player race: attract never gets there and neither does a
        // movie. The row is here so the routine is on the table and
        // ab_cycles skips it rather than costing a window with no call
        // in it.
        //
        // WHAT COVERS IT IS A PLANT. diff_collide_leaves stages the
        // three save longs and plants the entry, which is the only way
        // to reach a routine the game will not call; see
        // src/heightfield.c for why that is coverage and not a gap.
        "port": "sis_restore_point",
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": []
    },
    #{
        "name": "1A9CC",
        "control": 0x1A9CC,
        // IT WOKE UP STALE like the two above it, naming the port that
        // left with the others. The window is the strong part and it
        // stands: 54 bytes at the destination argument, which is every
        // byte the routine writes.
        //
        // WATCHED AND NOT A SHIM, since $1A444 was substituted: the
        // terrain build is the only caller and it calls this port by
        // name, so nothing enters rom3_1a9cc and the row reported the
        // shim as never reached. The port's own entry is what the
        // calls arrive at now.
        "watch": "sis_paint_row",
        "nargs": 2,
        "inputs": [],
        // Five rounds of ten bytes and one of four, at `dst`.
        "outputs": [[0, 54]],
        "after": [],
        "answer": false
    },
    #{
        // The queue push. Its whole effect is in sis_dispq - the
        // cursor long it advances and the byte it leaves behind - at a
        // FIXED address rather than one it was handed, so neither
        // `inputs` (read before the call) nor `outputs` (based on an
        // argument) can see it. That is what `after` is for.
        // UNREACHABLE NOW, AND $1365C IS WHY. Two call sites reach this
        // entry and both are inside substituted routines: $13334 and
        // $1365C. Our $1365C calls sis_palette_push directly rather
        // than through rom3_26b66, so no call enters the shim at any
        // frame. Measured, not assumed: the control leg reaches the
        // entry twice at frame 1400 and the substituted leg zero times.
        //
        // NOT `abtest: false`, which would say the two machines are at
        // different times. There is no call to compare at any time.
        // What still has teeth is oracle_effects, which plants the call
        // rather than waiting for one, and tests/test_palette.c.
        "unreachable": true,
        "name": "26B66",
        "control": 0x26B66,
        // sis_palette_push since the rewrite. The names before it were
        // sis_qpush and then sis_26b66, both in old-ports/.
        "port": "sis_palette_push",
        "nargs": 1,
        "inputs": [[AT.sis_dispq, 4]],
        "outputs": [],
        /* the cursor long, then the four bytes it fills */
        "after": [[AT.sis_dispq, 4], [AT.sis_dispq + 4, 4]],
        // Not reached in attract: the first call is at frame 1321.
        "warmup": 1280,
        "answer": false
    },
    /* $158AC HAD A ROW AND IT IS RETIRED BY ITS OWN NOTE, which is a
     * different reason from the two at the foot of this file: nothing
     * about the pairing changed, the row simply never had teeth and
     * said so. Its comment read "Removing the BIOS call from the shim
     * and returning 1 instead STILL PASSES - the BIOS leaves 1 in D0
     * too, so D0 is not a witness", and with the port's only other
     * effect being a write to $FE0000, which ab_sub does not read, an
     * answer that cannot distinguish delivery from no delivery was the
     * whole of the comparison.
     *
     * IT WAS DORMANT AND WOKE UP STALE. The row named `sis_sound`, the
     * old port, and skipped for want of a rom3_158ac while the routine
     * sat in old-ports/; rewriting the routine put that shim back and
     * check-cycles failed on "no symbol sis_sound in build/rom3.elf"
     * rather than on anything about the port.
     *
     * WHAT COVERS IT NOW, with teeth that were run: oracle_effects has
     * a row that names $FE0000 into the comparison with `also` and
     * fails all twelve probes when the cue is bumped by one, which is
     * exactly the witness this row lacked. cycles_planted costs the
     * enabled arm, and tests/test_sndcue.c's group E holds the
     * suppressed arm, which no board window can supply because a
     * suppressed cue writes nothing. */
    /* $121A6 HAD A ROW HERE AND IT IS RETIRED, for the reason the
     * $158AC note above gives and by the same reading. A clear to zero
     * over memory that is ALREADY ZERO is unobservable whatever window
     * is declared, and color RAM is zero by the time the game calls
     * this: the row's own comment said clearing one long short still
     * passed, tested rather than assumed, and then sent the extent to a
     * HOST test that left with the ports. It also named `sis_palclear`,
     * so when the rewrite put a rom3_121a6 back the row woke and failed
     * on the missing symbol rather than on anything about the clear.
     *
     * THE THIRD `after` ENTRY COULD NOT FAIL EITHER. It read the long
     * just past the region as a neighbor, and $B00800 is not backed
     * memory on this board - phosphor refuses a write there - so both
     * legs read the same nothing however far the clear ran.
     *
     * WHAT COVERS IT NOW: diff_121a6.rhai stages a distinct value in
     * every one of the 512 longs before calling, which is the staging
     * no ab row can do, and catches six of seven mutations including
     * the base, the step, the element width and the count in both
     * short directions. cycles_planted costs it at 1.18x and names the
     * one instruction the gap is. */
    #{
        // THE PAINTER. This entry WAS an experiment rather than a
        // regression guard: the port carried a reported bug whose
        // investigation never had a trustworthy source of inputs, and
        // the rule written here was that agreement would say the port
        // is right and the bug was in the data we fed it, while
        // disagreement would say the bug is in the painter and where it
        // first appears. IT HAS AGREED, on 60 calls, so this is an
        // ordinary regression guard now. src/rom3.c's note carries what
        // the report rested on and what was never recorded about it.
        //
        // The witness is the cell block it paints into. THE ADDRESSES
        // MATTER: the block starts at $400A9C but the attract path's
        // runs land from about $400E2C to $40169C, and sampling the
        // first sixteen longs compared ZEROS TO ZEROS and passed -
        // found by dumping the block in the emulator rather than by
        // the test, which is the third vacuous window today. These are
        // longs confirmed non-zero after a real call, spread across the
        // live region, plus two just outside it to catch a run that
        // paints where the ROM does not.
        // $1101E, the master state machine.
        //
        // WATCHED, NOT ENTERED, from its first day. src/attract.c is
        // $117B2's port and it is the ONLY caller in the cartridge, so
        // the patched entry at $1101E is reached by nothing: that call
        // site is ours and now reads sis_game_step directly. A `port`
        // row would fail outright with "never reached rom3_1101e".
        //
        // AND RETIRED BEFORE IT EVER RAN GREEN IN ANGER, because the
        // window is vacuous and measuring it said so. The cells a
        // dispatcher owns are its state words, and over the 60 calls
        // from frame 370 attract holds EVERY ONE OF THEM CONSTANT:
        // sis_master is 1 for all 60, sis_attract_page is 0 for all 60,
        // and sis_chasetimer is 0 for all 60. So the arm runs its
        // shortest path every time - neither sound window arms, the
        // countdown never starts, and what is left is the coin line and
        // the drive.
        //
        // TEETH SAID IT FIRST. Moving the page wrap from 2 to 3 passes,
        // and dropping the master-word test from the drive gate passes,
        // because a page that is always 0 never reaches the wrap and a
        // state that is always 1 makes the test a tautology. Two
        // mutations through the middle of the arm, both invisible: that
        // is the definition in AGENTS.md and not a near miss.
        //
        // WHAT CARRIES IT: diff_1101e, 312 vectors over both images,
        // which drives all seven arms by stepping over every callee and
        // catches five of five observable mutations; oracle_effects'
        // own $1101E row, 40 probes with the callees running for real;
        // and tests/test_gamestate.c, whose fourteen groups reach the
        // two arms attract never enters at all.
        "name": "1101E",
        "control": 0x1101E,
        "watch": "sis_game_step",
        "port": "sis_game_step",
        // NOT `unreachable`, which would say nothing enters the symbol:
        // sis_game_step runs every other frame. The two machines are not
        // at different times either, which is what `abtest: false`
        // usually means here - they are at the same place with the same
        // constants, and that is the problem.
        "abtest": false,
        "nargs": 0,
        "inputs": [[AT.sis_master, 2], [AT.sis_attract_page, 2],
                   [AT.sis_chasetimer, 2]],
        "outputs": [],
        "after": [[AT.sis_master, 2], [AT.sis_attract_page, 2],
                  [AT.sis_chasetimer, 2], [AT.sis_level, 2]],
        // FIRST FIRE IS FRAME 378, AND IT RUNS EVERY OTHER FRAME after
        // that - 378, 379, 381, 383, 385, 387 on the stock image, with
        // ours four frames ahead at 374. Sixty calls therefore span
        // about 120 frames, which is what this row compares.
        //
        // THE FIRST READING OF THIS SAID "ONCE IN A THOUSAND FRAMES" and
        // was a broken probe, not a fact: stepping past the entry by
        // poking the PC forward two bytes skips an instruction, after
        // which the machine makes no progress and no second hit is ever
        // found. Running to the return address instead gives the real
        // cadence. A probe that advances the PC by hand is reporting on
        // itself.
        "warmup": 370,
        // THE ARM SPANS A FRAME AND THE DEFAULT WINDOW DOES NOT FIT.
        // State 1 reaches $10FCE, which spins on the vblank tick, so the
        // call takes most of a frame and the 60-frame return window is
        // not the issue - the CEILING is. See $16EC6's row for what an
        // empty window does to a comparison.
        "ceiling": 400000,
        "answer": false
    },
    #{
        // RETIRED: ITS ONLY CALLER IS SUBSTITUTED. $1A444 is the one
        // routine that calls $1AD54, at $1A53A, and it is
        // sis_terrain_build in src/display_tiles.c; with the port
        // calling sis_strip_paint directly the ROM never reaches $1AD54
        // at all, so rom3_1ad54 reports zero calls however it is built.
        //
        // AND THE WATCH FALLBACK IS GONE, which is what makes this
        // terminal rather than a `watch:` edit like $1ABD4's above. The
        // body is ALWAYS_INLINE into both copies of the paint nest, for
        // the 0.78x src/display_tiles.c records, so there is no symbol
        // for the cell walk to break at either.
        //
        // WHAT CARRIES IT: diff_1ad54's 248 vectors on both images,
        // which compare the WHOLE 528-group band buffer rather than the
        // eight offsets this row watched; tests/test_strip.c for the
        // nine quadrant cases read one at a time; and the
        // cycles_planted row, which costs level 1's real first strip.
        "name": "1AD54",
        "control": 0x1AD54,
        "port": "sis_strip_paint",
        "unreachable": true,
        "nargs": 5,
        "inputs": [],
        "outputs": [],
        /* Offsets INTO the cell block, which is what they are: the
           live region of the attract path's runs, plus +0 and +$FF0
           just outside it to catch a run that paints where the ROM
           does not.

           A PAINTER ROW REACHING THROUGH A RECORD NAME, which looks
           wrong and is not. The base used to be the sis_cells cell,
           read here the way every other base is; the map
           retired that cell and sis_driverec carries the same $400A9C,
           because $400A9C-$401C27 has two tenants in time - the
           painter fills it as a flat cell buffer during a level build
           and zeroes it at $1A658, and only then do the records live
           there. See the sis_driverec note in tools/memmap.py.

           WHEN THE NAME WENT, THESE 61 REFERENCES DID NOT, and nothing
           caught it: rhai answers a missing key with (), so every one
           of them became `() + offset` and threw at run time. That
           killed 59 of the 60 ab_sub rows and the same 59 ab_cycles
           rows, which is a gate reporting nothing rather than a gate
           passing - but only visible to somebody who ran it with -k,
           since make stops at the first row and the first row is one
           of the dead ones. */
        "after": [[AT.sis_driverec + 0x394, 4], [AT.sis_driverec + 0x440, 4],
                  [AT.sis_driverec + 0x4F0, 4], [AT.sis_driverec + 0x5A0, 4],
                  [AT.sis_driverec + 0x700, 4], [AT.sis_driverec + 0x7A0, 4],
                  [AT.sis_driverec + 0x860, 4], [AT.sis_driverec + 0x900, 4],
                  [AT.sis_driverec + 0x9C0, 4], [AT.sis_driverec + 0xA70, 4],
                  [AT.sis_driverec + 0xB20, 4], [AT.sis_driverec + 0xBD0, 4],
                  [AT.sis_driverec, 4], [AT.sis_driverec + 0xFF0, 4]],
        "answer": false
    },
    #{
        // $26B88, THE CONSUMER OF $26B66. The queue the push fills is
        // this routine's byte stack - the same cursor long at
        // sis_dispq, the same four bytes above it - so the pair is now
        // ours on both ends.
        //
        // The cursor is BOTH input and witness: read before the call it
        // says how many bytes there were to drain, and read after it
        // must be back at the floor. A call with an empty stack is a
        // no-op that agrees trivially, which is this routine's vacuous
        // case, so the cursor being non-zero in the record is what says
        // the comparison did any work at all.
        //
        // The written cells are not an argument and not fixed either:
        // the routine stores through POINTERS held in sis_dsttab, and
        // every one of its 67 entries points into color RAM between
        // $B002C2 and $B004FE. So the witnesses are the destinations
        // themselves, named off sis_palette because that is the cell
        // they live in, as WORDS because the store is a word. The last
        // one is outside the destination set, to catch a drain that
        // writes where the ROM does not.
        // WATCHED RATHER THAN PATCH-ENTERED, because $28788 is
        // substituted and it held this routine's only live call
        // site: the operand now points at our own code and the
        // entry patch is never taken, so a "port" row here reports
        // that the set never reached the shim. The window and the
        // comparison are unchanged; only the breakpoint moves, from
        // the ROM entry to the symbol.
        "name": "26B88",
        "control": 0x26B88,
        "watch": "sis_palette_drain",
        "nargs": 0,
        /* the cursor, then the four stack bytes it pops */
        "inputs": [[AT.sis_dispq, 4], [AT.sis_dispq + 4, 4]],
        "outputs": [],
        "after": [[AT.sis_dispq, 4],
                  [AT.sis_palette + 0x2C2, 2], [AT.sis_palette + 0x2C4, 2],
                  [AT.sis_palette + 0x2C6, 2], [AT.sis_palette + 0x2C8, 2],
                  [AT.sis_palette + 0x40C, 2], [AT.sis_palette + 0x42E, 2],
                  [AT.sis_palette + 0x430, 2], [AT.sis_palette + 0x476, 2],
                  [AT.sis_palette + 0x4A0, 2], [AT.sis_palette + 0x4B8, 2],
                  [AT.sis_palette + 0x4FE, 2], [AT.sis_palette + 0x600, 2]],
        // FIRST FIRE IS NOT FIRST WORK. The census puts this routine's
        // first call at frame 245, and at that frame it drains an EMPTY
        // stack: nothing pushes until $26B66's own first call at frame
        // 1321, so every call before that is a no-op that agrees
        // trivially. Corrupting every word this routine stores STILL
        // PASSED 60 calls at warmup 240 - tested, not assumed. So the
        // warmup is the push's, not the drain's.
        "warmup": 1280,
        // PAIRED BY STATE, not by index, and the reason is $26B66: our
        // push costs 2.23x the ROM's, so the two runs sit at the same
        // frame and not the same cycle, and a push lands on a different
        // side of this drain's calls. Index pairing failed 7 of 60 with
        // the port unmodified, every one of them disagreeing about what
        // was ON the stack rather than about the drain. See ab_sub.rhai.
        "pairing": "state",
        "answer": false
    },
    #{
        // $1AA38, THE FIRST ONE THAT CALLS ANOTHER OF OURS. Its single
        // callee is $1ABD4, already substituted and agreeing with the
        // ROM on every call recorded, so a disagreement here is this
        // routine's. That is the only reason to compare a caller at
        // all: with an unproven callee the failure cannot be placed.
        //
        // THE WITNESS IS THE GROUP ARRAY ITSELF, which arrives as the
        // third argument - so `outputs`, not `after`, and the base is
        // whatever that argument holds. 22 groups of four words: the
        // routine reads all four and writes ONE, the first, and the
        // value it writes is $1ABD4's answer. Comparing all 176 bytes
        // rather than the 22 written words is deliberate: it also
        // catches a write where the ROM leaves the input alone.
        // AND `before` AS WELL AS `outputs`, because the routine writes
        // OVER its own input: without the incoming window a wrong answer
        // and the right answer to a differently-phased row look the
        // same. The first two rows of the attract level are all zeros
        // and classify to index 0, so a window that could not see the
        // input would be agreeing about nothing for those calls.
        "name": "1AA38",
        "control": 0x1AA38,
        // OUR HEADERS MAP ONTO ATARI'S. Since the terrain was
        // carried this leg reads sis_lN_header where the control
        // reads $2BEE2; everything else about the call already
        // agreed. Mapped rather than masked, so taking the wrong
        // entry still differs.
        "levelptr": true,
        // WATCHED AND NOT A SHIM, for the reason $1A9CC's row gives:
        // $1A444 is substituted and calls this port by name, so no
        // call reaches rom3_1aa38.
        "watch": "sis_tclassify",
        "nargs": 3,
        /* The key table, which the ROM reads two loads deep: this is
           the outer pointer at $400474. The search bounds are the
           callee's, and they are here because a difference in them
           moves every answer this row compares. */
        "inputs": [[AT.sis_lvlrec, 4], [AT.sis_tsearch_bounds, 8]],
        "before": [[2, 176]],
        "outputs": [[2, 176]],
        "after": [],
        // First fire is frame 316, from the census.
        "warmup": 300,
        "answer": false
    },
    #{
        // $18FD0 expands the level header's run-length stream into the
        // reference words. Zero arguments, both cells instruction
        // literals, so the shim is a bare call and the witness has to
        // be fixed addresses.
        //
        // THE EXTENT IS KNOWN FOR THIS LEVEL, which is why the window
        // is what it is: the stream the attract level carries sums to
        // 160 words, read off the stream itself at the entry rather
        // than inferred from what the routine left behind. So these
        // sample across all 320 bytes, and the last one is the long
        // just past them, to catch an expansion that runs long.
        //
        // The input is two loads deep and only the outer long is a
        // fixed address, so `inputs` can see the pointer but not the
        // stream. Agreement on 320 bytes of output with the same
        // pointer is the real comparison.
        "name": "18FD0",
        "control": 0x18FD0,
        // OUR HEADERS MAP ONTO ATARI'S. Since the terrain was
        // carried this leg reads sis_lN_header where the control
        // reads $2BEE2; everything else about the call already
        // agreed. Mapped rather than masked, so taking the wrong
        // entry still differs.
        "levelptr": true,
        /* AND IT WENT STALE A SECOND TIME, when $16EC6 was
           substituted: our sis_level_enter calls sis_refs_expand
           directly, so nothing enters rom3_18fd0 any more and both
           gates reported this routine as never reached. The watch is
           the port symbol for the same reason the $28C7E row's is. */
        "watch": "sis_refs_expand",
        // IT WOKE UP STALE, as $121A6's did and as the $158AC note
        // records: the row named `sis_18fd0` from the port that left
        // with the others, so rewriting the routine put a rom3_18fd0
        // back and check-cycles failed on the missing symbol rather
        // than on anything about the expansion. The windows below are
        // the dormant row's own and they stand: unlike a clear, an
        // expansion writes VARYING words, so the 320 bytes are a real
        // comparison and the long past them a real bound.
        "port": "sis_refs_expand",
        "nargs": 0,
        "inputs": [[AT.sis_lvlrec, 4]],
        "outputs": [],
        "after": [[AT.sis_refs, 4],
                  [AT.sis_refs + 0x20, 4], [AT.sis_refs + 0x40, 4],
                  [AT.sis_refs + 0x60, 4], [AT.sis_refs + 0x80, 4],
                  [AT.sis_refs + 0xA0, 4], [AT.sis_refs + 0xC0, 4],
                  [AT.sis_refs + 0xE0, 4], [AT.sis_refs + 0x100, 4],
                  [AT.sis_refs + 0x120, 4],
                  [AT.sis_refs + LEN.sis_refs - 4, 4],
                  [AT.sis_refs + LEN.sis_refs, 4]],
        // First fire is frame 311, from the census.
        "warmup": 300,
        "answer": false
    },
    #{
        "name": "11AD8",
        "control": 0x11AD8,
        // WATCHED FOR check-cycles, which is the only gate that still
        // reads this row: $1464A is the caller the warmup below catches,
        // it is substituted, and our C calls this port by name, so
        // rom3_11ad8 is entered by nothing and the cycle gate reported
        // "not reached" rather than a ratio. ab_sub is retired here for
        // a different reason, spelled out below.
        "watch": "sis_scores_default",
        "port": "sis_scores_default",
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        // RETIRED FROM ab_sub FOR WANT OF A WITNESS, which is not the
        // drift the other `abtest: false` rows carry. THE TABLE IS NOT
        // AT A FIXED ADDRESS: $428E reads a pointer from $401FFC and
        // works $1E past it, so no window can name the fifty bytes the
        // call rewrites, and every address this row could name is one
        // the routine never touches.
        //
        // A ROW WITH SUCH A WINDOW PASSES WITH THE BODY DELETED, which
        // is how this entry was found out. It first carried a window on
        // $401FFC and a comment claiming the read comparison reached
        // what the differential could not; `while (0)` in place of the
        // loop, a stride of 4, and a rank hardcoded to 0 ALL PASSED it.
        // The window was vacuous and the claim was wrong.
        //
        // diff_11ad8.rhai is the oracle instead: it boots, follows the
        // pointer, and checks all fifty bytes against a recomputed
        // packing of sis_defscores. ab_cycles still costs the routine,
        // which is what this row is kept for.
        "after": [],
        "abtest": false,
        // First fire is frame 307, found with a breakpoint.
        "warmup": 300,
        "answer": false
    },
    #{
        "name": "28C7E",
        "control": 0x28C7E,
        "port": "sis_alpha_clear",
        // IT WATCHES THE PORT AND NOT THE SHIM, because $11428 is now
        // substituted too. The frame 309 call came in through it, and
        // our sis_screen_blank calls sis_alpha_clear DIRECTLY: the
        // patched entry at $28C7E is never reached from there, so a
        // row watching rom3_28c7e reported "never reached the
        // substituted set" the moment $11428 landed. Watching the
        // port symbol pairs the same call on both legs again, our
        // caller's direct call against Atari's jsr.
        "watch": "sis_alpha_clear",
        // ONE LONG, AND THE GAME ONLY EVER PASSES ZERO: all five call
        // sites are a `clr.l -(SP)` and the `jsr`. So this row pairs
        // calls that are identical to each other, and what it checks
        // is not the shift at $28C84 but the 1920 BIOS calls that come
        // out of it. diff_28c7e.rhai plants the other rows.
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        // Three samples of the cleared range and the two cells past
        // its end, which is the bound a sweep this long can get wrong.
        "after": [[AT.sis_alpharam, 4],
                  [AT.sis_alpharam + 0x780, 4],
                  [AT.sis_alpharam + 0xEFC, 4],
                  [AT.sis_alpharam + 0xF00, 4]],
        // First fire is frame 309, found with a breakpoint rather than
        // from the census: 230 put the window ahead of it and the row
        // reported nought calls at frame 290.
        "warmup": 300,
        "answer": false
    },
    #{
        "name": "28580",
        "control": 0x28580,
        // THE BODY IS BYTE-IDENTICAL TO ATARI'S: a `jsr $14E` and four
        // `move.l #imm,(abs).l`, which is why this row is here at all.
        // The differential already proves the four pairings and the
        // BIOS call, with teeth on all six mutations, so what is left
        // to learn is the SHIM, and the answer surprised the comment
        // that stood here: 0.99x, because THE ROUTINE IS NOT 44 CYCLES.
        // It measures 102,475, nearly all of it inside $14E, which
        // zeroes 3,840 words of alpha RAM before the four stores run.
        // An extra `jsr` and `rts` against that is a rounding error.
        //
        // AND THE SHIM IS NOW UNREACHED, which collapsed this row when
        // $1464A was substituted: warmup 230 catches the call at frame
        // 245, and that call is the cold boot's, so once sis_boot_init
        // existed the port was entered by name and rom3_28580 by
        // nothing. The ratio above was measured before that and stands
        // as a record of the shim; what this row compares now is the
        // port's own entry on both legs.
        "watch": "sis_text_init",
        "port": "sis_text_init",
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        // The four descriptors' text pointers, which are what the
        // routine writes and nothing else is. A wrong pairing writes a
        // different constant here, so the window is not vacuous for
        // all that the values never vary between calls.
        "after": [[AT.sis_printdesc + 2, 4], [AT.sis_textdesc + 2, 4],
                  [AT.sis_coindesc + 2, 4], [AT.sis_blitdesc + 2, 4]],
        // First fire is frame 245, from the census.
        "warmup": 230,
        "answer": false
    },
    #{
        // $28C38, the three-level countdown, and the easiest entry in
        // this table to justify: one stack argument, no context, and a
        // real answer in D0.
        //
        // BOTH WITNESSES MOVE EVERY CALL, which is what makes it a
        // strong subject rather than a cheap one. The routine mutates
        // the record it is handed - +4 counts six steps, +2 counts ten,
        // +0 is the word those two drive - so `outputs` sees fresh
        // bytes on every call instead of the same ones; and D0 carries
        // 2 when the word moved and 3 when it hit -1. A clearing or
        // idempotent routine can agree while doing nothing, and this
        // one cannot.
        //
        // Six bytes covers all three fields: the word at +0, then the
        // byte stages at +2 and +4, plus the byte past them.
        //
        // FIRST FIRE IS FRAME 245 AND THE WARMUP IS 370, because $FF at
        // +4 disables the countdown and that is what both records hold
        // until frame 378, when $400082's word starts at $3C and ticks
        // down a second at a time. At warmup 240 every call returned 0
        // and touched nothing: breaking the reload from 5 to 4 passed
        // 60 calls. Measured by reading the record at the entry, not
        // guessed. The other record, $40039E, stays disabled, so about
        // half the recorded calls are still no-ops and the live half is
        // what has teeth.
        // AND IT IS PHASE-SENSITIVE, which is what `before` and state
        // pairing are here for. The routine counts down IN PLACE, so
        // its answer is a function of the phase it was handed; the two
        // runs cross frame 378 at different cycles and sit one tick
        // apart for the rest of the run. Compared by index that reads
        // as 23 of 60 calls differing with the port correct - ours
        // showing $4 where the control shows $3, then $3 against $2,
        // all the way down. Pairing on the record's incoming state
        // lines the phases up and compares like with like.
        //
        // WHAT SIXTY CALLS CANNOT REACH, measured by breaking the port
        // four ways and watching which rows failed. The sixths reload
        // and the stop sentinel are caught here, on calls 26 and 0.
        // The TENTHS RELOAD IS NOT: sixty calls hold exactly one
        // tenths carry, and a wrong reload only shows on the carry
        // AFTER it, which is sixty calls further on. Nor is the
        // EXPIRING TICK: the live record's word starts at $3C, so -1
        // is an hour of calls away and `answer: true` never sees a 3.
        // Changing 3 to 1 passes this row.
        //
        // SO THIS ROW IS NOT THE WHOLE GATE AND MUST NOT BE READ AS
        // ONE. diff_28c38 fails on both of those and on the sign of
        // the expiry test, and test_countdown's sixty-call runs are
        // what pin the stages multiplying to sixty. A longer warmup
        // would not fix it either: the second tenths carry is reached,
        // but expiry needs the word at 0 and nothing in the recording
        // runs a clock down.
        // A WATCH AND NO LONGER A PORT. $28A96 is both of this
        // routine's call sites and it is substituted, so our caller
        // reaches sis_timer_tick directly and nothing enters the shim.
        // The row still compares: the before and after on the argument
        // are what it was always worth.
        "name": "28C38",
        "control": 0x28C38,
        "watch": "sis_timer_tick",
        "nargs": 1,
        "inputs": [],
        "before": [[0, 6]],
        "outputs": [[0, 6]],
        "after": [],
        "warmup": 370,
        "pairing": "state",
        "answer": true
    },
    #{
        // EVERY CLOCK IN THE GAME, ONCE A FRAME, which is why this row
        // sits next to $28C38's above: the two fire together and this
        // one is what calls it. $28788's per-frame service reaches it at
        // $2881E on every frame, so attract gives it as many calls as
        // the window has frames.
        //
        // THE PALETTE WORDS ARE NOT DECLARED HERE. $28AF2 and $28AFC
        // write $B00016 and $B0001E, which is a HARD region two other
        // routines paint every frame, so a window that declared them
        // would be comparing somebody else's work most of the time.
        // diff_28a96 stages the write and reads it back directly, which
        // is where a hardware write belongs.
        // WATCHED RATHER THAN PATCH-ENTERED, because $28788 is
        // substituted and it held this routine's only live call
        // site: the operand now points at our own code and the
        // entry patch is never taken, so a "port" row here reports
        // that the set never reached the shim. The window and the
        // comparison are unchanged; only the breakpoint moves, from
        // the ROM entry to the symbol.
        "name": "28A96",
        "control": 0x28A96,
        "watch": "sis_countdown_service",
        "nargs": 0,
        "inputs": [[AT.sis_nslots, 2], [AT.sis_master, 2],
                   [AT.sis_countdown, 6]],
        "outputs": [],
        "after": [[AT.sis_slots + 0x18, 1], [AT.sis_slots + 0x6A, 6],
                  [AT.sis_slots + 0x71, 1],
                  [AT.sis_slots + 226 + 0x18, 1],
                  [AT.sis_slots + 226 + 0x6A, 6],
                  [AT.sis_slots + 226 + 0x71, 1],
                  [AT.sis_master, 2], [AT.sis_countdown, 6]],
        // WARMED AT 300 AND NOT 370, which is where it sat until $28788
        // was substituted. The vblank service is the only live caller,
        // and ours costs about 800 cycles more a frame than Atari's, so
        // by frame 429 the two machines had decremented this countdown
        // a different number of times: every call still agreed on its
        // arguments, its reads and its answer, and the compared region
        // differed by exactly one step, the substituted leg holding at
        // call N what the control held at N-1. That is phase, not a
        // wrong value. 300 pairs and so does 240; below about 180 the
        // routine is not reached at all.
        //
        // AND RETUNED A SECOND TIME, to 240, when $1ACE0 was ported.
        // That is the BIOS self-test: 32336 window reads at frame 27,
        // about 2.8M cycles, and GCC's loop cannot match Atari's to
        // the cycle - so every boot after it is phase shifted and 300
        // stopped pairing. The nop discriminator is what proved that
        // rather than a wrong value: padding the self-test's inner
        // loops moved WHICH calls differed, 6,7,12,13 to 6,7,8,9.
        // Another routine that size at boot will move this row again.
        "warmup": 240,
        "answer": false
    },
    // $1B5A6 HAD A ROW AND IT IS GONE, removed when $1B5C2 was
    // substituted. Its entry is unreachable now and a watch cannot
    // rescue it, which is $12F44's situation exactly.
    //
    // ALL SIX CALL SITES ARE INSIDE $1B5C2 - $1B656, $1B738,
    // $1B794, $1B842, $1B89E and $1B8A8 - so once the caller is
    // ours the genuine entry is never entered. And our sis_bounce
    // INLINES both abs helpers: it makes exactly one call, to
    // sis_sound, so neither sis_abs32 nor sis_negabs32 is entered
    // either. $1B5B4, the other helper, never had a row.
    //
    // THE FOLD IS WITNESSED THROUGH $1B5C2's ROW instead, which
    // compares the velocity pair the abs calls produce.
    #{
        // $12886 swaps the two longs at the head of a slot record. Five
        // instructions, one stack argument, no context, and the only
        // memory it touches is the record it was handed.
        //
        // THE WITNESS IS SHARED, which is the test the previous
        // candidate failed: $288F8 was backed out because Atari's copy
        // changes no work RAM at all, so our port's write had nothing to
        // compare against. An in-place swap is written by both sides by
        // construction.
        //
        // `before` AND `outputs` over the same eight bytes, deliberately.
        // The pair is what proves a swap happened rather than that two
        // longs hold some value: reading only the result would pass a
        // port that wrote the inputs back unchanged whenever the record
        // happened to arrive already swapped. It also makes a divergence
        // in the inputs report as a reads difference instead of
        // masquerading as a wrong answer.
        //
        // Checked before the shim was written: at its one call in the
        // window the longs are $1FD40 and $10F91, so the swap is
        // observable. Equal values would have been vacuous.
        //
        // UNREACHABLE, WHICH IS THE OTHER DEATH AND NOT DRIFT. This
        // is the case the skip above spells out in full: the caller
        // is substituted so the ROM never reaches the shim, and our
        // port is inlined into that caller so the symbol is not
        // entered either. Measured rather than assumed - objdump
        // finds exactly TWO references to sis_swap_vel in the image,
        // the shim's tail call and the symbol itself, and none from
        // the game path. Run as an A/B row it reported "1 calls,
        // frame 596" against "0 calls, frame 580", which reads like
        // drift and is not: our leg had no call to count. The effect
        // still happens, inlined inside sis_roll_frame.
        //
        // `abtest: false` IS THE WRONG KEY HERE and was tried first:
        // ab_cycles has no abtest check, so it still asked for a cost
        // and check-cycles failed with "asked for but not reported".
        //
        // WHAT COVERS IT INSTEAD. oracle_effects plants at $12886 and
        // so reaches our shim through the entry JMP whatever the
        // caller does; diff_12886's five vectors compare the pair
        // against Atari's with guards either side of the eight bytes.
        // Do not restore this row by adding noinline to the C: that
        // buys a jsr the port does not otherwise pay, to make a check
        // work that two other instruments already make.
        "name": "12886",
        "control": 0x12886,
        "watch": "sis_swap_vel",
        "nargs": 1,
        "inputs": [],
        "before": [[0, 8]],
        "outputs": [[0, 8]],
        "after": [],
        // First fire is frame 536, from the census.
        "warmup": 520,
        "answer": false,
        "unreachable": true
    },
    #{
        // $29CCE, the collision dispatch. ONE ARGUMENT on the machine
        // and the port still takes `mem` and a context, because it
        // forwards to five routines that want a base - see rom3.c.
        //
        // THE WITNESS IS THE TWO REFLECT FLAGS AND THE VELOCITY
        // TRIPLE. Those flags are the routine's real output: it
        // raises them from its cases and its own tail consumes them,
        // restoring position from the save cells and negating the
        // matching velocity long. The position pair goes in too,
        // because that restore is the visible half.
        //
        // `inputs` CARRIES THE FIVE DISPLAY-BLOCK WORDS it reads
        // once at entry - the published triple plus the tile pair -
        // and the level word. Forty cases branch on those.
        "name": "29CCE",
        "control": 0x29CCE,
        /* WATCHED, NOT PORTED, for the reason the $25E7C row below
         * gives: $121B8 is substituted, so sis_roll_frame calls this
         * directly, rom3_29cce is never entered, and a `port` row
         * reports the substituted set as never having reached it. */
        "watch": "sis_proxwalk",
        "nargs": 1,
        "inputs": [[AT.sis_level, 2], [AT.sis_pub_x, 2],
                   [AT.sis_pub_y, 2],
                   [AT.sis_norm, 2],
                   [AT.sis_tile_x, 2],
                   [AT.sis_tile_y, 2]],
        /* PAIRED ON THE RECORD'S ENTRY STATE, not on the call index.
         * The one call in an attract pass that reaches an arm is at
         * frame 966, so the window has to sit there, and by 950 the
         * two legs are ONE CALL apart: without this every one of the
         * sixty differed and each leg's call N held the other's call
         * N-1. The twenty bytes are the velocity pair, the hop long
         * and the position pair, which is what the routine reads on
         * the way in and what advances every frame; +$58 joins them
         * because the tail's cue compares against it. */
        "before": [[0, 20], [0, 1, 0x58]],
        "outputs": [],
        "after": [[AT.sis_bounce_x, 1], [AT.sis_bounce_y, 1],
                  [AT.sis_slots, 4], [AT.sis_slots + 4, 4],
                  [AT.sis_slots + 8, 4],
                  [AT.sis_slots + 0x0C, 4], [AT.sis_slots + 0x10, 4],
                  [AT.sis_slots + 0x14, 4],
                  // +$58 AND +$59 ARE THE MARK, and the row was
                  // written without them: nineteen of the forty arms
                  // write nothing else, so a span wrong by one tile
                  // changed no byte this window watched and four
                  // deliberate breaks all passed. The mode, the
                  // countdown and the ground go in for the same
                  // reason, being what the launch and steer arms
                  // write beside the velocity pair.
                  [AT.sis_slots + 0x1A, 1], [AT.sis_slots + 0x36, 1],
                  [AT.sis_slots + 0x56, 1], [AT.sis_slots + 0x57, 1],
                  [AT.sis_slots + 0x58, 1], [AT.sis_slots + 0x59, 1],
                  [AT.sis_slots + 0x5A, 4],
                  [AT.sis_slots + 0xE2 + 0x58, 1],
                  [AT.sis_slots + 0xE2 + 0x59, 1]],
        // THE TAIL IS WHAT THIS ROW IS AN ORACLE FOR, and saying so is
        // the point: breaking the epilogue's x negation fails it, and
        // breaking the $05 threshold, a mark span or the cue edge does
        // not, because no call in the window reaches those arms. The
        // windows are diff_29cce.rhai's 114 probes a leg, and the cues
        // and the goal are tests/test_proxwalk.c's.
        //
        // 950 AND NOT 370, WHICH IS WHERE THE CENSUS PUT THE FIRST
        // CALL. The routine is entered from frame 378 and walks 25
        // records on every one of them, but in the whole 3095-frame
        // attract pass exactly ONE call reaches an arm: the tail's
        // x-restore at $2B200 is reached at frame 966 and not again
        // until 4061, a pass later. A window at 370 therefore compares
        // sixty calls that each walk nine live records, match none of
        // them and write nothing, which is a routine agreeing with
        // itself: four deliberate breaks - the epilogue's negation
        // dropped, the $05 threshold widened, a mark span widened and
        // the entry cls read after the clear - ALL PASSED at 370.
        "warmup": 950,
        /* `before` ALONE DOES NOT RE-PAIR: it only joins the state
         * signature, and the comparison stays index-by-index until
         * this key says otherwise. With the signature right and the
         * pairing left on the index, all sixty still differed and
         * each leg's call N carried the other's call N-2. */
        "pairing": "state",
        "answer": false
    },
    #{
        // $25E7C, the drag. TWO ARGUMENTS, a record and a mode, which
        // is the ROM's own arity; the port in old-ports/ took four, the
        // fourth being a whole struct carrying the one $1EEF8 it reads,
        // and sis_actor_drag reads the curve through romdata.h instead.
        //
        // THE WITNESS IS THE VELOCITY PAIR IT REWRITES, +$00 and
        // +$04, which is the routine's entire effect. `inputs` is
        // empty on purpose: the only cell it reads besides the record
        // is the rescale curve, and that is ROM - comparing a
        // constant proves nothing and makes the row look stronger
        // than it is. The two arguments ARE the inputs.
        "name": "25E7C",
        "control": 0x25E7C,
        /* WATCHED, NOT PORTED, since $121B8 was substituted: the shell
         * is C now and calls this directly, so rom3_25e7c is
         * never entered and a `port` row reports the substituted set as
         * never having reached it. */
        "watch": "sis_actor_drag",
        "nargs": 2,
        "inputs": [],
        "outputs": [],
        "after": [[AT.sis_slots, 4], [AT.sis_slots + 4, 4]],
        // First fire is frame 378, from the census.
        "warmup": 370,
        "answer": false
    },
    #{
        // $1BC88, marble against marble. ONE ARGUMENT, a record: the
        // decompile is `FUN_0001bc88(int *param_1)` returning a word,
        // and the port in src/bump.c takes that one. The transcription
        // this row was written against took five, the other four
        // standing for reads the routine makes on its own: the
        // published triple at $400690..$400694, the two player bases
        // as immediates, the sound pair, and the $24AC6 directory and
        // $24AD6 push table. Those are globals and a transcribed table
        // now, which is what let the arity come back to one.
        //
        // THE ROW WAS DORMANT UNTIL THE SUBSTITUTION and its port name
        // was old-ports' `sis_pairswap`, which no longer exists. A
        // dormant row reports nothing rather than failing, so the name
        // went stale in place; ONLY=1BC88 is what turned it up.
        //
        // THE ANSWER IS THE FOUND FLAG and it is worth comparing on
        // its own: every one of the eight early `continue`s returns 0
        // through it, so a port that mis-ordered the gates still
        // writes nothing and would pass a writes-only check.
        //
        // `inputs` CARRIES THE PUBLISHED TRIPLE because those three
        // words are what every candidate is measured against - the
        // same answer from a different triple is not agreement - and
        // the level word because it picks 4 candidates or 2.
        "name": "1BC88",
        "control": 0x1BC88,
        /* WATCHED, NOT PORTED, since $121B8 was substituted: the shell
         * is C now and calls this directly, so rom3_1bc88 is
         * never entered and a `port` row reports the substituted set as
         * never having reached it. */
        "watch": "sis_marble_bump",
        "nargs": 1,
        "inputs": [[AT.sis_level, 2], [AT.sis_pub_x, 2],
                   [AT.sis_pub_y, 2],
                   [AT.sis_norm, 2]],
        "outputs": [],
        // THE FIVE LONGS THE SWAP MOVES, on both player records: the
        // velocity pair at +$00 and +$04 that it exchanges and then
        // steps through sis_proxvel, and the position triple at +$0C,
        // +$10 and +$14 it republishes from the save cells. Declared
        // as separate longs and not one $1C window because ab_sub's
        // `rd` folds a region into a single integer, and $1C bytes
        // overflow it - the harness said so rather than quietly
        // truncating.
        "after": [[AT.sis_slots, 4], [AT.sis_slots + 4, 4],
                  [AT.sis_slots + 0x0C, 4], [AT.sis_slots + 0x10, 4],
                  [AT.sis_slots + 0x14, 4],
                  [AT.sis_slots + 0xE2, 4], [AT.sis_slots + 0xE6, 4],
                  [AT.sis_slots + 0xEE, 4], [AT.sis_slots + 0xF2, 4],
                  [AT.sis_slots + 0xF6, 4]],
        // First fire is frame 378, from the census.
        "warmup": 370,
        "answer": true
    },
    /* $1881C HAS NO ROW FOR THE SAME REASON AS $175C8 BELOW, and the
     * measurement is the same shape. The census reports >=8 hits from
     * frame 378, and the routine opens on `level == 3 AND
     * sis_ram_760 != 0`. At frames 400, 1000 and 3000 the level word
     * reads 0, 0, 1 and sis_ram_760 reads 0 at every one, so BOTH
     * halves of the gate fail and every attract call returns 0 before
     * touching an enemy record.
     *
     * A PLANTED COST ROW IS NO BETTER HERE: cycles_planted's frames
     * are on level 4, so it would time the early return on both sides
     * and report a ratio near 1.00 that means nothing. Measuring the
     * gate and calling it the routine is worse than not measuring.
     *
     * e0 through e3 in tests/test_t6g.c are the instrument: they open
     * the gate, stage an enemy record, and drive both the match arm with
     * its two sis_rand draws and the near-height bounce. */
    /* $175C8 HAS NO ROW, AND THE CENSUS IS WHY THAT IS NOT OBVIOUS.
     * It reports >=8 hits from frame 378, so the routine is plainly
     * ENTERED under attract - but entry is not work. $175C8 opens on
     * `level == 2 || level == 5` and returns 0 otherwise, and attract
     * never leaves level 0 or 1: measured at frames 400, 1000 and
     * 3000, the level word reads 0, 0, 1 and the seven type-$0E
     * records are ALL DEAD at every one of them (+$18 zero, 0 of 7).
     *
     * SO A ROW WOULD COMPARE SIXTY COPIES OF "read the level word and
     * return 0". It would pass, it would look like coverage, and it
     * would not touch the sweep, the def-record span bytes, the
     * window tests or the spawn tail. cycles_planted is no better for
     * the same reason: its frames are on level 4.
     *
     * THE HOST VECTORS ARE THE INSTRUMENT HERE - h0 through h3 stage
     * a live record and drive the hit and miss paths - and the board
     * will only have something to say when a recording reaches level
     * 2 or 5. docs/t6g-cleanup.md tracks that. */
    /* $15884 HAS NO ROW HERE, AND THE REASON IS THE STAND-IN LATCH.
     * A row was written and withdrawn: it witnessed $401C48 and
     * reported control $0 against substituted $3B on the first call,
     * with identical reads. That is not a divergence - $401C48 is OUR
     * cell. memmap.py calls it "the stand-in sound latch", and
     * Atari's $158AC writes no RAM at all: it tests $4003B8 and hands
     * the id to a BIOS thunk. Our port stages into the latch instead
     * and rom3.c's shim performs the delivery, which that shim's note
     * records as a deliberate split.
     *
     * SO THERE IS NO RAM CELL BOTH SIDES WRITE, by design, and a
     * witness on one of them compares the design rather than the
     * port. diff_15884.rhai is the board instrument for this routine
     * and covers the three arms that matter: $3A then $3B, $3A alone
     * on level 2, and nothing while suppressed. */
    /* $2648C HAS NO ROW AND CANNOT HAVE ONE. It is entered zero times
     * in attract and zero times in 15457 frames of a full
     * playthrough, so a row here reports "0 calls" at any warmup -
     * tried at 370, measured by `make census ONLY=2648C`. Its only
     * call site is $29CCE's spawn-4 arm, behind `+$18 == 1 &&
     * +$58 == $0A`, which nothing we can drive satisfies. The host
     * vector covers it; see src/rom3.c for why it is not
     * substituted. */
    #{
        // $15D10 picks the nearest node of a marble's path list and
        // stores its address in the record. One stack argument and no
        // context at all - the list is path_start, a pointer in the
        // record, so there was never a context cell to carry.
        //
        // THE WITNESS IS THE ONE LONG IT WRITES, path at +$6E, and +$6E
        // is in `before` as well so a port that wrote nothing is
        // distinguishable from one that wrote the right answer. The
        // inputs it actually consumes ride with it: the position pair at
        // +$0C and the list pointer at +$72, because the same answer to a
        // differently-phased input is not agreement.
        //
        // AND THE ANSWER MOVES, checked before the shim was written. Over
        // the 24 attract calls from frame 2284 the stored long is $22786
        // for the first nineteen and $22780 for the last five, so the
        // search genuinely re-picks and a port that latched either value
        // would differ.
        //
        // THE UNSET-D6 ARM IS SETTLED, and it was project-sisyphus-wa3p
        // that asked. $15D30 seeds the best at $400 and $15DA6 is the
        // only write to D6, so a call where nothing wins reaches $15DAC
        // holding the CALLER's register and stores that; C cannot read
        // it. Planted on the board the ROM parks $DEADBEEF, $12345678,
        // $CAFEF00D and $11 in turn, from both routes in - an immediate
        // terminator and a list whose nodes all lose to the seed - while
        // a control with one node in range parks the node. So the arm is
        // real. It is also unreached in play: 24 calls across 3000 frames
        // of attract and 122 across the full-playthrough movie, 6 of them
        // through $160D4 and 116 through $15DB6, every one on the winner
        // arm. sis_nearest writes 0 there and diff_15d10 pins D6 to 0 so
        // that arm is compared rather than left out.
        //
        // AB-TESTABLE AGAIN, AND THE RETIREMENT WAS STALE. This row
        // carried `abtest: false` and a note saying it retired when
        // $160D4 was substituted and the two timelines parted. $160D4 is
        // a ROM call again - src/romcall.h holds the thunk, bump.c and
        // marble.c call it - so the condition that forced the retirement
        // is gone, and with it removed the row passes: 24 calls agreeing
        // on arguments, reads, writes and answer. Read a retirement note
        // against the tree before believing it.
        //
        // A `watch`, NOT A `port`, AND IT CATCHES BOTH ROUTES. $15DB6 is
        // substituted, so sis_path_arrive reaches sis_nearest as an
        // ordinary C call and never executes the patched entry; $160D4 is
        // Atari's and does execute it. Watching rom3_15d10 would see only
        // the second; watching sis_nearest sees both, because the shim
        // calls it too.
        "name": "15D10",
        "control": 0x15D10,
        "watch": "sis_nearest",
        "nargs": 1,
        "inputs": [],
        // THE CURSOR AND ITS BASE ARE POINTERS INTO A CARRIED GRAPH, so
        // both are compared as an offset into the named object rather
        // than as an address. Without it the row reported 24 of 24
        // calls differing on $22786 against our $40FBC, with the
        // position bytes agreeing exactly.
        "rebase": ["sis_marbpath0", "sis_marbpath1", "sis_marbpath2",
                   "sis_marbpath3"],
        "before": [[0, 8, 0x0C], [0, 4, 0x6E, "rebase"],
                   [0, 4, 0x72, "rebase"]],
        "outputs": [[0, 4, 0x6E, "rebase"]],
        "after": [],
        // First fire is frame 2284, from the census.
        "warmup": 2270,
        "answer": false
    },
    #{
        // $285B0 grants an award: accumulate the indexed delta, copy the
        // indexed long into the player's `award` at +$D4, and park
        // flag68, flag69 and def_cur's third byte.
        //
        // A ONE-CALL ROW, SAID PLAINLY. Attract enters this exactly once,
        // at frame 1320 - measured solo, because the 76-address batch
        // census reported none at all and that is what project-
        // sisyphus-fjtb is about. One call is thin, the way $18E6C's is;
        // the real coverage is the oracle_effects row on the movie,
        // which gets eight or more.
        //
        // WITNESSED AT TWO OFFSETS, because the effect is split. +$D4 is
        // the award long and +$68 is the flag pair, and they are 108
        // bytes apart, so without the offset form the only way to see
        // both would be to read the whole record and report whatever
        // else it churns. +$BC rides along: $28608 folds the amount
        // into the score there, and an award that paid the wrong table
        // entry would show up nowhere else.
        //
        // TEETH, AND WHAT THEY FOUND THE ROW CANNOT SEE. Writing 0 to
        // +$69 instead of $FF fails this row, so the declared windows
        // bite. Writing 2 to +$D8 instead of 1 PASSES it: +$D8 is
        // outside all three windows, and $285B0 writes it. The effects
        // row for the same routine fails that break at one byte on
        // both probes, which is the difference between a declared
        // witness and every write below the stack floor.
        // UNREACHABLE NOW, FOR THE SAME REASON AS $26B66 ABOVE: every
        // caller is substituted. $15BD0, $1924E and $1365C all reach
        // this entry in the ROM and all three are ours, so the award
        // arrives as a direct call to sis_award. Measured: the control
        // leg reaches the entry once at frame 1380 and the substituted
        // leg zero times.
        //
        // THE TEETH NOTE ABOVE IS WHY THIS IS NOT A LOSS. It already
        // recorded that this row cannot see +$D8 and that the effects
        // row can, so the effects row was carrying the routine before
        // the entry went away.
        "unreachable": true,
        "name": "285B0",
        "control": 0x285B0,
        "port": "sis_award",
        "nargs": 2,
        "inputs": [],
        "before": [[0, 8, 0xBC], [0, 4, 0xD4], [0, 2, 0x68]],
        "outputs": [[0, 8, 0xBC], [0, 4, 0xD4], [0, 2, 0x68]],
        "after": [],
        // First fire is frame 1320, from a solo census.
        "warmup": 1300,
        "answer": false
    },
    #{
        // $18DCA advances the bouncing objects and reflects them off
        // the edges, mutating ten-byte records in place. Zero
        // arguments: the record base and the count are both instruction
        // literals.
        //
        // THE WITNESS IS AS GOOD AS THIS TABLE GETS. The records are
        // Atari's own and the ROM mutates them in place, so both sides
        // write the same bytes rather than one side writing a cell of
        // our invention - and they MOVE: all 20 calls from frame 1341
        // changed the first record, with three records live. Both of
        // those were measured before the shim was written, because a
        // count of zero or a stationary object makes a comparison that
        // cannot fail.
        //
        // Three records of ten bytes, read as x:y and dx:dy longs - the
        // positions are the effect and the velocities are what a bounce
        // flips, so a port that moved an object correctly while losing
        // the reflection would still differ. The last read is the
        // fourth record's first long, to catch a walk that runs one
        // record past the count.
        /* RETIRED FROM ab_sub when $160F6 was substituted, and not
         * for a fault of its own. It compares the object cells at
         * frame 1330, by which point our cycle cost has put the
         * substituted run a frame off, and a frame's difference in a
         * moving object's position is the whole of what this row then
         * reports. Measured by ab_cycles still. */
        /* IT WATCHES OUR SYMBOL AND NOT THE SHIM, which `abtest`
         * alone does not take care of: ab_cycles has no abtest check,
         * so it still asks this row for a cost, and rom3_18dca is
         * never entered now that src/pace.c's vblank service is ours
         * and calls sis_attract_advance as a plain C call. Left as
         * `port` the cost run reports "asked for but not reported"
         * rather than a number. The routine is too big to inline, so
         * our symbol is a real call and the measurement survives. */
        "name": "18DCA",
        "control": 0x18DCA,
        "watch": "sis_attract_advance",
        "nargs": 0,
        "inputs": [[AT.sis_attract_count, 1]],
        "outputs": [],
        "after": [[AT.sis_driverec, 4], [AT.sis_driverec + 4, 4],
                  [AT.sis_driverec + 10, 4], [AT.sis_driverec + 14, 4],
                  [AT.sis_driverec + 20, 4], [AT.sis_driverec + 24, 4],
                  [AT.sis_driverec + 30, 4]],
        // First fire is frame 1341, from the census.
        "abtest": false,
        "warmup": 1330,
        "answer": false
    },
    #{
        // $28608 adds a delta into a slot's +$BC long and ORs the bit
        // its +$19 names into the score-upload request byte. Seven
        // instructions, two stack arguments, five call sites.
        //
        // BOTH WITNESSES ARE LIVE, measured before the shim was
        // written, which is rarer than it sounds in this table.
        // Thirty calls from frame 420 and not one with a zero delta:
        // the accumulator climbs $0, $A, $14, $1E, $28 and on. And the
        // request byte reads $0 before every call, so the OR is
        // observable each time instead of saturating after the first -
        // without that the flag would be a witness to exactly one call.
        //
        // The accumulator needs the OFFSET form of outputs. It sits at
        // slot+$BC, so witnessing it by length alone would mean reading
        // the 192 bytes up to it and reporting whatever else that
        // record churns as a difference.
        // WATCHED AT OUR OWN SYMBOL as of $261BC, for $1ABD4's
        // reason: $261D4 was this routine's reachable call site, and
        // substituting $261BC means Atari's copy of it never runs, so
        // that patched site never executes and rom3_28608 is entered
        // zero times. sis_accum still runs, from inside our own
        // $261BC. CLIMBING THE CALL GRAPH DOES THIS EVERY TIME - the
        // callee becomes more exercised and less visible, and the row
        // has to follow it.
        "name": "28608",
        "control": 0x28608,
        "watch": "sis_accum",
        "nargs": 2,
        "inputs": [[AT.sis_score_request, 1]],
        /* the accumulator before and after, at slot+$BC */
        "before": [[0, 4, 0xBC]],
        "outputs": [[0, 4, 0xBC]],
        "after": [[AT.sis_score_request, 1]],
        // First fire is frame 420, from the census.
        "warmup": 410,
        "answer": false
    },
    #{
        // $253BC snapshots a slot's position-derived fields: tile
        // coordinates from the position longs, the ground long from
        // +$14, the mode byte from +$1B. One stack argument and no
        // address anywhere - everything is an offset inside the slot,
        // so this row names no cell at all.
        //
        // IT DOES NOTHING WHEN +$36 IS SET, which would make it
        // unverifiable, so that was measured first: the gate was open
        // on all 40 calls from frame 378 and 25 changed a field, the
        // tile coordinate stepping $11 to $12. The unchanged calls
        // still recompute from the position longs, so a wrong shift
        // differs whether or not the result moved.
        //
        // `before` covers the inputs it derives from, $0C through $1B,
        // and the gate byte; `outputs` covers everything it writes,
        // +$1D and the $2A to $35 span. The four untouched bytes
        // inside that span are deliberate: they catch a stray write.
        "name": "253BC",
        "control": 0x253BC,
        /* WATCHED, NOT ENTERED, since $253EC was substituted. Four of
           this routine's five call sites are inside $253EC - $25732,
           $25756, $257C4 and $25814 - and that routine is
           sis_player_step now, which reaches this port as a C call. The
           fifth, $1597C in $158F6, is not entered in the window: the
           substituted leg recorded ZERO calls against the control's 60
           and failed with "never reached rom3_253bc".

           THE CONTROL LEG IS UNCHANGED, so Atari's $253EC still enters
           the ROM's $253BC and the 60 calls pair as before. */
        "watch": "sis_mark_footing",
        "port": "sis_mark_footing",
        "nargs": 1,
        "inputs": [],
        "before": [[0, 16, 0x0C], [0, 1, 0x36]],
        "outputs": [[0, 1, 0x1D], [0, 12, 0x2A]],
        "after": [],
        // First fire is frame 378, from the census.
        "warmup": 370,
        "answer": false
    },
    /* $1BB50 HAD A ROW AND IT RETIRED WHEN ITS CALLERS MIGRATED.
     * The row compared the two publish words before and the five
     * derived words after - tile indices, sub-tiles and the slope
     * flag - and it was a good one: 29 of 40 calls from frame 374
     * left the block different from the call before even though the
     * point itself sat still at $8C,$8C, the first call of each frame
     * answering $FFFF where the later ones answer $11.
     *
     * IT CANNOT PAIR NOW. $1BAB2 and $1BB08 are substituted, so in
     * ROM3 they reach the quantize as a C call to sis_pubsplit and
     * never enter rom3_1bb50. Its other two callers, $1BB28 and
     * $17934, are not substituted and would still arrive through the
     * patched entry - but neither is called in the measured window,
     * which is why ab_sub reports the substituted set never reaching
     * the shim at all. docs/board-instruments.md carries the general
     * case under "Why ab_sub rows retire".
     *
     * WHAT COVERS IT NOW: the two rows below, which reach the
     * quantize through the same C call the board takes and witness
     * its five outputs, and cycles_planted, which costs both. */
    /* $1BAB2 HAD A ROW FOR ONE COMMIT AND IT RETIRED THE NEXT, in a
     * SHARPER WAY THAN $1BB50's ABOVE and worth distinguishing.
     * $1BB50's shim stopped being entered at all. This one is still
     * entered - it ran 60 calls on both sides - but the two sides no
     * longer see the SAME 60.
     *
     * SUBSTITUTING ONE CALLER REMOVES ITS CALLS FROM ONE SIDE ONLY.
     * $1B9CC used to reach $1BAB2 through the patched entry, so the
     * control counts those calls and the substituted set does not -
     * ROM3 reaches sis_rbab2 as a C call from inside the image. The
     * control hit 60 by frame 406 and the substituted set by 415, and
     * ab_sub pairs BY CALL INDEX, so from call 2 on it was comparing
     * the control's Nth call against the substituted set's N-minus-
     * something'th. The reads showed it exactly: control call 2 read
     * what substituted call 1 read, both answering the same thing.
     * That is a population mismatch, not a divergence - the first
     * calls agreed and the witnessed cells never disagreed on any
     * pair that lined up.
     *
     * SO A ROW NEEDS ITS SUBSTITUTED CALLERS TO CONTRIBUTE NOTHING in
     * the window, which is a stronger condition than "some caller is
     * still Atari's". docs/board-instruments.md records both forms.
     *
     * WHAT COVERED IT THEN: the $1B9CC row below. Its first act is this
     * publish, and its `after` reads the publish triple and the tile
     * pair - $1BAB2's whole effect bar the rebuild, which only the
     * tile pair can trigger and which that row therefore witnesses
     * the trigger for. cycles_planted costs it at 0.93x.
     *
     * AND IT IS BACK, BECAUSE THE POPULATION CLOSED AGAIN FROM THE
     * OTHER DIRECTION. The condition above is unchanged and is now met
     * for a different reason: $1B9CC is no longer substituted, so it
     * contributes to BOTH sides again, and the only substituted caller
     * left is $259B4. That one fires at level start and nowhere else -
     * frames 375, 2035 and 3471 in attract - so a window that opens
     * after 375 and fills long before 2035 sees only calls that both
     * sides make through the ROM.
     *
     * THAT IS WHAT THE WARMUP BUYS HERE, and the row stands or falls
     * on that number rather than it being a nicety: at 370 the calls
     * paired would include $259B4's, which the control counts at
     * $1BAB2 and the substituted set makes as a direct C call from
     * inside the image, and the row would retire a second time for
     * exactly the reason recorded above.
     *
     * AND IT HAS NOW RETIRED A THIRD TIME, from the first direction
     * again: $1B9CC is substituted once more, so Atari's copy of it
     * calls this entry on the control side while our sis_screen_track
     * calls sis_query_point as C, and no warmup helps because $1B9CC
     * fires continuously rather than at level start. MEASURED: 55 of 60
     * calls differ, headers at frame 528 against 538, and the reads
     * are the drift signature rather than a divergence - control call 6
     * read what substituted call 4 read, control call 9 what
     * substituted call 7 did, the gap widening as it goes.
     *
     * The condition in this note is unchanged and is simply not met, so
     * the row is flagged off rather than re-warmed. WHAT COVERS IT NOW:
     * its own row in oracle_effects.rhai, which plants both sides from
     * one snapshot and so cannot be shifted by a caller's migration;
     * the $1B9CC row below, whose `after` reads this routine's publish
     * triple and tile pair because its first act is this publish; and
     * cycles_planted, which costs it. */
    #{
        "name": "1BAB2",
        "control": 0x1BAB2,
        "port": "sis_query_point",
        "nargs": 1,
        // The three fields it reads, as one run from +$C: pos_x, pos_y
        // and ground. A record that moved between calls reads
        // differently here, which is what makes the `after` below mean
        // something rather than restating a constant.
        "before": [[0, 12, 0x0C]],
        "inputs": [],
        // IT WRITES NOTHING TO THE RECORD. The whole effect is in the
        // cells, so the witness is there and `outputs` is empty rather
        // than padded with an offset that cannot move.
        "outputs": [],
        // The publish triple and the tile pair: everything this routine
        // touches. The triple varies with the marble's position on
        // every call, and the tile pair is what the rebuild branch
        // turns on, so a port that published the wrong field, published
        // in the wrong order relative to $1BB50, or compared the wrong
        // pair is caught here.
        "after": [[AT.sis_pub_x, 2], [AT.sis_pub_y, 2], [AT.sis_norm, 2],
                  [AT.sis_tile_x, 2], [AT.sis_tile_y, 2]],
        "abtest": false,
        "warmup": 500,
        /* UNREACHABLE SINCE $121B8 WAS SUBSTITUTED, measured rather
         * than assumed: a read watch on $1BAB2 over frames 300-420 of
         * attract fires zero times now, where the shell's chain was
         * the only thing entering it. The cost moved to
         * cycles_planted.rhai, which plants the call and so does not
         * depend on the game entering it at all. */
        "unreachable": true,
        "answer": false
    },
    #{
        // $1B9CC is $1BAB2 plus two things: it invalidates the tile
        // pair first when its flag byte is set, and after publishing
        // it packs the display delta over the height fold into one
        // long and shifts a three-entry history at +$1E when that
        // long matches neither of the two above it.
        //
        // TWO STACK ARGUMENTS AND THE SECOND IS A BYTE, read as
        // `move.b (0x1f,SP),D0b` - the low byte of the pushed long.
        // ab_sub pushes longs, which is what the ROM's caller does.
        //
        // `before` COVERS BOTH INPUTS IT TAKES OFF THE RECORD: the
        // prefix's velocity and position through ground, and the
        // class byte at +$58 that gates the odd-column bump.
        // `outputs` is the history triple it rewrites. The five cells
        // it reaches are literals, so `after` carries the publish
        // triple and the tile pair.
        //
        // THIRTEEN REFERENCES, TWELVE OF THEM STILL ATARI'S, re-read
        // from the xrefs rather than carried over: six are direct calls
        // - $15B4E, $25AB8, $12704, $2599E, $15966 and $2531E - and
        // seven are computed, all from $253EC, which hoists the address
        // into A3 at $253F4 and calls through it. Only $25AB8 is gone,
        // inside the $259B4 our setup.c replaces; the computed seven
        // reach the port through the entry JMP and pay the extra jump.
        //
        // THE NAMES HERE WERE STALE and the row was dormant rather than
        // passing: `port` was `sis_rscroll`, retired to old-ports/, and
        // ab_cycles throws on a `port` it cannot resolve. Nothing
        // reported that, because a row whose shim is absent from the
        // closure is skipped, and rom3_1b9cc did not exist until the
        // substitution. The same trap as $1A80A's `sis_boxover`.
        "name": "1B9CC",
        "control": 0x1B9CC,
        // WATCHED AT THE PORT, WHICH IS WHAT THE WARMUP BELOW WAS DOING
        // THE HARD WAY. Moving the window past one invisible call only
        // works until the next caller is substituted: $2591A went in and
        // it calls this at frame 603, three frames inside a window that
        // starts at 600, and the row went to 12 of 60 differing - the
        // same off-by-one, just later in the sequence. Watching
        // sis_screen_track makes every caller visible on both sides,
        // Atari's through the entry patch and ours as a C call, so no
        // future substitution can move the pairing again.
        "watch": "sis_screen_track",
        "port": "sis_screen_track",
        "nargs": 2,
        "inputs": [],
        "before": [[0, 24, 0x00], [0, 1, 0x58]],
        "outputs": [[0, 12, 0x1E]],
        "after": [[AT.sis_pub_x, 2], [AT.sis_pub_y, 2],
                  [AT.sis_tile_x, 2], [AT.sis_tile_y, 2]],
        // RETIRED TO A COST MEASUREMENT, THE THIRD TIME ATTRACT'S PHASE
        // MOVED THIS PAIRING AND THE FIRST THAT NO WATCH CAN REPAIR.
        // Substituting $1AD54 put the painter at 0.78x over 462 calls a
        // level build, and the row went to 14 of 60 differing.
        //
        // IT IS PHASE AND THE VALUES SAY SO. The window at +$1E is a
        // three-deep history of recent positions, and the two sides hold
        // THE SAME SIX VALUES SHIFTED BY TWO ENTRIES: control reads
        // $33/$67, $31/$68, $30/$68 where ours reads $35/$65, $34/$66,
        // $33/$67 - control's newest is our oldest, because our build
        // got two more scroll updates in by that call. Rebuilding the
        // port out of line, at 1.26x instead of 0.78x, moves the count
        // to 16 of 60 and leaves the control window unchanged, which is
        // what a timing difference does and what a wrong answer does not.
        //
        // AND `before` CANNOT RE-PAIR IT, which is why this is terminal
        // where the two earlier repairs were not. The routine CHASES the
        // camera rather than being handed it, so re-staging its inputs
        // re-stages the chase.
        //
        // WHAT CARRIES IT: oracle_effects' own $1B9CC row, 60 probes
        // from frame 370, which plants the call from the ROM's snapshot
        // so both sides read the same history and nothing downstream can
        // drift it. That row reaches the level setup this one had to
        // step over, and compares the publish as well.
        "abtest": false,
        // WARMUP 600, AND IT WAS 370, WHICH MIS-PAIRED. At 370 the
        // window opened on $259B4's own call, and that call is the one
        // the substituted side cannot see: our setup.c reaches
        // sis_screen_track directly rather than through rom3_1b9cc, so
        // the watch never fires for it. The report was not a wobble but
        // an exact off-by-one - substituted call N read byte for byte
        // what control call N+1 read, for all 60, with the headers two
        // frames apart at 494 and 496. Starting past the level setup
        // leaves only Atari's callers, and the row pairs again.
        //
        // TEETH-TESTED: swapping the two halves of the packed long
        // fails the row, and the written regions it prints carry real
        // variety ($4F against $FFB1 in one triple), so the history is
        // moving rather than sitting still.
        //
        // THE NUDGE IS NOT REACHED HERE, MEASURED: changing its +2 to
        // +200 leaves all 60 calls agreeing. The three conditions never
        // hold together in this window, so group L in test_setup.c is
        // the only thing covering that arm, and no number of agreeing
        // calls here says anything about it.
        "warmup": 600,
        "answer": false
    },
    /* $1BB08 HAS NO ROW, AND ATTRACT IS WHY. A row was written and
     * withdrawn: it reported ZERO CALLS ON BOTH SIDES by frame 430,
     * so there was nothing to pair rather than anything to disagree
     * about. Its callers are the level-3 spawner $186AC and $19A40,
     * neither of which attract reaches, and its third caller $17346
     * is substituted and reaches the port directly.
     *
     * WHAT COVERS IT: cycles_planted, which costs it at 0.85x from a
     * planted call because planting does not need reach, and the
     * $1BAB2 row above, which exercises the same quantize through the
     * same C call - the two routines differ only in the Z publish and
     * the rebuild. */
    #{
        // $12D6E answers the first drive record whose +$18 byte is
        // clear, or -1. THE ROUTINE THAT PROVES SIS_PLACE: it could not
        // be substituted at all until the cartridge's placement groups
        // were defined away for the ROM3 build, because sis_freescan
        // lives in .text.setup and a named section cannot be split.
        //
        // READS ONLY, so D0 is the entire witness and there is no
        // written region. Sound here where it was not for $288F8,
        // because the answer is the routine's own: the ROM computes it
        // and returns it, rather than its whole effect being elsewhere.
        //
        // The answer moves, checked before the shim: nine calls from
        // frame 371 gave nine different record pointers, walking
        // $400A9C, $400AF2, $400B48 and up as records fill.
        // WATCHED AT OUR OWN SYMBOL since $12DFA was substituted:
        // $12E6C and $12EAA call it from inside the transplant, so
        // rom3_12d6e is entered zero times while sis_freescan still
        // runs within our own spawner. Zero arguments on both
        // sides, so nothing positional can slip.
        "name": "12D6E",
        "control": 0x12D6E,
        /* ONE KEY, NOT TWO. This row carried `watch` AND `port` for the
         * same routine while it was unsubstituted, where neither was
         * read; with the port in place only one can be right, and it is
         * `watch`, since all three call sites are ports and the shim is
         * entered by nothing. */
        "watch": "sis_freescan",
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": [],
        // First fire is frame 371, from the census.
        "warmup": 360,
        "answer": true
    },
    // $26B10 IS SUBSTITUTED AND HAS NO ROW, RETIRED BY ITS OWN CALLER.
    // It copies 32 words into the color RAM base with zero arguments,
    // and since 8db6711 its shim is a bare jmp. The row below is kept
    // as a comment rather than deleted because the reasoning in it is
    // still true and still cost something to establish - what changed
    // is only REACHABILITY: $26B2A is substituted now, and the sole
    // path to $26B10 in this window was the `jsr $26B10` at $26B5C
    // inside it. Our port reaches sis_tabtail as a C call, so the shim
    // is entered zero times and ab_sub says so outright - "the
    // substituted set never reached rom3_26b10". $160AE and $15C46
    // went the same way when $1605C was substituted ahead of them.
    // What gates the port now is diff_26b10 and test_setup's vectors.
    //
    //     // $26B10 copies 32 words into the color RAM base. Zero
    //     // arguments; both addresses are instruction literals.
    //     //
    //     // A FIXED-SOURCE COPY IS THE VACUOUS SHAPE, since the
    //     // destination usually already holds what is being copied
    //     // and a port writing nothing would agree - exactly how
    //     // $121A6's clear passes over already-zero memory. Measured
    //     // instead: the destination is all zero going in and holds
    //     // the table coming out, because $121A6 clears that base
    //     // immediately before. The one call was a real one.
    //     //
    //     // Four longs across the 64 bytes, plus the long just past
    //     // them to catch a copy that runs long.
    //     "name": "26B10", "control": 0x26B10,
    //     "port": "sis_tabtail", "nargs": 0,
    //     "inputs": [], "outputs": [],
    //     "after": [[AT.sis_palette, 4], [AT.sis_palette + 0x14, 4],
    //               [AT.sis_palette + 0x28, 4],
    //               [AT.sis_palette + 0x3C, 4],
    //               [AT.sis_palette + 0x40, 4]],
    //     "warmup": 370,   // first fire was frame 378
    //     "answer": false
    #{
        // $1C61E interpolates a 25-word table: the argument's top six
        // bits pick the entry, its low ten the fraction. A PURE
        // function, the second here after $1B5A6 - nothing written, one
        // argument, one answer, so D0 is the entire comparison.
        //
        // THE INPUT MOVES, which is the check a read-only routine
        // needs, and it was measured again for this port rather than
        // taken from the row it replaces: the compared calls include
        // $60A8 and $6C17, both with a nonzero fraction, so the window
        // is not one argument repeated. Shifting the blend by eleven
        // instead of ten fails it. (The earlier row's figure of 42
        // distinct answers over 60 calls is CARRIED, not re-measured -
        // the per-routine log keeps a summary, not the calls.)
        //
        // WHAT THIS WINDOW CANNOT REACH, since "60 calls agree" invites
        // the opposite reading. The two arguments above are entries 12
        // and 15, and the map puts the game's whole set at 4 through 20
        // - a band in the middle of a 25-entry table either way. The
        // row therefore says nothing about the ends, and the ends are
        // where this routine is easy to get wrong: the index shift is
        // LOGICAL, so $8000 belongs on entry 20 near the top rather
        // than far below the bottom, and an argument under $3000
        // indexes BACKWARD off the table, which the ROM does and no
        // port can. Those are groups B, D and the domain note in
        // tests/test_orient.c.
        "name": "1C61E",
        "control": 0x1C61E,
        // WATCHED AT THE PORT AND NOT THE SHIM, which costs nothing
        // today and is what keeps this row right tomorrow. Both call
        // sites, $1C125 and $1C3AF, are inside $1C014: that routine is
        // still Atari's, so every call arrives through rom3_1c61e and
        // either name would do. The moment $1C014 is substituted the
        // call goes C to C, the shim stops being entered, and a row
        // watching it would report zero calls while the lookup still
        // happened twice per orientation. $1B12A was watched the same
        // way for the same reason.
        //
        // THE PORT IS sis_sqrt AND TAKES ONE ARGUMENT, which is what
        // the row's `nargs` depends on. The retired port in old-ports/
        // took the value and a TABLE POINTER, and a row reading one
        // stack long against that signature would be reading the
        // table's address. There is no table argument now: the address
        // is a long immediate at $1C626 in the ROM and an array in the
        // port, so the value is the whole of the call.
        "watch": "sis_sqrt",
        "port": "sis_sqrt",
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": [],
        // First fire is frame 378, from the census.
        "warmup": 370,
        "answer": true
    },
    #{
        // $1A80A answers whether two boxes overlap. Two stack
        // arguments, both addresses the ROM hands over, and nothing
        // else: no context, no map cell, no written region.
        //
        // A PREDICATE NEEDS BOTH VERDICTS or it is vacuous in its own
        // particular way, so that was measured first: 60 calls from
        // frame 1018 gave 2 overlapping and 58 not. The yes is rare but
        // real, which is what stops a port that always answered no from
        // agreeing. The arguments move too, and those are compared
        // alongside the answer.
        //
        // WHICH PATHS IT COVERS, since the routine answers from five
        // separate returns and this row does not reach them all.
        // Breaking the SHALLOWEST yes - the one taken when the first
        // sum test passes and the second fails - fails 3 of 60.
        // Breaking the DEEPEST yes, past all six nested tests, passes
        // 60 of 60: the game's calls never get that far. So this entry
        // pins the shallow verdicts and says nothing about the rest,
        // which the host test covers instead.
        // WATCHED AT OUR OWN SYMBOL, not at the shim, because the two
        // callers reach the port by different roads. $18E6C is
        // substituted, so sis_mob_add calls sis_mob_precedes directly
        // and never touches the patched entry; $1A7A8 is NOT
        // substituted, so its call at $1A7E6 goes through that entry
        // and into rom3_1a80a. In the control both go through Atari's
        // entry, so only the port's own symbol corresponds to it call
        // for call. Watching the shim would miss every call the insert
        // makes. Climbing the call graph does this every time.
        //
        // THE NAMES HERE WERE STALE AND SAID THE OPPOSITE. This row
        // watched sis_boxover, a name that went to old-ports with the
        // first transcription, and the comment below it said $1A7A8 was
        // substituted. `make rom3` lists what actually is: ten
        // routines, and $1A7A8 is not among them.
        //
        // ARGUMENT 1 IS THE CALLER'S STACK BOX. sis_mob_add builds
        // it as a local, exactly as $18E6C does at `(-$E,A6)`, and a
        // C frame is not Atari's: the address comes out $10 lower
        // while all twelve bytes agree. So the pointer is masked and
        // the BYTES are compared in its place, which is the stronger
        // of the two checks - a wrong box would now fail where a
        // matching pointer would have passed.
        /* RETIRED FROM ab_sub, by the same drift that retired
         * $18DCA and for the same reason: the state it compares moves
         * every frame, so a run a frame off differs everywhere.
         * Measured by ab_cycles still. */
        "name": "1A80A",
        "control": 0x1A80A,
        "port": "sis_mob_precedes",
        "watch": "sis_mob_precedes",
        "nargs": 2,
        "stackargs": [1],
        "inputs": [],
        /* both boxes' twelve bytes, arg 1 standing in for its
           masked pointer */
        "before": [[0, 12], [1, 12]],
        "outputs": [],
        "after": [],
        // First fire is frame 1018, from the census.
        "abtest": false,
        "warmup": 1010,
        "answer": true
    },
    #{
        // $1A7A8, one gapped exchange pass over the display list.
        //
        // NOT AB-TESTABLE, and the reason is the sort's own shape: its
        // verdict depends on records TWO INDIRECTIONS away - queue byte,
        // then $1F0E2 entry, then the box words $1A80A reads - and no
        // [address, length] witness can follow a pointer. Our code is
        // faster, attract has nothing to resynchronize it, and by the
        // only frames where the list actually permutes the marble has
        // moved three units, so the two runs compare boxes three apart
        // and legitimately disagree at the touching boundary. An ab_sub
        // row here reports a port that is right as a port that is
        // wrong, so `abtest` is false and the row is carried for
        // ab_cycles alone.
        //
        // WHERE ITS CORRECTNESS IS CHECKED INSTEAD: the oracle_effects
        // row, which plants the call from the ROM's own snapshot so both
        // runs see the same two lists, and group K of
        // tests/test_setup.c for the terminator and bound cases the
        // board never reaches. The effects row is not thin: reversing
        // the sort fails 40 of its 40 probes.
        //
        // WATCHED AT OUR OWN SYMBOL for the usual reason - $26F3E is
        // Atari's and still enters the patched entry, so the shim would
        // do, but sis_mob_sortpass is the body and is what the cost
        // question is about.
        //
        // WHAT THIS ROW'S NUMBER IS AND IS NOT. It reads 189 against 233
        // on 12 of 12 calls with a spread of ZERO, which is the giveaway:
        // attract's list at this frame hits a terminator on the first
        // test, so all twelve are the same empty pass and the loop body
        // never runs. The planted row in cycles_planted.rhai prices a
        // pass that works, from frame 9100 of the movie, and reads 4261
        // against 5233. Both come to about 1.22x, which is how we know
        // the difference is in the body rather than the call boundary.
        //
        // WHERE THE BODY'S DIFFERENCE COMES FROM, named but not costed:
        // $1A7D8 and $1A7E2 each read a record pointer out of Atari's
        // table at $1F0E2 with one indexed move, where this port
        // computes `&sis_olist[i]` and pays a multiply by the 14-byte
        // stride, twice an iteration. Carrying that table as a C array
        // of 31 pointers is the available change and is NOT made here:
        // it is a layout decision about whether Atari's source declared
        // such an array, and 1.22x does not force it.
        "name": "1A7A8",
        "control": 0x1A7A8,
        "port": "sis_mob_sortpass",
        "watch": "sis_mob_sortpass",
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": [],
        "abtest": false,
        "warmup": 1010,
    },
    #{
        // $13ADE lays eight particles around a ring, 602 bytes of ROM
        // and the biggest routine substituted. That size is the point:
        // the call boundary that dominates the small routines is noise
        // against a body this large, so the ratio measures the port.
        //
        // All 40 calls from frame 604 changed the record, measured
        // before the shim, and the first shows the reseed slots.h
        // documents: a +$57 byte of $64 is a REQUEST rather than a
        // count, reseeding to $30 and decrementing to $2F.
        //
        // THE OUTPUT ARRAYS ARE CROSSED - accepted particles 0 to 3 go
        // to +$A4 and 4 upwards to +$38, the reverse of how the arrays
        // appear - so both are witnessed, and a port that wrote them
        // the obvious way round would differ immediately. The counter
        // at +$57 and the angle at +$2E come too, since the reseed
        // zeroes the angle and the answer is 1 only when the decrement
        // leaves zero.
        //
        // D0 was 0 on all 40 calls, because reaching 1 takes $30 of
        // them. It is a real return value so the comparison keeps it,
        // but the record is what carries the weight.
        /* RETIRED FROM ab_sub, by the same drift that retired
         * $18DCA and for the same reason. Measured by ab_cycles
         * still. */
        "name": "13ADE",
        "control": 0x13ADE,
        "port": "sis_ring_step",
        "nargs": 1,
        "inputs": [],
        /* the counter and angle going in, since the reseed reads them */
        "before": [[0, 1, 0x57], [0, 2, 0x2E]],
        /* The counter, the angle, and both crossed output arrays IN
         * FULL. Each array is four entries of six bytes - a tile word
         * then x then y - so it spans 24, and witnessing 16 left the
         * whole fourth entry of each unread: a port that placed the
         * last accepted particle wrongly would have agreed. +$A4's
         * 24 bytes stop at +$BB, immediately below the accumulator
         * $28608 reaches at +$BC, so neither array reads past itself. */
        "outputs": [[0, 1, 0x57], [0, 2, 0x2E],
                    [0, 24, 0x38], [0, 24, 0xA4]],
        "after": [],
        // First fire is frame 604, from the census.
        "abtest": false,
        /* OUR SYMBOL AND NOT THE SHIM. src/playerstate.c holds both
         * callers and reaches sis_ring_step as a plain C call, so
         * rom3_13ade is never entered and the default shim name would
         * report no calls at all. objdump shows 25 references to the
         * symbol, so it is a real call and the cost is a real one. */
        "watch": "sis_ring_step",
        "warmup": 600,
        "answer": true
    },
    #{
        // $1C014 rebuilds a marble's orientation from its velocity:
        // 1546 bytes, the biggest routine substituted, and the first
        // whose CONTEXT had never been wired anywhere - the host test
        // zeroes the struct and sets only `mem`, so sis_oritab,
        // sis_oribias and sis_level were all measured for this.
        //
        // MEASURED BEFORE THE SHIM, in attract and with no movie: 40
        // calls from frame 374, every one of them changed the region,
        // and all 40 post-call signatures are DISTINCT. A witness that
        // takes a different value on every call is the opposite of the
        // vacuous cases - there is nothing here to pass by accident.
        //
        // IT MUTATES WHAT IT IS HANDED, so the whole 72-byte region
        // comes in through `before` as well: the i<2 loop reads +$74,
        // +$84 and +$94 and writes them back, so the answer depends on
        // the state the routine found. Without that the comparison
        // cannot tell a wrong result from the right result to a
        // differently-phased input, which is $28C38's lesson.
        //
        // The +$CC pointer joins the signature rather than what it
        // points AT: the routine compares the long there against
        // $215C6 and $215EA to pick a scale, and the harness cannot
        // follow an indirection. A differing pointer still shows up.
        "name": "1C014",
        "control": 0x1C014,
        // WATCHED AT THE PORT, AND HERE IT IS NOT OPTIONAL. The default
        // is rom3_1c014, and watching that pairs the two runs on
        // DIFFERENT CALLS: one of this routine's three callers is
        // $259B4, which is our own sis_setup_level, and it reaches the
        // port as an ordinary C call without going near the shim. The
        // control run counts that call and the substituted run does not,
        // so every later call is off by one and all sixty differ.
        //
        // MEASURED, because the failure looks nothing like a pairing
        // bug from the summary line. The control run's first call left
        // the rose EXACTLY as sis_rose_seed writes it - $1000, $1000, 0,
        // $F000 and the rest, with z all zero - which is a stopped
        // marble on level 1 taking $1C092's branch straight to the
        // projection. That is the setup call. Ours had turned the rose
        // and stepped the cursor, because its first call was a later one
        // from $253EC. The frame headers said the same thing more
        // quietly: 60 calls by frame 494 against 496.
        "watch": "sis_orient",
        "port": "sis_orient",
        "nargs": 1,
        /* the word the ROM tests against 4 at $1C08C and $1C1BC */
        "inputs": [[AT.sis_level, 2]],
        /* the region it rewrites in place, then everything that
         * decides what it writes: the two velocity longs, the state
         * byte at +$58, the +$1A/+$CC pair behind the scale choice,
         * the +$CA cursor it advances, and the +$1E/+$20 bias */
        "before": [[0, 72, 0x74], [0, 4, 0x00], [0, 4, 0x04],
                   [0, 1, 0x58], [0, 1, 0x1A], [0, 4, 0xCC],
                   [0, 1, 0xCA], [0, 2, 0x1E], [0, 2, 0x20]],
        /* eight descriptors and four triplets, +$74 through +$BB, and
         * the cursor the routine steps on its way out */
        "outputs": [[0, 72, 0x74], [0, 1, 0xCA]],
        "after": [],
        // First fire is frame 374, measured in attract.
        "warmup": 370,
        //
        // TEETH, EACH WATCHED TO FAIL. Adding one to the derived sum at
        // $1C40E broke 59 of the 60 calls, the survivor being the stopped
        // one that never reaches the loop. Changing muls.w to mulu.w in
        // cpuops.h broke the same 59, which is the only check that
        // reaches that asm arm at all: it is compiled only for m68k, so
        // no host test can see it and the three host groups covering the
        // renormalize all pass with it inverted.
        //
        // No answer: $1C61C is a bare rts that sets nothing.
        "answer": false
    },
    #{
        // $1B12A fills a motion object's six box words from its kind
        // byte: nineteen kinds, each resolving a record through one of
        // Atari's seven pointer tables and reading a position, a mode
        // or a sprite frame out of it.
        //
        // WATCHED AT sis_mob_box, NOT AT THE SHIM, and that is what
        // makes the sequences correspond. $18E6C is substituted, so its
        // call to this routine goes C to C and never reaches
        // rom3_1b12a; the ROM's own callers still arrive through the
        // entry patch. Watching the port itself catches both, which is
        // what the control's single entry sees. A watch on the shim
        // would drop one caller from this side only, and ab_sub pairs
        // call N with call N, so the row would report a port bug it had
        // manufactured by comparing different events.
        //
        // THE WINDOW IS KIND $1, INDEX $0, on all 60 calls: the first
        // player slot, read through sis_extab_t1. That is narrow and is
        // said plainly rather than left for "60 calls agree" to imply
        // the whole dispatch. The other eighteen kinds are covered by
        // group M of tests/test_setup.c, which stages each table and
        // record in a host image, and by the effects row below.
        //
        // NARROW IS NOT VACUOUS, MEASURED BOTH WAYS. Reading the table
        // one entry past the index fails all 60. Freezing the box at
        // the first call's value fails 55 of 60: the marble moves
        // through the window and its two axes move by different
        // amounts - x reaches $91 while y is at $90, then $92 against
        // $91 - so a port that confused them fails here too.
        //
        // THE WARMUP IS 370 and both runs reach the window in step,
        // 60 calls apiece by frame 490: that much is measured here.
        // The rest of why it is 370 is CARRIED from the row this
        // replaced and not re-measured, because it is about attract
        // rather than about any port: 300 lands on the all-$7FFF sweep,
        // which reads no table at all, and the later windows that see
        // more kinds drift instead, since attract is free-running and
        // `before` cannot re-pair a routine whose inputs are in a
        // record it CHASES rather than one it is handed.
        //
        // ARGUMENT 0 IS A CALLER'S STACK BOX on the sis_mob_add path,
        // so the pointer is masked; the bytes at it are compared by
        // `before` and `outputs` below, which read through it.
        "name": "1B12A",
        "control": 0x1B12A,
        "watch": "sis_mob_box",
        "port": "sis_mob_box",
        "nargs": 1,
        "stackargs": [0],
        "inputs": [],
        /* the type and index bytes, which decide everything else */
        "before": [[0, 2, 0]],
        /* the six extent words, +2 through +$D */
        "outputs": [[0, 12, 2]],
        "after": [],
        "warmup": 370,
        // No answer: the ROM returns void.
        "answer": false
    },
    #{
        // $1C676, the presupport scan: the sixteen extent words at the
        // top of the cell block become eight direction codes and eight
        // heights in the display block, each height normalized against
        // the one at +$2A.
        //
        // A LEAF WITH NO ARGUMENTS AND NO ANSWER, which is as small as
        // a shim gets: Ghidra shows thirty-five absolute references and
        // no base register, so the two block addresses are the whole of
        // what the shim supplies and D0 carries nothing.
        //
        // EVERY INPUT IS NAMED because none of them is an argument. The
        // sixteen extent words decide all eight branches, and the two
        // sub-tiles at +$34 and +$36 scale every interpolation - those
        // are the cells $1BB50 WRITES, so this row and $1BB50's share a
        // pair of addresses from opposite ends. +$2A is the height the
        // final pass subtracts from all eight.
        //
        // THE WITNESS IS THE WHOLE WRITTEN BLOCK, +$00 through +$19:
        // the mask byte, the four direction codes a byte each at +$02
        // to +$08, and the eight height words at +$0A to +$18. Covering
        // every byte of it rather than the thirteen cells that change
        // is deliberate - the routine LEAVES A HEIGHT ALONE when its
        // branch does not fire, so a cell that did not change is part
        // of the answer, and the odd bytes beside the four codes are
        // never written at all, which a stray write would disturb.
        //
        // IN FOURS AND TWOS because `inputs` and `after` fold a spec's
        // bytes into one integer: a width of 32 overflows rhai's i64
        // and throws inside rd(). Four longs carry the eight heights,
        // eight carry the extent table.
        //
        // 1.12x, DOWN FROM 1.31x, measured 12/12 both ways: ROM 1029
        // cycles against 1355 when the normalization pass was a `for (o
        // = 0x0A; o <= 0x18; o += 2)` and 1155 once it became the eight
        // statements the ROM has. The loop cost 200 cycles a call and
        // the unroll costs 28 bytes of rom3. It was not written for
        // speed: the eight heights are eight VARIABLES, so there was no
        // array for the loop to walk, and $1C676 normalizes them at
        // $1CA66 to $1CAAE as eight `sub.w` against eight absolute
        // addresses. Modeling them correctly happened to be faster. A
        // later reading of 1.31x means somebody rolled it back up.
        "name": "1C676",
        "control": 0x1C676,
        /* WATCHED, NOT PORTED, since $121B8 was substituted: the shell
         * is C now and calls this directly, so rom3_1c676 is never
         * entered and a `port` row reports the substituted set as never
         * having reached it. */
        "watch": "sis_support_scan",
        "nargs": 0,
        // IT MUTATES ITS OWN OUTPUT, which is $28C38's lesson reached
        // from a different direction: the final pass is a read-modify-
        // write, `d[o] = d[o] - p94`, so a height whose branch did NOT
        // fire keeps what a PREVIOUS call left there and has p94 taken
        // off it again. The eight heights are therefore inputs as well
        // as outputs, and without them the comparison cannot tell a
        // wrong result from the right result to a differently-phased
        // input - which is what it reported, the control's call n
        // matching the substituted run's call n-1.
        // THE GRID BY ITS OWN NAME. These eight longs used to be
        // AT.sis_driverec + $118C through + $11A8, which is $401C28
        // reached by adding $118C to a record array that has nothing to
        // do with it. The cell has had a map row all along; the base
        // was arithmetic that happened to land right.
        "inputs": [[AT.sis_heightgrid, 4], [AT.sis_heightgrid + 4, 4],
                   [AT.sis_heightgrid + 8, 4], [AT.sis_heightgrid + 12, 4],
                   [AT.sis_heightgrid + 16, 4], [AT.sis_heightgrid + 20, 4],
                   [AT.sis_heightgrid + 24, 4], [AT.sis_heightgrid + 28, 4],
                   [AT.sis_norm, 2],
                   [AT.sis_sub_x, 2],
                   [AT.sis_sub_y, 2],
                   [AT.sis_height0, 4], [AT.sis_height2, 4],
                   [AT.sis_height4, 4], [AT.sis_height6, 4]],
        "outputs": [],
        "after": [[AT.sis_supmask, 2], [AT.sis_dir0, 2],
                  [AT.sis_dir1, 2], [AT.sis_dir2, 2],
                  [AT.sis_dir3, 2], [AT.sis_height0, 4],
                  [AT.sis_height2, 4], [AT.sis_height4, 4],
                  [AT.sis_height6, 4]],
        // WHAT THIS ROW DOES NOT PROVE, stated because a teeth test
        // said so. From frame 370 to 495, where these sixty calls land,
        // every one of the sixteen extent words is $4000 - later $3FEC
        // and $3FD3 - uniform within each group of four. All eight
        // branches compare two words of the SAME group, so none fires:
        // no mask bit is set, no direction code leaves zero, and no
        // height is written by a branch. The row passed with the first
        // direction block's comparison INVERTED and its increment
        // wrong, sixty calls agreeing on a port broken two ways.
        //
        // IT IS STILL WORTH HAVING, and it has teeth for what it does
        // cover: the normalization pass, which touches all eight
        // heights on every call, and the live contract - that the shim
        // is entered, that both block addresses are right, and that the
        // real game agrees. Inverting the `- p94` fails it at once.
        //
        // THE BRANCHES ARE COVERED ELSEWHERE, and better than any
        // window here could: diff_1c676.rhai stages the height grid
        // and drives 240 vectors from an LCG over the full signed word
        // range, asserting the mask, the five flag bytes and all eight
        // heights against the board. It catches both of the breaks this
        // row let through, and 26 of 28 besides, the other two being
        // refused by the compiler.
        //
        // AND THE FIVE CLEARS AT THE TOP were covered by NEITHER until
        // a teeth test said so. The differential zeroed the whole block
        // before each vector, so a port that never cleared the mask or
        // the four codes agreed on all 271; its V7 stages sentinels in
        // the five and a flat grid that fires no branch, which leaves
        // the clears as the only thing that can produce a zero.
        //
        // WARMUP 530 WAS TRIED, where the table takes the shape [$3FE8,
        // 0, 0, $3FE8, ...] and the branches do fire. It cannot be
        // used: by then the two runs are ONE CALL APART, the control's
        // call n reading exactly what the substituted run's call n-1
        // read. This routine chases state in fixed cells rather than
        // being handed it, so there is nothing for `before` to re-pair
        // - $1A7A8's lesson, reached from the other end.
        "warmup": 370,
        "answer": false
    },
    #{
        // $1CC62, the ground query: subtract one pair of extent words
        // from another, scale by the two sub-tile fractions, and hand
        // back a 16.16 height. 20 call sites, the most of anything
        // left, and ONE STACK ARGUMENT - the rebuild flag, read as a
        // byte.
        //
        // THE ANSWER MOVES: 120 calls from frame 370 gave 34 distinct
        // values of D0, and breaking the height arithmetic - a shift
        // of 15 where the ROM has 16 - fails this row at once. The
        // subtraction, both scales, the +$3A/+$3C writes and the
        // 16.16 packing are all covered.
        //
        // THE ARM SELECTION IS NOT, and a teeth test said so: the row
        // passes with the +$38 test INVERTED. The flag itself varies -
        // 0 on 46 of those calls and 1 on 74 - but the two arms
        // compute the SAME THING on this data. They read the extent
        // table at indices 2, 7, 8 and 13, and in attract it holds
        // four groups of four with the groups uniform, so c2c equals
        // c42 and c36 equals c38; arm A is (c38-c42, c36-c38) and arm
        // B is (c36-c2c, c2c-c42), which under that equality are the
        // same pair. A flag varying is not a branch being tested -
        // $1C676's lesson, arrived at from the other direction.
        //
        // REBUILD IS 0 ON EVERY ATTRACT CALL, so $1CABA never runs
        // here. It is wired in the shim regardless, because the ROM's
        // own callers pass 1 in a played game. THIS ROW DOES NOT COVER
        // IT.
        //
        // The inputs are the four corner words it reads, the flag, and
        // the two scales; the witness is the answer plus the two
        // gradients it writes at $4006A4 and $4006A6.
        //
        // THE FOUR WORDS ARE NAMED FOR WHAT THEY ARE NOW. They were
        // spelled `sis_driverec + $1190` and up, which lands on
        // $401C2C and is arithmetically right and wrong about the
        // object: those are corners 2, 7, 8 and 13 of sis_heightgrid,
        // not fields of the drive record 4,500 bytes earlier. The
        // addresses are unchanged; only their derivation is.
        /* RETIRED FROM ab_sub, and measured by ab_cycles still.
         * Re-substituting $1CC62 brought this row back after the ports
         * moved to old-ports/ and it came back red, 28 of 60 calls
         * differing. It is drift, and the run says so rather than
         * being assumed:
         *
         *   call 7  control $4000 $4000 $4000 $4000 $1 $50005 d0=$40000000
         *           ours    $4000 $4000 $4000 $4000 $1 $60006 d0=$40000000
         *   call 9  control $4000 $4000 $4000 $4000 $1 $60006 d0=$40000000
         *           ours    $4000 $4000 $4000 $4000 $1 $70007 d0=$40000000
         *
         * The four corner words agree, the flag agrees, the answer
         * agrees, and the only differing read is the packed sub-tile
         * pair - where OUR VALUE AT CALL 7 IS THE CONTROL'S AT CALL 9.
         * The two machines are one call apart, which is what 0.72x
         * buys over sixty calls with nothing in attract to resynchronize
         * them. Every difference here is the clock, not the port.
         *
         * WHAT COVERS IT INSTEAD is the $1CC62 row in
         * oracle_effects.rhai, which plants both calls from ONE
         * snapshot and so cannot drift, compares the answer as a long,
         * and is teeth-tested against five breaks this row never could
         * have caught - starting with the arm selection that the note
         * above admits is invisible here, and which the flat $4000
         * corners above show is still invisible. */
        "name": "1CC62",
        "control": 0x1CC62,
        "port": "sis_ground",
        "nargs": 1,
        "inputs": [[AT.sis_heightgrid + 4, 2], [AT.sis_heightgrid + 14, 2],
                   [AT.sis_heightgrid + 16, 2], [AT.sis_heightgrid + 26, 2],
                   [AT.sis_slope, 2],
                   [AT.sis_sub_x, 4]],
        "outputs": [],
        "after": [[AT.sis_gdelta_0, 4]],
        "abtest": false,
        "warmup": 370,
        /* UNREACHABLE SINCE $121B8 WAS SUBSTITUTED, measured rather
         * than assumed: a read watch on $1CC62 over frames 300-420 of
         * attract fires zero times now, where the shell's chain was
         * the only thing entering it. The cost moved to
         * cycles_planted.rhai, which plants the call and so does not
         * depend on the game entering it at all. */
        "unreachable": true,
        // D0 is the height, and it is the whole point of the routine.
        "answer": true
    },
    #{
        // $13334: publish a slot's request and the packed screen pair
        // it derives. One stack argument, the slot, and no answer.
        //
        // THE WITNESS IS MOSTLY AT THE ARGUMENT, which is what
        // `outputs` is for: +$42 takes the slot's +$3E, and +$4E takes
        // a packed pair built from +$0C, +$10, +$14 and the height
        // bias. Both are longs the routine computes rather than
        // copies, so a wrong half shows. The request cells and the two
        // publish words are fixed addresses, so they go in `after`.
        //
        // IT MUTATES WHAT IT IS HANDED - +$42 is written from +$3E and
        // +$4E is rebuilt every call - so the slot region comes in
        // through `before` as well. Without it a differently-phased
        // slot reads as a wrong answer, which is $28C38's lesson and
        // $1C676's both.
        //
        // WHAT IT COVERS IS THE REQUEST GATE, and it earned that: the
        // port compared the slot's +$3E POINTER against -1 where
        // $13344 compares the long it points AT, so the early exit
        // never ran. This row failed on its first call with the ROM
        // leaving the request cells alone and our port overwriting
        // them. The host test had the same misreading and passed.
        //
        // WHAT IT DOES NOT COVER is everything past that gate. All
        // nine calls here take the early exit, so the packed +$4E
        // pair is never recomputed - inverting its +$88 bias still
        // passes. Nor is $1D06A reached: sis_emitpen runs only when
        // the slot's +$1F is 6, and attract enters it zero times in
        // 40 tries from frame 360. Its thirteen tables were checked
        // against the ROM's own instructions instead, which is the
        // best available and is not a test.
        // WATCHED AT OUR OWN SYMBOL, since $13068 was substituted.
        // It calls $13334 twice, at $1328A and $132D2, and those
        // were the calls reaching this entry - rom3_13334 now runs
        // zero times while sis_pubreq still runs from inside our
        // own code. The control still watches Atari's entry, so the
        // two sequences correspond call for call. Climbing the call
        // graph does this every time.
        "name": "13334",
        "control": 0x13334,
        "watch": "sis_pubreq",
        "nargs": 1,
        "inputs": [[AT.sis_pub_x, 2],
                   [AT.sis_pub_y, 2],
                   [AT.sis_camtotal + 2, 2]],
        /* the slot bytes that decide the path, and the longs it packs
           from: +$0C through +$1F, then +$3E through +$51 */
        "before": [[0, 20, 0x0C], [0, 20, 0x3E]],
        "outputs": [[0, 20, 0x3E]],
        /* The two globals $13334 posts, each by its own name now that
           the map carries three rather than one 12-byte block. Both
           used to be reached off that block's base, the second as
           base + 4. Spelling the old key here, even in a comment,
           fails the map's own reader check - which is the point of it. */
        "after": [[AT.sis_draw_frame, 4], [AT.sis_draw_rec, 4],
                  [AT.sis_pub_x, 4]],
        "warmup": 370,
        "answer": false
    },
    #{
        // $28788: the vblank service, costed and not state-compared.
        //
        // NO ab_sub WITNESS IS POSSIBLE AND THE REASON IS WHAT THE
        // ROUTINE IS. check-sub needs a window both sides write that
        // VARIES, and this writes whatever a frame of the game writes:
        // seventeen callees, four video registers and most of the cart
        // RAM they touch. A window narrow enough to fold into ab_sub's
        // integer would name a few cells out of that and claim the rest
        // agreed. check-effects is barred for the matching reason, its
        // scan dropping any probe whose window crosses a frame when
        // this routine IS the frame boundary. The 63 vectors in
        // diff_28788 are the state coverage, and they are plantable
        // because a plant has no interrupt to cross.
        //
        // IT READ 1.16x UNTIL THE BIOS CALLS STOPPED GOING THROUGH THE
        // SHIM. Two of the nine are BIOS services Atari reaches with a
        // bare `jsr $148` and `jsr $15A`, and src/biosabi.S had to save
        // d2-d7/a2-a5 around each one because that is what it owes its
        // C caller. bios_perform0 says the same thing to the compiler
        // as a clobber list instead, and the two sites went from 6189
        // cycles to 5099: about 545 an invocation, nearly all of it the
        // two `movem.l` of ten longs. The function now saves that set
        // ONCE in its own prologue rather than three times a frame.
        //
        // 286 CYCLES UNDER THE ROM, so the rest of the port is faster
        // than Atari's rather than level with it. An earlier note here
        // claimed parity, which was arithmetic rather than measurement:
        // subtracting the gap from the total and calling the remainder
        // the ROM's own cost says nothing, the two being the same two
        // numbers. What the measurement supports is the saving.
        //
        // THE COST PAIRS CLEANLY THOUGH, which is what this row is for.
        // The vblank vector reaches it once a frame in both legs, so
        // call N is frame N on each side and there is no phase to
        // drift: the usual free-running hazard needs a routine whose
        // ENTRY depends on state, and this one's entry is the
        // interrupt.
        "abtest": false,
        "uncallable": true,
        "name": "10116",
        "control": 0x10116,
        "port": "sis_vblank_isr",
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": [],
        "warmup": 600,
        "answer": false
    },
    #{
        // $10116 is the VBLANK HANDLER ITSELF, and neither board gate
        // can take it, for two separate reasons either of which would
        // be enough.
        //
        // IT ENDS IN `rte`. Both ab_sub and check-effects PLANT a call:
        // they push a return address and let the routine come back
        // through `rts`. An `rte` pops a whole format-0 exception frame
        // instead, so a planted call either faults or returns to
        // whatever the status word and format word happened to be. The
        // differential stages that frame by hand, which is the only way
        // in, and is therefore the gate that covers this routine.
        //
        // AND ITS LOW-WATER MARK IS ALLOWED TO DIFFER. $400440 holds
        // the deepest SP ever seen; Atari pushes four longs by hand and
        // GCC's `interrupt_handler` pushes whatever our body clobbers,
        // so the two images record different numbers from the same
        // frame. That is not a divergence to be fixed: the cell is
        // written by this handler and by boot, and read by nothing but
        // this handler's own compare, so no behavior anywhere depends
        // on the figure. A write-comparing oracle would report it every
        // frame regardless, which is the second reason there is no row
        // here to report it.
        //
        // WHAT COVERS IT INSTEAD is diff_10116 at 16 vectors, including
        // a write watch that pins the acknowledge to $8A0000, the order
        // of the two pacer bumps against the service that reads them,
        // and the mark's comparison boundary measured against the
        // handler's own frame rather than against Atari's four longs.
        "abtest": false,
        "name": "28788",
        "control": 0x28788,
        // WATCHED, NOT SHIMMED, SINCE $10116 LANDED. The vblank handler
        // was this routine's only caller and is now our own C, which
        // calls sis_frame_service directly: rom3_28788's entry patch is
        // never taken any more and a `port` row here reported that the
        // substituted set never reached the shim. That is the same
        // collapse this routine caused in three rows below when it was
        // substituted, arriving one level up.
        "watch": "sis_frame_service",
        "nargs": 0,
        "inputs": [[AT.sis_frame_latch, 1], [AT.sis_pageword, 2]],
        "outputs": [],
        "after": [[AT.sis_pageword_live, 2], [AT.sis_deadman_stall, 1]],
        "warmup": 600,
        "answer": false
    },
    #{
        // $158CC: walk the two marble records and dispatch each.
        //
        // NO ARGUMENTS AT ALL, which the ROM says outright: $158D0 is
        // `move.l #$004009A4,D3` for the base, $158DA `moveq 0x7c,D0`
        // for the stride and $158EA `cmpi.b #0x2,D2b` for the count.
        // Everything it needs it holds; the shim supplies the context
        // and no address.
        //
        // THE WARMUP IS THE WHOLE POINT OF THIS ROW. Both records are
        // status 0 for the first two thousand frames, and $158F6
        // returns at $15900 on a dead record, so a row warmed anywhere
        // before 2032 compares two runs that both do NOTHING twice a
        // call and passes whatever the port says. Watches on the two
        // status bytes over frames 0 to 6000 of plain attract put
        // record 1 live from 2032 to 2651 and record 0 from 2619 to
        // 3469, so 2600 lands the calls where BOTH are live and the
        // dispatcher runs its body.
        //
        // THE WITNESS IS BOTH RECORDS WHOLE, read before and after,
        // because the dispatcher mutates what it walks - syncpos and
        // the mover rewrite the position and velocity longs in place.
        // Without the `inputs` side a differently-phased record reads
        // as a wrong answer, which is $28C38's lesson and $1C676's.
        //
        // NOT AB-TESTABLE, AND THE ROW PROVED IT RATHER THAN ASSUMING
        // IT. Written as a full ab_sub row first, warmed to 2600, it
        // failed on all twelve calls - and the shape was drift, not a
        // wrong answer. Record 0 read all zeros on BOTH sides, being
        // dead until 2619, while record 1 differed everywhere: the
        // control's marble moves across the calls ($b3b791, $b48595,
        // $b57acd, $b6947a) where ours sits frozen at $1440000 with
        // +$6C stuck at $ffff against the control's 0. Two machines in
        // different states.
        //
        // THAT IS STRUCTURAL FOR THIS PAIR. The records do not go live
        // until frame 2032, and ab_sub pairs two free-running attracts
        // by call index: $15D10 carries `abtest: false` for the same
        // reason at frame 2284, and this is 2032 at best. The cost
        // reading survives - drift that shifts WHEN a routine runs is
        // survivable for cost - and the BOARD oracle moves to
        // check-effects, which plants the call from the ROM's own
        // snapshot so both runs see identical input by construction.
        //
        // THE DECLINED SHELL WAS AN OPEN QUESTION AND THE EFFECTS ROW
        // ANSWERED IT. board_158cc declined `.shell`, and a live record
        // on the fall-through path reaches $01598C, the `jsr $121B8`
        // inside $158F6 - a breakpoint there stops in frame 2621 with
        // A2 at $4009A4. The worry was that the deep record fields
        // would diverge for that reason rather than a port bug, and
        // this row said not to widen a window to make it pass. It did
        // not need widening: with the routine substituted the
        // oracle_effects row reports 60 probes agreeing on every write
        // below the stack floor. project-sisyphus-7jin stays open on
        // its own merits, the thirty-three fields still being unwired,
        // but nothing here is waiting on it.
        "abtest": false,
        "name": "158CC",
        "control": 0x158CC,
        // THE NAME WOKE UP STALE. sis_158cc was the old transcription
        // and left with it; the routine is written from the ROM now and
        // the port is sis_marble_walk. A dormant row keeps whichever
        // name it was written against, and a wrong one reports nothing
        // rather than failing until the routine is substituted again.
        //
        // AND IT IS A `watch`, FOR THE REASON THE $158F6 ROW BELOW
        // GIVES ABOUT ITSELF. This routine's only call site is $10FCE's
        // fourth, which is sis_frame_drive in C, so the caller reaches
        // sis_marble_walk directly and the entry patch at $158CC is
        // never taken. A `port` row watches that patch and reported
        // "not reached" at this warmup, which is what a dead shim
        // wrapper looks like rather than a warmup that is too early.
        "watch": "sis_marble_walk",
        "nargs": 0,
        "inputs": [[AT.sis_marbrec, 4], [AT.sis_marbrec + 0x04, 4],
                   [AT.sis_marbrec + 0x0C, 4], [AT.sis_marbrec + 0x10, 4],
                   [AT.sis_marbrec + 0x14, 4], [AT.sis_marbrec + 0x18, 4],
                   [AT.sis_marbrec + 0x1A, 2], [AT.sis_marbrec + 0x6C, 2],
                   [AT.sis_marbrec + 0x7C, 4], [AT.sis_marbrec + 0x80, 4],
                   [AT.sis_marbrec + 0x88, 4], [AT.sis_marbrec + 0x8C, 4],
                   [AT.sis_marbrec + 0x90, 4], [AT.sis_marbrec + 0x94, 4],
                   [AT.sis_marbrec + 0x96, 2], [AT.sis_marbrec + 0xE8, 2]],
        "outputs": [],
        "after": [[AT.sis_marbrec, 4], [AT.sis_marbrec + 0x04, 4],
                  [AT.sis_marbrec + 0x0C, 4], [AT.sis_marbrec + 0x10, 4],
                  [AT.sis_marbrec + 0x14, 4], [AT.sis_marbrec + 0x18, 4],
                  [AT.sis_marbrec + 0x1A, 2], [AT.sis_marbrec + 0x6C, 2],
                  [AT.sis_marbrec + 0x7C, 4], [AT.sis_marbrec + 0x80, 4],
                  [AT.sis_marbrec + 0x88, 4], [AT.sis_marbrec + 0x8C, 4],
                  [AT.sis_marbrec + 0x90, 4], [AT.sis_marbrec + 0x94, 4],
                  [AT.sis_marbrec + 0x96, 2], [AT.sis_marbrec + 0xE8, 2]],
        "warmup": 2600,
        "answer": false
    },
    #{
        // $158F6: the marble slot dispatcher, one record a call.
        //
        // WATCHED AT OUR OWN SYMBOL, because $158CC is substituted and
        // is this routine's ONLY caller - the census counts 6357 calls
        // here against 3179 there, which is exactly two records a walk.
        // So the entry patch at $158F6 is never reached from the game
        // and a `port` row would report nothing; the control still
        // watches Atari's entry, so the two sequences correspond call
        // for call.
        //
        // ONE STACK ARGUMENT, the record: $158F8 is
        // `movea.l (0x8,SP),A2` after one pushed long. The `flag` the
        // port takes third is not an argument at all - the ROM pushes
        // only the slot and $1B9CC reads the leftover stack word, which
        // on this path is the pointer $158CC pushed, low byte $A4 or
        // $20. See the shim in rom3.c.
        //
        // SAME WARMUP AND THE SAME REASON as $158CC above: before frame
        // 2032 every call returns at $15900 on a dead record and the
        // row cannot fail. And `abtest: false` for $158CC's reason too,
        // which is the same machine drifting - see that row.
        // THE COST HEADLINE IS BIMODAL AND 1.00x MEANS DEAD, not
        // equal: the walk hands over one live record and one dead one
        // per pass, so six of the twelve calls cost 69 cycles and six
        // cost about 19,800, and the median of that set is 69. The
        // live pairs read 0.95x, our port being slightly ahead. Read
        // the `spread` and the per-call arrays in build/cycles rather
        // than the headline for this row.
        "abtest": false,
        "name": "158F6",
        "control": 0x158F6,
        "watch": "sis_marble_dispatch",
        "nargs": 1,
        "inputs": [],
        /* THE FIELDS, NOT THE RECORD. These were [[0, 0x7C]] on both
           sides while the row was dormant, and a window that wide
           cannot be read at all: ab_sub folds a window into one
           integer byte by byte, so anything past eight bytes
           overflows the multiply and the gate dies rather than
           failing. Whoever flips `abtest` back on gets a working row
           this way. The two countdowns and the mode are what this
           routine writes itself; the rest of the record is its
           callees' and is covered by make check-effects. */
        "before": [[0x18, 2], [0x56, 1], [0x6C, 2]],
        "outputs": [[0x18, 2], [0x56, 1], [0x6C, 2]],
        "after": [],
        "warmup": 2600,
        "answer": false
    },
    #{
        // $261BC: rescale a slot's velocity pair against a threshold,
        // and on a PLAYER slot bleed the scaled speed into the +$C4
        // counter. Two stack arguments, no answer.
        //
        // LEAF-COMPLETE rather than a leaf: its one callee is $28608,
        // substituted already, so this adds only itself to the board.
        // That is the check worth making now - a leaf is rare this
        // far in, but a closure already on hardware is as good.
        //
        // THE WITNESS IS THE SLOT ITSELF: +$00 and +$04 are the two
        // velocity longs it rewrites when the threshold bites, and
        // +$C4 is the counter. All three are at the argument, so
        // `outputs` sees them, and `before` brings them in because
        // the routine reads what it is about to overwrite - +$C4 is
        // accumulated INTO rather than assigned.
        //
        // +$1A is in `before` too: $26196 reads it to pick the
        // threshold it passes here, so it is part of why a given call
        // scaled or did not.
        "name": "261BC",
        "control": 0x261BC,
        // WATCHED AT OUR OWN SYMBOL as of $26196's substitution, which
        // took this shim off the board: $26196 is this routine's ONLY
        // caller - one xref, from $261B2 - so with its entry patched
        // our side reaches sis_rescale as a direct call and rom3_261bc
        // is entered zero times. The control still watches Atari's
        // $261BC, so the two sequences correspond call for call. Same
        // move $1ABD4 and $28608 needed. CLIMBING THE CALL GRAPH DOES
        // THIS EVERY TIME.
        //
        // NARGS DROPS TO 1 WITH THE WATCH, and that is not cosmetic.
        // sis_rescale's frame is (slot, curve, primary, thresh, flag),
        // so only argument 0 lines up with the ROM's (slot, thresh);
        // reading a second long here would compare Atari's threshold
        // against our curve address and fail a correct port. The
        // threshold is still witnessed, through the outputs it changes
        // and through +$1A in `before`, which is what selects it.
        "watch": "sis_rescale",
        "nargs": 1,
        "inputs": [],
        /* the two velocity longs, the mode byte, and the counter */
        "before": [[0, 8, 0], [0, 2, 0x1A], [0, 2, 0xC4]],
        "outputs": [[0, 8, 0], [0, 2, 0xC4]],
        "after": [],
        "warmup": 370,
        "answer": false
    },
    #{
        // $1A668: decode one tile's 36 words out of a packed bitstream.
        // Three stack arguments - dest, bits, pen - and no answer.
        //
        // A TRUE LEAF, which is rare this far in, and the first row
        // whose destination is VIDEO RAM: $16F6C walks D4 from $A00006
        // to $A01FFF in $80 steps, so every call writes 72 bytes
        // straight into the playfield.
        //
        // THE WITNESS IS THE DESTINATION, all 36 words of it, through
        // `outputs` at argument 0 - the whole of what the routine does.
        // Nothing is sampled and nothing is spread, because the write
        // is exactly the thing being compared: 72 bytes per call, 32
        // calls, and the first wrong word fails.
        //
        // `before` TAKES THE TWO STREAMS BECAUSE PHASE IS THE RISK
        // here. Each call gets a different dest, bitstream and pen
        // base, so two runs that have drifted by one call would be
        // comparing a correct decode of the WRONG tile against a
        // correct decode of the right one. Eight bytes of each stream
        // on the way in says the two runs are looking at the same
        // tile; the dest words then say they decoded it the same.
        //
        // WHAT THIS ROW ACTUALLY SETTLES. The port threads the pen
        // accumulator through `int *d6` - the ROM's D6 - and the shim
        // starts it at zero. The ROM SAVES AND RESTORES D6 across the
        // call and $16F6C never writes it, so Atari's decoder reads
        // whatever an ancestor left in the register. The two agree only
        // if every stream sets the accumulator through a literal before
        // any run reads it. Our port asserts that; diff_1a668 assumes
        // it on streams the port chose. 32 of the game's own streams
        // are the first real test of it, and a disagreement on word 0
        // of any call is what a counterexample looks like.
        // WATCH AND NOT PORT, for the reason $283C2 above gives. Both
        // callers are ours now - sis_paint_rows and sis_upload's $19 arm,
        // both in src/upload.c - so our C reaches the decoder directly
        // and the patched entry is never executed. A `port` row here
        // would watch rom3_1a668 and report the routine as never
        // reached.
        // ARGUMENT 2 IS A RELOCATED BASE, NOT A STACK FRAME, and it is
        // masked for the same reason: the pointer differs by a fixed
        // amount while every byte behind it agrees. Atari passes
        // $2BE18, our callers pass sis_tile_pens at $42220 - the same
        // 202 bytes, transcribed into ROM3 so nothing reads the
        // cartridge for them. The `before` spec below already reads
        // eight bytes of that stream, so masking the pointer moves the
        // comparison onto the DATA rather than dropping it: all 32
        // calls matched on $24 $00 $24 $10 $24 $20 $24 $30 and on
        // wrote=88B while only the base differed.
        "name": "1A668",
        "control": 0x1A668,
        "watch": "sis_decode_tile",
        "nargs": 3,
        "stackargs": [2],
        "inputs": [],
        /* the head of the bitstream and of the pen stream: a phase
           check, not an effect - the routine writes neither */
        "before": [[1, 8, 0], [2, 8, 0]],
        /* The 36 decoded words, AND EIGHT PAST THEM. The ROM tests its
           bound - `cmpa.l A4,A2` against dest+$48 - only between codes,
           never inside a run, so a code that starts at word 35 writes
           up to seven words beyond the tile. Our port overshoots the
           same way, writing through `dest[i++]` in the inner loop with
           no check of its own. $48 alone cannot see whether the two
           overshoot alike; this can. The words between $48 and $58 are
           untouched by any other call - the next dest is +$80 - so both
           runs reach them with the same history. */
        "outputs": [[0, 0x58, 0]],
        "after": [],
        // 360 AND NOT 370, AND THE TEN FRAMES ARE THE WHOLE ROW.
        // sis_paint_rows makes all 32 of these calls inside ONE frame,
        // and our substituted callers reach it at frame 369 where
        // Atari's reach it at 373. A warmup of 370 therefore lands
        // BEFORE the ROM's paint and INSIDE ours, so the two legs
        // caught different rows - the ROM's row 0 against our row 19 -
        // and reported 1.32x for a routine that is faster on every
        // call. Measured 2026-12-29 at 360, which is before both:
        // row 0 is 3537 cycles against our 3531, row 1 4301 against
        // 4261, row 2 4325 against 4285, row 3 5099 against 5025.
        //
        // `before` COULD NOT CATCH IT, which is why this is a comment
        // and not a one-word fix. It compares eight bytes of each
        // stream, and the bitstream is inside the Slapstic window:
        // every row reads $FF there, so the phase check matched at any
        // row. A stream that cannot vary cannot witness phase.
        "warmup": 360,
        "answer": false
    },
    #{
        // $177F8, THE GROUND PROBE: answer a lane and row's height, or
        // zero where there is nothing to stand on. Three stack
        // arguments - lane, row, direction - of which the routine reads
        // only the low words.
        //
        // A TRUE LEAF that calls nothing at all, and the first row
        // whose ONLY witness is the answer: it writes not one byte, so
        // `outputs` and `after` have nothing to name. If the answer
        // cannot be compared this row cannot exist.
        //
        // THE ANSWER IS A WORD AND THE HARNESS READS A LONG, which
        // turned out fine but not for a reason worth relying on.
        // $1C61E ends `move.w D1w,D0w; ext.l D0` and hands back a clean
        // long; $177F8 does not - every operation in its body is word
        // wide and the last is `add.w (A1,D2w),D0w`, so D0's upper half
        // is whatever the CALLER had. Only the early return, `moveq
        // #0,D0` at $1780C, defines all 32 bits. Our shim ends `ext.l
        // %d0`, and all 60 calls agree anyway: the live answers are
        // small and non-negative, so both halves are zero either way. A
        // routine here whose answer went NEGATIVE would need the
        // harness to compare a word.
        //
        // WHAT THE TEETH ACTUALLY REACH, measured by breaking each path
        // rather than assumed from the listing. Ten breaks, four
        // caught:
        //   map read as a table base, not dereferenced  60 of 60
        //   height bias -$40 becomes -$3F               60 of 60
        //   odd-lane row adjust +$14 not +$16           12 of 60
        //   corner mask index off by one entry           1 of 60
        // The 60-of-60 on `map` is the point of this row: $40065A is
        // the cell whose misreading as a table base took out a class of
        // enemies, and the real game now says our dereference is right.
        //
        // THOSE FOUR COUNTS WERE MEASURED AGAINST sis_177f8, the port
        // this row was written for, which is in old-ports/ now. They are
        // kept because what they measure is attract's DATA rather than
        // either port - which arms sixty live calls enter is a fact
        // about the game - but they are not this port's teeth and must
        // not be read as them. sis_height's own are recorded twice: ten
        // breaks against the host groups in tests/test_heightfield.c,
        // all ten caught, and ten against the planted row in
        // oracle_effects.rhai, six caught with the four it misses named
        // there.
        //
        // AND WHAT THEY DO NOT REACH, which is most of the routine:
        // the early gate's boundary (no call has lane exactly at the
        // bound), the redirect arm ($800 set), the drop-table arm (the
        // corner mask always matches), and the whole corner-PAIR arm -
        // so `desc`'s second dereference and the max-of-two-bytes are
        // both unwitnessed here, even though `desc` is the same double
        // indirection $13334's +$3E had.
        //   The lane word at the end is reached but cannot be WITNESSED:
        // sis_refs reads $0080 five times then $4000 repeating, so
        // indexing it one word off lands on an equal value. Uniform
        // data, not a missing path.
        //
        // sis_probebias reads ZERO all through attract, so every live
        // call arrives unbiased in both direction and column and the
        // four-way fan-out is reached only through `dir`.
        //
        // `lane` AND `row` HERE ARE THE PORT'S `row` AND `col`. This
        // row's prose predates the port and calls the first argument the
        // lane and the second the row; $17806 bounds the first against
        // the level header's row count and $17828 halves the second to
        // reach a column pair, so the port names them row and column.
        // The map's sis_probebias cell had the same pair the same way
        // round and was corrected with the port.
        // NO LIVE CALL REACHES THIS ENTRY ANY MORE, which is a
        // consequence of substituting the only caller: sis_sight calls
        // sis_height directly, so the ROM address is entered by nothing
        // and ab_cycles reports "not reached" rather than a ratio. The
        // sixty calls the prose above measures were calls to ATARI'S
        // $264AA, back when ours was the only port of the two.
        //
        // THE SUB ROW STILL WORKS and this flag is only about the cycle
        // gate: ab_sub plants its own call rather than waiting for one,
        // so it compares the two bodies on live state regardless. The
        // cost is measured by cycles_planted.rhai, which exists for
        // exactly this.
        "unreachable": true,
        "name": "177F8",
        "control": 0x177F8,
        "port": "sis_height",
        "nargs": 3,
        /* The two cells the answer turns on that are not arguments: the
           level-record pointer it dereferences twice, and the bias that
           picks the direction. */
        "inputs": [[AT.sis_lvlrec, 4], [AT.sis_probebias, 4]],
        "before": [],
        "outputs": [],
        "after": [],
        "warmup": 370,
        "answer": true
    },
        // $1CABA: rebuild the four corner extents over the terrain
        // tables. NO ARGUMENTS and no answer - every address in it is
        // an immediate, so there is nothing on the frame to read.
        //
        // WHY THIS ONE MATTERS MORE THAN ITS SIZE. $1CC62's row wires
        // sis_rcaba and never runs it: rebuild is 0 on all 120 attract
        // calls, so until this row the routine had never executed in
        // the compared window at all. It is also the routine whose
        // `t65a` was read as a table base when $40065A holds a POINTER,
        // which cost a class of enemies that only showed up on level 2.
        // That fix has been guarded by a host fixture and nothing else,
        // and a fixture written from the port is what agreed with the
        // bug the first time.
        //
        // THE WITNESS IS THE 32 BYTES IT WRITES, derived from the step
        // table rather than sampled. The out pointer starts at .outb -
        // sis_cells + $118C, $401C28 - and advances by the third word
        // of each step triple plus 8: +16, -8, +16. So the four passes
        // write $401C28, $401C38, $401C30 and $401C40, four words
        // apiece, covering $401C28 to $401C47 exactly. Read live at
        // frame 703 it holds $3FE8 sixteen times with zeros starting at
        // $401C48, which is the same span from the other direction.
        //
        // THE OVER-WRITE GUARD GOES BELOW THE SPAN, NOT ABOVE IT, and
        // that cost a wrong answer first. `sis_cells + $11AC` is
        // $401C48, one past the cell block - and the four bytes there
        // are a gap between Atari's RAM and sis_work_free at $401C4C,
        // where OUR OWN writable state lives. All 60 calls "differed"
        // on it, $0 against $08000000, while the eight real longs
        // agreed every time: the substituted run executes our code and
        // the control loads rom3.bin without ever jumping into it, so
        // that address cannot be compared at all. What touches the gap
        // is still unidentified; the point is that nothing above
        // $401C47 is Atari's to witness. The guard is therefore the
        // long BELOW the span, which catches a rebuild walking
        // backwards and is inside the block.
        //
        // AND IT IS NOT A CLEAR-OVER-ZERO WINDOW, checked before the
        // row was written: s comes out 39 from $400696 = 35 and
        // $400698 = 24, against an smax of 160 read through the level
        // record at $2BEE2 + $18 - so the computed arm runs, not the
        // four-zero arm the out-of-range branch takes.
        //
        // WHAT THE TEETH REACH. Fifteen breaks, six caught:
        //   t65a read as a table base, not dereferenced  60 of 60
        //   flat arm's -$40 height bias                  60 of 60
        //   flat arm dropping the a4 lane word           60 of 60
        //   flat arm writing 3 of its 4 words            60 of 60
        //   the out advance, +6 instead of +8            60 of 60
        //   odd-row adjust +$14 not +$16                 51 of 60
        // The first is why this row exists.
        //
        // ONE ARM OF FOUR IS LIVE, and knowing which took a second
        // pass. Every witnessed long reads $40004000 - sixteen equal
        // words - which is the FLAT arm, w at or above $F000, giving
        // all four corners one value. The corner-select arm ($1000 to
        // $EFFF) and the byte-probe arm (under $800) are both unreached
        // and so is the w==0 arm, which means `pi`'s second dereference
        // and the drop-table sentinel have no witness here. A first set
        // of breaks aimed at the corner-select arm all PASSED and read
        // as "not reached" until the uniform output said which arm to
        // aim at instead.
        // AND THE ROW RETIRED WHEN $1BAB2 MIGRATED. Everything above
        // is what it measured and what the teeth found while it ran;
        // it is kept because the arm analysis is the expensive part
        // and the next instrument for this routine starts from it.
        //
        // $1CABA HAS EXACTLY TWO CALLERS, $1BAB2 and $1CC62, and both
        // are substituted now - $1CC62 already was, $1BAB2 joined it.
        // So in ROM3 the rebuild is a direct C call from inside the
        // image and rom3_1caba is never entered, which is what ab_sub
        // reports. docs/board-instruments.md has the general case
        // under "Why ab_sub rows retire".
        //
        // WHAT COVERS IT NOW: the $1BAB2 row, whose witnessed cells
        // move only when this routine runs, and diff_1cc62.rhai,
        // which plants the other caller with rebuild set. The host
        // vectors cover the four arms.
        /* The row stood here, witnessing the two extent words s is
           built from plus the level record pointer, and the whole
           written span from sis_cells + $1188 as nine longs. */
    #{
        // $28468: the diagnostic mode's input handler, and THE ONLY ROW
        // DRIVEN BY A RECORDING. It is entered in no other session -
        // 40-plus times from frame 47 of the diag movie, never in
        // attract, the two-player game or the recorded game - because
        // the cartridge header vectors it at $10042, two below the
        // self-test hook, and the diagonal it builds out of two
        // trackball deltas moves the operator menu's cursor. The port
        // calls it the tilt accumulator; the census disagrees.
        //
        // A MENU MOVIE REPLAYS ON BOTH BUILDS AND A PLAYED ONE DOES
        // NOT, which is the whole reason this row exists where
        // $1216A's could not. Replay is open-loop and our routines cost
        // different cycles, so a game with a marble in motion diverges
        // - $1216A's row had the control reach it 60 times and the
        // substituted run never. A menu reads its controls but its
        // state machine is a cursor rather than physics, so nothing
        // amplifies the drift. All 60 calls agree.
        //
        // THE ANSWER CARRIES MOST OF THE WITNESS. The flag word is
        // built by CLEARING bits of $F003.
        //
        // IT DOES GO NEGATIVE AND THIS ROW SAID IT DOES NOT. Bit 15 is
        // SET in the seed, so $F003 is -4093 as an int16 - objdump
        // prints $284A0 as `movew #-4093,%d5` - and $28576's `ext.l`
        // carries that into the answer as $FFFFF003. Only a call that
        // clears bit 15, which is the second accumulator wrapping UP,
        // comes back positive. The old port's note carried the same
        // claim and its code sign-extended anyway.
        // The two accumulators it moves are NOT its own - they are
        // sis_gdelta_0 and sis_gdelta_1, which $1CC62 is handed as g6a4
        // and g6a6 - so they are witnessed knowing that another
        // routine's churn can appear there too.
        //
        // THE WARMUP IS 3200 BECAUSE THE WINDOW IS THE TEST. At 40 the
        // row collected its sixty calls from frame 47 - during the
        // boot, before the operator touches anything - and
        // sis_effortpair read $0 on every one of them, so both deltas
        // were zero and the rotation, the snap and the wrap were
        // no-ops. Four of ten breaks were caught and it looked as
        // though the trackball half of this routine was dead in the
        // menu. It is not: the buttons step from screen to screen and
        // the trackball works within one, and at 3200 the movie is
        // navigating rather than booting.
        //
        // WHAT THE TEETH REACH AT 3200. Ten breaks, eight caught:
        //   flag seed $F003 to $F001          60 of 60
        //   rotation, d1 dropping the db term 60 of 60
        //   rotation, d2's sign swapped       60 of 60
        //   the snap zeroing the wrong side   60 of 60
        //   the snap's doubling test inverted 60 of 60
        //   the clamp on w1 skipped           60 of 60
        //   the debounce not run at all       60 of 60
        //   fold bit 0 not tested              8 of 60
        // Still unreached: fold bit 1, and the two wraps' bit pairs,
        // which only move when an accumulator passes +-$18. Those rest
        // on diff_28468 and the host tests.
        "name": "28468",
        "control": 0x28468,
        "port": "sis_diag_input",
        "nargs": 0,
        "inputs": [[AT.sis_effortpair, 4],
                   [AT.sis_inputdbnc + 2, 2]],
        "before": [],
        "outputs": [],
        /* the pair it accumulates into, which live inside another
           routine's record, and the debounce state it folds */
        "after": [[AT.sis_gdelta_0, 4],
                  [AT.sis_inputdbnc, 6]],
        "warmup": 3200,
        "movie": "diag",
        "answer": true
    },
    #{
        // $26196: pick the damping threshold and tail into $261BC.
        // Eleven instructions - a byte test at the slot's +$1A, $40000
        // or $50000, and a jsr - so what this row adds over $261BC's is
        // exactly the SELECTION, and the witness has to be able to see
        // which arm ran.
        //
        // LEAF-COMPLETE: its only callee is $261BC, substituted since
        // 3d93c9b, so nothing new reaches hardware here. The other side
        // of that is this routine being $261BC's only caller, which is
        // why that row now watches sis_rescale.
        //
        // THE WITNESSES ARE $261BC'S, because the writes are all its:
        // the two velocity longs at +$00, the counter at +$C4, and +$1A
        // in `before` because it is what the threshold is chosen by.
        //
        // AND THE SELECTION IS NOT WITNESSED, which is the honest size
        // of this row. Four breaks on it - the thresholds swapped,
        // forced low, forced high, and the selector byte read at +$1B
        // instead of +$1A - ALL PASS on the 60 calls here. Forcing
        // either constant passing is the proof: the output does not
        // depend on which threshold was chosen, because no speed in
        // this window lands in the $40000 to $50000 band where the two
        // disagree. Uniform input again, in $1A7A8's idiom.
        //
        // A LATER WARMUP DOES NOT FIX IT. At 1500 the row finds no
        // calls at all - the control never reaches $26196 - so there is
        // no window in attract that both enters this routine and feeds
        // it a speed between the thresholds.
        //
        // What the row does hold is the redirect's liveness and the
        // slot pass-through, which is real but is not the selection.
        // The scaling itself is $261BC's row, teeth-tested there.
        // WATCHED AT OUR OWN SYMBOL, since $1815A was substituted
        // and dampens the slot on its way out. rom3_26196 runs zero
        // times now while sis_dampen still runs from inside our own
        // chaser. The arguments line up without help: sis_dampen
        // takes the slot and so does the ROM, and on a board the
        // pointer's value IS the address.
        // $182BA, THE VELOCITY MOVER, whose own callee $26196 has the
        // row below. $15DB6 runs first on both legs and decides what
        // the chase leaves behind, so the two records arrive at the
        // steering holding real state and this row compares the arms
        // the game takes rather than the ones diff_182ba stages. IT
        // USED TO BE ATARI'S $15DB6 ON BOTH LEGS, which is no longer
        // true: ours runs under the patch, and what keeps the records
        // paired is diff_15db6's 20 vectors rather than one shared
        // implementation.
        //
        // THE WINDOW IS THE VELOCITY PAIR AND THE SPEED, which is
        // every long the routine writes except vel_z. ab_sub folds a
        // window byte by byte into one integer, so a window past
        // eight bytes overflows the multiply: vel_z gets its own
        // range rather than being reached by widening this one.
        // AND IT IS WATCHED RATHER THAN ENTERED. $158F6 is substituted
        // too and calls this port directly, so the shim at the entry
        // patch is reached by nothing but a planted call: a row that
        // broke on rom3_182ba would wait for a call the game no longer
        // makes.
        "name": "182BA",
        "control": 0x182BA,
        "watch": "sis_roll_steer",
        "nargs": 1,
        "inputs": [],
        "before": [[0, 8, 0], [0, 4, 8], [0, 4, 0x68], [0, 2, 0x1A]],
        "outputs": [[0, 8, 0], [0, 4, 8], [0, 4, 0x68]],
        "after": [],
        "warmup": 2000,
        "answer": false
    },
    #{
        "name": "26196",
        "control": 0x26196,
        "watch": "sis_dampen",
        "nargs": 1,
        "inputs": [],
        /* the velocity pair, the byte that picks the threshold, and the
           counter the scaled speed bleeds into */
        "before": [[0, 8, 0], [0, 2, 0x1A], [0, 2, 0xC4]],
        "outputs": [[0, 8, 0], [0, 2, 0xC4]],
        "after": [],
        "warmup": 370,
        "answer": false
    },
    #{
        // $28DEA, THE FRAME PACER: clear the VBLANK tick, spin until
        // the interrupt returns it, bump the heartbeat. Five
        // instructions, no arguments, no answer - and SEVENTEEN call
        // sites, the widest reach of anything left, entered 79 times in
        // attract from frame 246.
        //
        // THE FIRST SUBSTITUTED ROUTINE THAT SPINS, which changes what
        // the two measurements mean. Its cycle ratio reports where in
        // the frame each call landed rather than anything about the
        // code, because the spin swallows the difference - which is
        // also why the shim's wrapper is free here when it costs every
        // other row something.
        //
        // THE HEARTBEAT IS THE WITNESS, at sis_heartbeat +$0, and it is
        // a real one: $28788's deadman compares it against +$2 and
        // reboots the board after 21 frames without a change, so a
        // pacer that failed to bump it would take the machine down
        // rather than merely disagree.
        //
        // AND IT SEES THE WAIT, which the row was not expected to. All
        // four breaks are caught:
        //   the heartbeat not bumped          60 of 60
        //   the heartbeat bumped twice        60 of 60
        //   the tick never cleared            59 of 60
        //   the spin dropped entirely         59 of 60
        // The last two work because `inputs` reads the TICK ON ENTRY: a
        // pacer that does not wait changes what that cell holds by the
        // time the next call arrives. An input read BEFORE a call can
        // witness the previous call's timing, which is worth knowing
        // for any routine whose effect is when it returns rather than
        // what it wrote.
        // AND THE SHIM IS GONE, which is the fourth time this has
        // happened and the reason the `port`/`watch` distinction is
        // documented at the top of this file. $28DB8 is now
        // sis_frame_hold, and it was the ONLY caller of this routine
        // that attract reaches: every one of the 79 entries counted
        // above came through it, so substituting it left the entry
        // patch here with nothing to catch and the row stopped rather
        // than quietly measuring less. The 60 calls are still paired,
        // because the PORT is still entered on every one of them; what
        // changed is that they arrive as a direct C call and not
        // through rom3_28dea. The four breaks above were measured
        // against the shim and are not re-measured here: the compared
        // state is the same, only the entry moved.
        "name": "28DEA",
        "control": 0x28DEA,
        "watch": "sis_frame_wait",
        "nargs": 0,
        /* the tick on the way in, before the routine clears it */
        "inputs": [[AT.sis_tick, 1]],
        "before": [],
        "outputs": [],
        /* the heartbeat, and the deadman's copy beside it */
        "after": [[AT.sis_heartbeat, 1], [AT.sis_heartbeat + 2, 1]],
        "warmup": 240,
        "answer": false
    },
    // $12F44 HAD A ROW AND IT IS GONE, removed when $12DFA was
    // substituted. Its entry is unreachable now, measured: a
    // breakpoint on rom3_12f44 across 3000 frames of the modified
    // romset is entered ZERO times.
    //
    // TWO THINGS MADE IT DEAD AT ONCE. $12E96, $12ED6 and $12F28 are
    // inside the transplant, and GCC INLINES sis_recctl into
    // sis_transplant_from - they share src/spawn.c, and shared slots.c
    // before the spawners moved out of it - so those calls reach
    // neither rom3_12f44 nor the sis_recctl symbol: the status write
    // lands inside the transplant itself. The three call
    // sites outside the transplant - $12C74, $12D60 and $138B4 - do
    // not fire in attract at all. So a watch cannot rescue this row
    // the way it rescued $12D6E and $12DAE.
    //
    // THE COVERAGE MOVED RATHER THAN VANISHED. $12DFA's row
    // witnesses +$36 and +$3A on three records, which is script and
    // script_src - exactly what sub-op 0 installs - and the teeth
    // test confirms they come back as $1DE9E, $1DA22 and $1DA3A.
    // diff_12f44 still runs the routine directly.
    // $1706C'S ROW IS RETIRED, and the reason is the caller rather
    // than the routine. sis_marble_roll is ours, so our build reaches
    // sis_tilt_apply as an ordinary C call and the patched entry at
    // $1706C is never executed: ab_sub reported 60 calls on the ROM
    // leg and 0 on the substituted one and threw. There is no second
    // call site to re-pair on; $1706C has exactly one.
    //
    // WHAT IT HELD IS WORTH KEEPING AS A FACT. Every live call in
    // attract read the mask, all four flags and all four heights as
    // ZERO, so all eight gates shut and the velocities came back
    // untouched at 705 cycles, the same on every call. Two of its own
    // three breaks already passed for that reason, and the row said so.
    //
    // THE SUB-TILES WERE 2 AND 2, so the complements were 5 and the
    // reads landed at $23D4A, PAST the five words, on every live call:
    // the out-of-bounds read is what attract does, not something a
    // fixture invented. src/tilt.c records why the port reads the same
    // way.
    //
    // WHAT COVERS IT NOW is diff_1706c.rhai, 213 cases on both images
    // against an independent model, which caught 12 of 13 deliberate
    // breaks, and the planted cost row in cycles_planted.rhai.
    #{
        // $12DAE, THE POINTER MATCHER: one stack argument, the caller's
        // drive record, and a 1/0 answer in D0. It writes NOTHING, so
        // the answer is the whole witness and `outputs` and `after` are
        // both empty - which makes proving the answer VARIES the only
        // thing standing between this row and a vacuous one.
        //
        // NO `inputs`, AND NOT FOR WANT OF TRYING. What the answer rests
        // on is +$18, +$3A and +$1F of whichever of the 25 records
        // matches first, and which one that is must not be assumed - so
        // the honest span is the whole $866-byte table. `inputs` reads
        // each entry as a NUMBER, so that span overflows the reader
        // (72057594037927936 * 256), and naming the three fields of all
        // 25 records instead is 75 entries for a routine of 26
        // instructions. The caller's own record is reached THROUGH the
        // argument, so `inputs` could never name it either - $1A7A8's
        // limitation exactly.
        //
        // So the witness is the ANSWER, with `nargs` 1 comparing the
        // pointer it was handed - and THE ANSWER DOES NOT VARY. All 13
        // calls in attract answer 0. Both teeth tests were run and they
        // disagree, which is the useful part:
        //
        //   returning 0 on a hit        row still PASSES - vacuous
        //   returning 1 on a miss       row FAILS on all 13 calls
        //
        // So this row witnesses the MISS PATH ONLY, and that is worth
        // having rather than deleting: a false hit is what a wrong trip
        // count, a wrong stride or a mis-set field test actually
        // produces, and all 13 calls walk the full 25 records to answer
        // 0. What it CANNOT see is a port that misses a real hit, since
        // attract never hands it one. diff_12dae carries that half on
        // the board - its r0, r1 and r2 are the hit, the miss and the
        // null-pointer class case - and anyone widening this row should
        // know a greener run here does not mean more coverage.
        // WATCHED AT OUR OWN SYMBOL since $12DFA was substituted:
        // $12E22 is its ONLY call site in the whole ROM and it sits
        // inside the transplant, so rom3_12dae is entered zero times.
        //
        // `nargs` IS 0, AND IT USED TO BE 1. The two sides are no longer
        // handed the same thing: Atari's $12DAE takes a spawn-list ENTRY
        // and reads the script out of it, and sis_ptrmatch takes the
        // SCRIPT, because the entry is a struct with a real pointer
        // member now and the walk has it in hand already. The row saw
        // that as 13 of 13 calls differing, with the control's arguments
        // stepping by 6 through the level-1 list ($1DF44, $1DF4A,
        // $1DF50) and ours stepping through the stream.
        //
        // So the argument pairing is GONE and the answer carries the row
        // alone, which is what the note above already called the whole
        // witness. What is lost with it is the confirmation that both
        // machines reached the call on the same entry; the frame and
        // call counts in the header are what is left of that.
        //
        // THE TEETH TEST STILL CONDEMNS A BROKEN PORT, but no longer the
        // way the note above records. Returning 1 on a miss used to fail
        // all 13 calls; re-run after this change it fails with ZERO, not
        // 13 - a false hit on the first entry makes the transplant treat
        // it as already planted, and the walk never reaches the calls
        // that used to disagree. Still red, still for the right reason,
        // and worth writing down because the next person to break this
        // deliberately will be looking for 13 red calls.
        "name": "12DAE",
        "control": 0x12DAE,
        "watch": "sis_ptrmatch",
        "port": "sis_ptrmatch",
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": [],
        // First fire is frame 371, measured in attract, where it is
        // entered 13 times.
        "warmup": 360,
        "answer": true
    },
    #{
        // $18A1E, THE TRIPLET PACKER: one stack argument, no calls, and
        // a witness on both sides of the boundary. A guard byte of -1
        // at the record's +$A returns with nothing written; otherwise
        // the record's two words go to $400690/$400692 and the long at
        // +6 is built from them and $40097E.
        //
        // IT WITNESSES THE GUARD AND NOT THE PACKING, which took three
        // teeth tests to pin down and is worth knowing before anyone
        // reads this row as full coverage:
        //
        //   guard inverted          row FAILS on every call
        //   `hi` +$88 to +$89       row still PASSES
        //   `lo` +$54 to +$55       row still PASSES
        //
        // So all 60 compared calls take the EARLY RETURN - the guard
        // byte at the record's +$A is -1 throughout this window - and
        // what the row proves is that our port returns on exactly the
        // records the ROM returns on, writing nothing where it writes
        // nothing. That is a real defect class and worth the row; the
        // arithmetic behind the guard is not covered by it at all.
        // diff_18a1e's eight vectors and test_text.c's "e0 pack" carry
        // that half. A greener run here does not mean more coverage.
        //
        // `outputs` and `inputs` are kept for the shape rather than
        // for what they caught: the record's +6 long is behind the
        // argument so only `outputs` can name it, and $40097E is at a
        // fixed address so only `inputs` can.
        // RETIRED, AND NOT UNDER DRIFT - this one has NOTHING LEFT TO
        // WATCH, which is a different death worth telling apart.
        //
        // ITS ONLY CALLER IS SUBSTITUTED. $189E2 is the one routine
        // that calls $18A1E, at $18A02, and it went into ROM3 above;
        // with that site redirected the ROM never reaches $18A1E at
        // all, so rom3_18a1e is unreachable however the port is built.
        // A row watching the shim therefore reports zero calls.
        //
        // AND THE WATCH FALLBACK IS GONE TOO, which is what makes this
        // terminal rather than a `watch:` edit like $1ABD4's. sis_189e2
        // carries -O2 and GCC INLINES sis_textpos into it outright -
        // verified in the image, where sis_189e2 at $362D6 open-codes
        // the whole pack with no jsr - so our symbol is never entered
        // either. That inlining is most of why the walk runs at 0.63x,
        // so it is a thing to keep, not to defeat with noinline.
        //
        // WHAT CARRIES IT: diff_18a1e's eight staged vectors, which are
        // the real coverage anyway - the HUD records are dead for the
        // whole of attract, so even when this row was live its witness
        // never moved. See the note on $189E2's row below.
        "name": "18A1E",
        "control": 0x18A1E,
        "port": "sis_hud_project",
        // NOT `abtest: false`, which means "the two machines are at
        // different times". This row cannot be MEASURED either, because
        // neither entry is executed at all - so ab_cycles skips it too,
        // where a drift-retired row is still costed.
        "unreachable": true,
        "nargs": 1,
        "inputs": [[AT.sis_camtotal + 2, 2]],
        "outputs": [[0, 4, 0x06]],
        "after": [[AT.sis_pub_x, 4]],
        // First fire is frame 378, measured in attract.
        "warmup": 370,
        // Void: $18A86 rts with D0 holding the packed long's residue.
        "answer": false
    },
    #{
        // $189E2, THE WALK OVER $18A1E ABOVE: for each HUD record, pack
        // its screen position. Its leaf went in first, which is what
        // makes this one cheap - sis_hud_rec and the $0C stride were
        // established there, so nothing was left to settle but the
        // walk's own three cells.
        //
        // NO ARGUMENTS AT ALL, and three immediates: `tst.w
        // (0x00400394).l` at $189E6 is the level word, `move.l
        // #0x40098c,D3` at $189F0 is sis_hudrec, and `cmp.w
        // (0x00400396).l,D0w` at $18A10 is the slot count. All three
        // are map cells, so the port takes void and the shim is a bare
        // jmp.
        //
        // WATCHED AT OUR OWN SYMBOL, because its leaf is substituted
        // too: $18A02 jsr's $18A1E, and with that site patched our walk
        // reaches sis_textpos directly, so rom3_189e2 is entered from
        // the ROM's own call site while the inner one never goes
        // through a shim. The control still watches Atari's entry, so
        // the two sequences correspond call for call.
        //
        // THE GATE IS INVERTED from $1912C's on the same word: this
        // runs only while $400394 is ZERO, so it is live in attract and
        // dead in a round - which is why a warmup of 370 reaches it.
        //
        // WITNESSED BY THE DISPLAY PAIR, which is the only thing a walk
        // with no arguments can leave where a row can see it: $400690
        // and $400692 are where every record's position lands, so the
        // LAST record of the walk is what `after` holds.
        //
        // AND THAT WITNESS IS VACUOUS IN ATTRACT, which this row should
        // not be read as hiding. The HUD records are DEAD for the whole
        // demo - 477 calls between frames 300 and 1630 write nothing at
        // all, because every record's `live` byte holds $FF and the
        // leaf returns on its first test. So what this row establishes
        // is that the redirect works and the routine is entered, with
        // the same arguments and reads, at the same call indices. What
        // it does NOT establish is the walk's effect; diff_189e2's five
        // staged vectors do that, and they stage live records precisely
        // because the board never supplies any.
        // $1725A, ONE ACID POOL'S TICK, and the densest routine in the
        // candidate set: 119 entries in attract against the next
        // candidate's 34.
        //
        // ONE LONG ARGUMENT, the record, which $17244 pushes from the
        // walk above it. $17230 holds the base $401482 as an immediate
        // and the $42 stride as a moveq, so the record it hands over is
        // one of the seven that live inside sis_cells, at +$9E6.
        //
        // WITNESSED THROUGH THE RECORD, which is where everything this
        // routine does lands: the counter and limit at +$24 and +$25,
        // and the animation cursor at +$3A that the limit advances. The
        // position pair at +$0C and +$10 only moves on the terminator,
        // so `outputs` spans +$0C through +$41 in one run rather than
        // naming the cells apart - a cheaper way to say "the whole tail
        // of the record" and one that cannot miss a cell.
        // IT WAS MARKED UNREACHABLE AND IT IS NOT. The note here said
        // that -O2 inlined this body into the walk seven times, so our
        // symbol had no runtime callers and a watch could not save the
        // row. That described the old port. sis_acid_step_all calls
        // sis_acid_step OUT OF LINE - it is $2A bytes, which is the
        // whole of why - so the symbol has seven callers a frame.
        // Dropping the flag and naming the real symbol took the row
        // from asserting nothing to 60 calls agreeing. Retest a
        // retirement before building around it.
        //
        // WHAT THE 60 CALLS ACTUALLY COVER, and it is narrow: no acid
        // pool is live in any frame of attract, so every one of them
        // returns on the first test. The row proves the guard leaves
        // the record alone, on real board state, and nothing more. The
        // live arms belong to oracle_effects, which replays a recorded
        // game to level 3 where all seven pools go live; a planted
        // call needs no second run to stay in step with, which is why
        // a movie can drive that oracle and cannot drive a row here.
        // diff_1725a's ten vectors carry the clamp, which even level 3
        // does not reach, and the two arms that are only visible from
        // inside the call.
        //
        // THE COST FIGURE BELOW IS THE EARLY-OUT. ab_cycles reads
        // 1.00x at 69 cycles with a flat 69..69 spread, which is that
        // same dead-pool return on both sides. The body is priced by
        // cycles_planted on the level-3 window: 1.15x there, ROM 77
        // against our 89, and 0.94x measured end to end through the
        // shared callee, 571 against 537. Both are real and they
        // measure different spans - gcc turns the final call into a
        // `jmp`, so our body pays its handoff inside the window and
        // never pays the `rts` and stack cleanup Atari pays after it.
        // Do not read the 1.15x as the routine being slower in use.
        "name": "1725A",
        "control": 0x1725A,
        "watch": "sis_acid_step",
        "nargs": 1,
        "inputs": [],
        "outputs": [[0, 4, 0x0C], [0, 4, 0x10], [0, 2, 0x24],
                    [0, 8, 0x3A]],
        "after": [],
        "warmup": 370,
        "answer": false
    },
    /* $1D1EC AND $1D242 HAVE NO ROW, AND IT IS THE SAME FACT THAT
     * NARROWS $1725A'S: no acid pool is live in any frame of attract,
     * so the tick above returns on its first test and never reaches the
     * walk, let alone the step below it. A row here would not be
     * retired or quiet - it would never see a single call, which is the
     * shape that reads as agreement. Do not add one on the strength of
     * $1725A's 60 calls: those 60 are the early-out.
     *
     * WHAT COVERS THEM INSTEAD. oracle_effects replays a recorded game
     * to level 3, where all seven pools go live and the chain runs end
     * to end; cycles_planted prices both on that window; and the eight
     * vectors in diff_1d242 carry what even level 3 does not reach -
     * the left step that has no sequence of its own, the region test
     * that is really two tests, and the scan walking past player zero.
     */
    /* $17230 HAD A ROW AND IT RETIRED WHEN ITS CALLER BECAME OURS.
     * The row read two cells per acid record on the $42 stride plus
     * the first enemy record past the end, and its own note already
     * said it did not prove the walk: with the count forced to 1 it
     * still reported 60 calls agreeing, because the board never makes
     * a pool live and all seven records are zero but for the index
     * byte at +$19.
     *
     * IT CANNOT PAIR NOW, for the reason $1BB50's note below gives.
     * $10FCE is substituted, so sis_frame_drive calls
     * sis_acid_step_all as an ordinary C call and the patched entry at
     * $17230 is never executed; $17230 has no other call site, so
     * rom3_17230 is entered zero times and ab_sub stops with "the
     * substituted set never reached rom3_17230". That failure is the
     * gate working.
     *
     * WHAT COVERS IT NOW: diff_17230, which drives both images and
     * compares the seven record addresses the walk hands $1725A, and
     * caught six of six deliberate breaks - a short count, a long
     * count, a reversed walk, a halved stride, a repeated record and a
     * base off by one; test_acid's group I, which pins the same list
     * against the typed array and that the walk has no gate of its
     * own; and cycles_planted, which costs it at 0.99x. */
    #{
        // $253EC, THE SLOT STATE MACHINE, watched rather than entered:
        // its only cartridge caller is $251DE, which is
        // src/spawnpoint.c now and reaches this port as a C call. The
        // control leg is untouched, so Atari's $251DE still enters the
        // ROM's own $253EC and the calls pair as usual.
        //
        // THE WINDOW IS THE REAL SLOT BLOCK AT $400018, not the $400800
        // the differential stages one at: that address is sis_rlinks,
        // scratch diff_253ec borrows because it is clear of every cell
        // the callees name. A row written against it passed on sixty
        // calls while comparing memory neither side writes.
        //
        // IT IS THE SLOT'S VELOCITIES, POSITIONS AND NEWEST SCREEN
        // HISTORY ENTRY, which is where the
        // three callees of arm 0 put their answers: the velocities, the
        // positions, the ground and the packed screen history. Attract
        // holds mode 0 on 752 of the 855 calls a breakpoint sees over
        // frames 200 to 3152, so these sixty are arm 0 and the row is
        // about arm 0's call sequence agreeing, not about the dispatch.
        // The seven effects rows are what cover the other arms.
        "name": "253EC",
        "control": 0x253EC,
        "watch": "sis_player_step",
        "port": "sis_player_step",
        /* RETIRED, AND THE MEASUREMENT IS WHY. The row was written,
           run and read before being turned off, which is the only way
           to tell a vacuous row from a drifted one.

           OUR RUN IS EXACTLY TWO CALLS AHEAD by the time the window
           opens. Call for call, the written region reads:

             ours   call 0  $d925 $d925 $8e5b93 $8e5b93 $8800b6
             control call 2  $d925 $d925 $8e5b93 $8e5b93 $8800b6
             ours   call 1  $fc45 $fc45 $8f6007 $8f6007 $8800b5
             control call 3  $fc45 $fc45 $8f6007 $8f6007 $8800b5

           and so on for all sixty: 60 of 60 "differ" and every one of
           ours is the control's two later. That is the 0.73x in
           cycles_planted arriving as phase, not as a wrong answer.

           `before` CANNOT RE-PAIR IT. The window is the marble's
           accumulating position and velocity, so re-staging the four
           compared fields would leave the other $B2 bytes of the slot
           diverged and the callees would read those. A routine handed
           its whole state can be re-paired; one that integrates its
           own cannot.

           WHAT COVERS IT INSTEAD: eight oracle_effects rows, which
           plant from a snapshot so both runs see byte-identical input,
           one per arm the game enters, plus diff_253ec for the staged
           arms and test_playerstate for the four arms neither attract
           nor the playthrough reaches. A teeth pass over those caught
           7 of 7 arm mutations and 13 of 15 host ones; the two passes
           were non-differences, recorded where they are claimed. */
        "abtest": false,
        "nargs": 1,
        /* FIELDS, NOT A BLOCK: ab_sub's `rd` folds a window into one
           integer, so a $30-byte window overflows the multiply rather
           than comparing anything. */
        "inputs": [
            [AT.sis_slots + 0x1A, 1],
            [AT.sis_slots + 0x18, 1],
            [AT.sis_slots + 0x0C, 4],
            [AT.sis_slots + 0x10, 4]
        ],
        "outputs": [],
        "after": [
            [AT.sis_slots + 0x00, 4],
            [AT.sis_slots + 0x04, 4],
            [AT.sis_slots + 0x0C, 4],
            [AT.sis_slots + 0x10, 4],
            [AT.sis_slots + 0x1E, 4]
        ],
        "warmup": 380,
        "answer": false
    },
    #{
        // $28232, THE FRACTION BANNER: read the index word, blit two
        // table-chosen strings and two fixed ones, then render the
        // $4003EA word as N and N-twelfths into the buffer the
        // descriptor at $400428 points at.
        //
        // NO ARGUMENTS, and all eight of its addresses are ROM
        // immediates in the routine - $2823C, $28242, $2824A, $2826C,
        // $28290, $282AE, $282C6 and $282CE - so there is nothing on
        // the stack for `inputs` to read and nothing a caller chose.
        //
        // DENSE IN ATTRACT, unlike the last two routines done: 313
        // calls by frame 1001 and thousands across the demo, measured
        // with a call census, so an ordinary row works where $1912C
        // and $1844A needed a recorded game.
        //
        // WITNESSED AT THE FRACTION BUFFER, which is where the only
        // work that lands in RAM goes - the blits leave through the
        // BIOS, which a row cannot see. `after` reads the five bytes
        // the banner writes: the leading space, the three the remainder
        // spells, and the terminator.
        //
        // $4006E2 IS THAT BUFFER, AND IT IS READ OFF THE BOARD, not
        // derived: the routine reaches it as at_u32($400428 + 2), a
        // pointer an `after` spec cannot follow, so the address had to
        // come from somewhere. At frame 600 the descriptor holds
        // `23 1C 00 40 | 00 40 06 E2`, so +2 is $4006E2 - inside the
        // display block, at +$78. Teeth-tested, which is what makes the
        // address trustworthy rather than the reading: changing the
        // leading space from $20 to $21 FAILS the row, so the window
        // reaches the write and $4006E2 is where it lands.
        //
        // THE FRACTION TABLE ITSELF IS NOT COVERED HERE, and the second
        // teeth test is why it is said rather than assumed: rewriting
        // the `1/2` entry as `1/3` leaves the row GREEN. So no call in
        // this window has a remainder of 6, and probably none has any
        // of the five the table spells - the banner shows three spaces
        // throughout attract. diff_28232's vectors and the eight host
        // cases are what carry the table.
        //
        // A NEIGHBOUR'S ROW CAUGHT WHAT THIS ONE COULD NOT, and the
        // sequence is worth keeping. Substituting $28232 first turned
        // $28624's row red on 55 of its 60 calls, on a written region
        // reading $211C under Atari and $302 under ours, while THIS row
        // agreed on all 60 - the buffer at $4006E2 was never the
        // problem. Three declared cells could say that something was
        // wrong and not what.
        //
        // make check-effects named it in one run, because it compares
        // EVERY write: the ROM wrote six bytes we did not, and $40041C
        // among them is sis_28e3c's own (0x21, 0x1C) arguments landing
        // in a descriptor the port never touched. Two descriptors, one
        // per text call. project-sisyphus-bs3w carries that history; the
        // file it also named is gone with the port.
        //
        // SO BOTH DESCRIPTORS ARE DECLARED HERE NOW. That failure was a
        // routine placing one of its two texts and not the other, which
        // is exactly what an `after` on the buffer alone cannot see, and
        // diff_28232 reads the same two byte pairs for the same reason.
        "name": "28232",
        "control": 0x28232,
        /* WATCHED, NOT ENTERED, since $1101E was substituted. $28232 has
           exactly ONE caller in the cartridge - $1101E, at $11170 - and
           that routine is sis_game_step now, which reaches this port as
           a C call. The patched entry is executed by nothing, so a
           `port` row fails with "never reached rom3_28232".

           THE COMPARISON SURVIVES BECAUSE THE CONTROL LEG IS UNCHANGED:
           Atari's $1101E still calls $28232 on the stock image, so the
           control breaks at the ROM address and ours at the port, and
           the 60 calls pair as before. That is the difference between
           this and a routine whose BOTH sides are unreachable. */
        "watch": "sis_coin_line",
        "port": "sis_coin_line",
        "nargs": 0,
        "inputs": [
            [AT.sis_snd_timer, 2],
            [AT.sis_attract_page, 2],
            [AT.sis_coinmode, 2]
        ],
        "outputs": [],
        "after": [
            [AT.sis_coinstr, 5],
            [AT.sis_coindesc, 2],
            [AT.sis_textdesc, 2]
        ],
        "warmup": 400,
        "answer": false
    },
    // $1912C AND $1844A CANNOT BE COSTED HERE, and cost-only rows for
    // them were written, run and taken out rather than reasoned away.
    // Both are gated on the level word - 4 and 3 - so neither runs in
    // attract or the diagnostic menu, and the all-levels recording was
    // the obvious way in. `abtest: false` looked like the right shape
    // too: ab_cycles has no abtest check because cost does not need the
    // two runs to agree.
    //
    // IT DOES NEED THEM ON THE SAME LEVEL. Warmed 9040 frames, the
    // control machine reads level word 4 and the SUBSTITUTED machine
    // reads 1 - the open-loop drift in a played game is wide enough to
    // put the two builds in different levels entirely. So our port
    // returned on its gate while Atari's walked nine records, and the
    // row reported $1912C at 0.03x: a gate check against a full walk,
    // which is a vacuous number and worse than none.
    //
    // THE TOLERANCE HAS A LIMIT, and this is where it is: drift that
    // only shifts WHEN a routine runs is survivable for cost, and drift
    // that changes WHICH BRANCH runs is not. Costing these needs an
    // instrument that plants both calls from one snapshot, the way
    // make check-effects does. project-sisyphus-bb80 carries it.
    /* $189E2 HAD A ROW AND IT RETIRED FOR WANT OF A WITNESS, which is
     * a sharper case than $17230's above and worth distinguishing.
     * This one still PAIRS: watched at sis_hud_project_all it reports
     * 60 calls agreeing on arguments, reads, writes and answer.
     *
     * IT AGREES WITH A BROKEN PORT. Three deliberate breaks were run
     * against it and all three passed:
     *
     *   gate inverted              row still reports 60 calls agree
     *   x and y published swapped  row still reports 60 calls agree
     *   the walk visits nothing    row still reports 60 calls agree
     *
     * The third is the one that settles it. The witness is sis_pub_x,
     * which only $18A1E writes, and $18A1E's own row above says why
     * nothing moves: the HUD records are dead for the whole of
     * attract. A row that passes when the loop body never runs is
     * reporting that two machines left an untouched cell untouched.
     *
     * WHAT COVERS IT NOW: diff_189e2's sixteen vectors across two
     * legs, which stage the records and so can tell the stride from
     * the count, and caught five of five breaks here; test_hud's group
     * D, which pins the word-wide gate, the zero count, and that a
     * do-while would project a record the ROM does not; and
     * cycles_planted, which costs it at 1.09x. */
    #{
        // $28F28, THE SPACE CUT: two stack arguments, no literals, no
        // calls, and at most ONE byte written - the NUL that replaces
        // the first space, when that space falls inside the limit.
        //
        // IT WITNESSES THE WRITE ARM ONLY, which is the third routine
        // running to come out that way, so take it as the expectation
        // rather than the exception. Both teeth tests were run:
        //
        //   NUL suppressed          row FAILS - control writes $00 at
        //                           offset 1 where ours leaves $20
        //   guard dropped entirely  row still PASSES
        //
        // So all twelve calls stop on a space inside the limit, and
        // the arm that leaves a string ALONE - no space in range - is
        // never taken here. What the row proves is that the NUL lands
        // where the ROM puts it; diff_28f28's vectors carry the rest.
        //
        // `outputs` reads eight bytes off the string the argument
        // names, because the NUL's position is what the routine
        // decides and a single byte would only catch it in one place.
        // WATCHED AT OUR OWN SYMBOL, since $28624 was substituted
        // and its text blit was what reached this entry. rom3_28f28
        // runs zero times now while sis_num_trim still runs from
        // inside our own code.
        //
        // The arguments line up without help, unlike $13068's:
        // sis_num_trim takes (str, n) and so does the ROM, with no
        // `mem` in front to shift them. That is the condition a
        // watched row needs.
        //
        // THE ROW WOKE UP STALE: it named sis_spcterm, which went to
        // old-ports/ with the rest, and a dormant row and a passing row
        // print the same line. Both teeth above were re-run against the
        // new port rather than carried over on the strength of the old
        // note, and they still land the same way: the NUL's position is
        // what this proves, and group I in tests/test_score.c is what
        // covers the arm where no space falls inside the limit.
        //
        // 207 CYCLES AGAINST 217, 1.08x. The one routine of the three
        // that calls nothing, and the one whose ratio is near Atari's.
        "name": "28F28",
        "control": 0x28F28,
        "watch": "sis_num_trim",
        "nargs": 2,
        "inputs": [],
        "outputs": [[0, 4, 0x00], [0, 4, 0x04]],
        "after": [],
        // First fire is frame 377, measured in attract.
        "warmup": 370,
        "answer": false
    },
    #{
        // $28F62, THE PLACEMENT: three stack arguments read as words,
        // and the only work RAM it touches is the three bytes $255A
        // stages in the text descriptor. The blit it then asks for goes
        // to video RAM, which no row here compares and the effects
        // oracle does not either - src/bios.c's thunk note is the price
        // of that, and tools/audit.py is what guards it.
        //
        // WATCHED AT OUR OWN SYMBOL for the same reason $28F28 is: every
        // call site of this routine is inside $28E3C, which is ours, so
        // rom3_28f62 is never entered.
        //
        // `after` NAMES THE POSITION PAIR AND THE LINK SEPARATELY
        // because +$2..+$5 between them is the string pointer, which
        // this routine does not write: declaring all seven bytes would
        // compare a field the previous text call set and this one leaves
        // alone.
        //
        // 1051 CYCLES AGAINST 1967, 1.77x, AND IT IS THE SEAM. Atari
        // reaches the blitter with `pea; pea; jsr $142; addq`; we go
        // through bios_stage_blit and bios_perform, three nested calls
        // where the ROM has one. The register save in biosabi.S is 50
        // of the 916, measured by removing it, and the rest is the call
        // structure. project-sisyphus-dbr9 carries it, because every
        // BIOS call site pays the same and no row measured it before.
        "name": "28F62",
        "control": 0x28F62,
        "watch": "sis_num_place",
        "nargs": 3,
        "inputs": [],
        "outputs": [],
        "after": [[AT.sis_textdesc, 2], [AT.sis_textdesc + 6, 1]],
        // First fire is frame 377, the same call that reaches $28F28.
        "warmup": 370,
        "answer": false
    },
    #{
        // $28E3C, THE NUMBER PRINTER. Six stack arguments, three callees
        // and two of them BIOS services.
        //
        // COST ONLY, and the reason is the formatter. What this routine
        // leaves in work RAM is mostly the DIGITS, in a field the
        // descriptor points at rather than one the map names, so an
        // `after` region cannot name it and a row restricted to the
        // descriptor would compare three bytes of the eleven it writes.
        // The effects oracle has no such limit - it compares every write
        // below the stack floor, including that field, over 40 probes -
        // so correctness belongs there and this row carries the ratio.
        //
        // NAME THE EDIT THAT MAKES IT FAIL: nothing, which is what
        // `abtest: false` says out loud. It is a measurement, and
        // ab_cycles failing on "not reached" is the only way it reports.
        //
        // 2397 CYCLES AGAINST 4451, 1.85x, for the same reason $28F62
        // reads 1.77x: two BIOS calls through the seam rather than two
        // `jsr`s through the low table. See that row and
        // project-sisyphus-dbr9.
        "name": "28E3C",
        "control": 0x28E3C,
        "watch": "sis_num_print",
        "nargs": 6,
        "inputs": [],
        "outputs": [],
        "after": [],
        "abtest": false,
        // First fire is frame 377, from the same upload.
        "warmup": 370,
        "answer": false
    },
    #{
        // $10456, THE SLOT RESET: no arguments, no calls, and thirteen
        // cells it names itself. Per slot it clears +$BC and +$D2,
        // stamps the index at +$19 and sets +$18/+$1A by the count;
        // then the tail cells, the mask of $4003DC into $400398, and
        // the three tallies.
        //
        // THIS ROW IS WHAT A FIXTURE COULD NOT BE. The port wrote the
        // HUD table bytes $A too low for as long as it has existed -
        // $104AA is `move.b #-1,(0xa,A0,D0.l)` - and nothing caught
        // it, because diff_10456 drives the ROM entry rather than our
        // C, and the host vectors staged and asserted at the port's
        // own offset. Comparing our writes against Atari's on the real
        // call is the only check that could have. Teeth-tested by
        // putting the bug back: the row fails on $400996 and $4009A2.
        // $10146: the attract poller, called from $117B2's loop. 82
        // calls in attract from frame 245, which is the most of any
        // routine in this batch, and they are not all the same call:
        // the ring is usually empty and sometimes is not, so the
        // early return and the arms below it both get taken.
        // WATCHED RATHER THAN PATCH-ENTERED, because $28788 is
        // substituted and it held this routine's only live call
        // site: the operand now points at our own code and the
        // entry patch is never taken, so a "port" row here reports
        // that the set never reached the shim. The window and the
        // comparison are unchanged; only the breakpoint moves, from
        // the ROM entry to the symbol.
        "name": "10146",
        "control": 0x10146,
        "watch": "sis_boot_poll",
        "nargs": 0,
        // the ring head and tail it pops through, and the three
        // cells it decides on
        "inputs": [[AT.sis_biosslice + 0x12, 2],
                   [AT.sis_snd_disable, 2],
                   [AT.sis_ram_3b2, 1],
                   [AT.sis_ram_3b4, 1]],
        "outputs": [],
        // the same three, plus the head the pop advanced
        "after": [[AT.sis_biosslice + 0x12, 2],
                  [AT.sis_snd_disable, 2],
                  [AT.sis_ram_3b2, 1],
                  [AT.sis_ram_3b4, 1]],
        // 1.39x, and 1.29x on the body alone: 177 cycles against
        // 127. A routine this small has nowhere to put the shim's
        // own jsr and jmp, which is the same arithmetic ab_cycles'
        // header describes for the other sub-200-cycle rows. At 82
        // calls across attract that is four thousand cycles in eight
        // seconds.
        //
        // First fire is frame 245, from make candidates.
        "warmup": 240,
        "answer": false
    },
    #{
        // $100E0: the cartridge entry's screen helper. One call in
        // attract, at frame 245, which is the COLD BOOT rather than
        // anywhere in the free-running part: the two machines are
        // still in step there, so this row is the one place a
        // boot-time routine can be paired without drift.
        "name": "100E0",
        "control": 0x100E0,
        "port": "sis_boot_screen",
        "nargs": 0,
        // the page word it hands to the service
        "inputs": [[AT.sis_pageword_live, 2]],
        "outputs": [],
        // the mode byte the service leaves, then the three cells the
        // routine writes itself
        "after": [[AT.sis_biosslice, 2],
                  [AT.sis_ram_3b2, 1],
                  [AT.sis_ram_3b6, 2],
                  [AT.sis_snd_disable, 2]],
        // 3.69x, AND IT IS THE TABLE'S WORST. The routine is 307
        // cycles; ours is 1133. The gap is not in the four stores or
        // the staged record, it is bios_perform, which saves
        // %d2-%d7/%a2-%a5 around every BIOS call and recovers the
        // stack through a linked frame. Ten longs out and ten back
        // is most of the 826, and src/biosabi.S gives the three
        // reasons that saving is there; it is a choice that belongs
        // to every BIOS call site rather than to this routine, so it
        // was measured and left alone rather than shaved here.
        //
        // WHAT IT COSTS THE GAME IS NOTHING. $100E0 runs twice per
        // power-up, at $100CC from the cartridge entry and from
        // $1464A, and never in a frame loop. A ratio is worth
        // reading against how often the routine runs, which is why
        // this one is written down rather than chased.
        //
        // First fire is frame 245, from make candidates.
        "warmup": 240,
        "answer": false
    },
    #{
        "name": "10456",
        "control": 0x10456,
        // IT WOKE UP STALE, naming the port that left with the others.
        /* WATCHED, NOT ENTERED. $11452 was substituted and calls this
         * port directly, so the shim at the entry patch is reached
         * by nothing: ab_sub reported "never reached rom3_10456".
         * The row still compares the port against Atari's routine;
         * what changes is where the comparison is taken. */
        "watch": "sis_game_start",
        "nargs": 0,
        /* the count it branches on and the byte it masks into $400398 */
        "inputs": [[AT.sis_nslots, 2], [AT.sis_ram_3dc, 1]],
        "outputs": [],
        /* both slots' touched longs, the two HUD bytes the bug was in,
           and every tail cell */
        "after": [[AT.sis_slots + 0xBC, 4], [AT.sis_slots + 0xD2, 2],
                  [AT.sis_slots + 0x18, 4],
                  [AT.sis_slots + 0xE2 + 0xBC, 4],
                  [AT.sis_slots + 0xE2 + 0x18, 4],
                  [AT.sis_hudrec + 0xA, 1],
                  [AT.sis_hudrec + 0xA + 12, 1],
                  [AT.sis_ram_3a4, 1], [AT.sis_ram_3ba, 1],
                  [AT.sis_ram_3dc + 4, 1], [AT.sis_ram_3e8, 1],
                  [AT.sis_ram_398, 1], [AT.sis_ram_010, 4],
                  [AT.sis_ram_654, 6]],
        // First fire is frame 311, measured in attract.
        "warmup": 300,
        "answer": false
    },
    #{
        // $18E6C: queue a spawn record for a (type, index) pair.
        //
        // THIRTEEN CALL SITES, the most of any routine left, which is
        // why tools/candidates.py ranks it first - and the census
        // says the game enters it, which is the half that bites.
        //
        // TWO STACK LONGS, EACH READ A BYTE AT A TIME. $18E74 and
        // $18E78 take (0xB,A6) and (0xF,A6), the low bytes of the
        // longs at +8 and +$C. The pair is the (type, index) object
        // handle docs/record-format.md describes.
        //
        // THE WITNESSES ARE THE TWO THINGS IT WRITES: the chosen
        // spawn record's first two bytes, and the queue, which the
        // routine SHIFTS up to make room. The queue is the stronger
        // of the two - a port that picked the right slot and shifted
        // wrongly would still differ there.
        "name": "18E6C",
        "control": 0x18E6C,
        "port": "sis_mob_add",
        "nargs": 2,
        // UNREACHABLE NOW, AND ITS CALLER IS WHY. Thirteen ROM call
        // sites remain, but the one attract takes was $25ADC inside
        // $259B4, which is this port's own code: it calls sis_mob_add
        // directly and never enters $18E6C. Measured, not assumed -
        // the control leg reaches the entry once at frame 434 and the
        // substituted leg zero times.
        //
        // NOT `abtest: false`, which would mean the two machines are
        // at different times. There is no call to compare at any time,
        // so ab_cycles must skip it too; the cost is priced instead by
        // the planted row in cycles_planted.rhai, which reads 1.03x.
        // The board check that still has teeth is oracle_effects,
        // which plants the call rather than waiting for one, and group
        // I of tests/test_setup.c carries the shift and both bounds.
        "unreachable": true,
        // THE OBJECT LIST HAS ITS OWN NAME NOW. This row used to reach
        // it as AT.sis_slots + $1C4, derived from where type 1's two
        // $E2 slots end; the cell is sis_olist, typed as 31 records on
        // a $E stride, so the four witnesses below are its first four
        // record heads rather than four offsets into a neighbor.
        // The queue runs $4003BC through $4003DB, the $20 the port
        // carries as DLIST_SCAN_END plus one.
        // Read in 4-byte pieces because `rd` accumulates bytes into
        // one integer and a wider region overflows it.
        "inputs": [[AT.sis_dlist, 4], [AT.sis_dlist + 4, 4],
                   [AT.sis_dlist + 8, 4], [AT.sis_dlist + 0xC, 4],
                   [AT.sis_dlist + 0x10, 4], [AT.sis_dlist + 0x14, 4],
                   [AT.sis_dlist + 0x18, 4], [AT.sis_dlist + 0x1C, 4],
                   [AT.sis_olist, 2],
                   [AT.sis_olist + 0x0E, 2],
                   [AT.sis_olist + 0x1C, 2],
                   [AT.sis_olist + 0x2A, 2]],
        "outputs": [],
        "after": [[AT.sis_dlist, 4], [AT.sis_dlist + 4, 4],
                  [AT.sis_dlist + 8, 4], [AT.sis_dlist + 0xC, 4],
                  [AT.sis_dlist + 0x10, 4], [AT.sis_dlist + 0x14, 4],
                  [AT.sis_dlist + 0x18, 4], [AT.sis_dlist + 0x1C, 4],
                  [AT.sis_olist, 2],
                  [AT.sis_olist + 0x0E, 2],
                  [AT.sis_olist + 0x1C, 2],
                  [AT.sis_olist + 0x2A, 2]],
        // First fire is frame 374, from the census, and ONE CALL is
        // all attract makes - a thin row, said plainly. diff_18e6c
        // is where this routine's coverage actually lives.
        //
        // A LATER WARMUP WAS TRIED AND FAILED, which is worth the
        // lines so it is not tried again. A read watch on the entry
        // appears to count 48 hits over frames 1900-2700, but a read
        // watch catches INSTRUCTION PREFETCH as well as execution,
        // and the control run settles it: warmed to 1900 it reaches
        // the entry zero times. The census counts entries and is the
        // number to trust; an entry-address read watch is not.
        "warmup": 360,
        "answer": false
    },
    #{
        // $286EE draws a two-digit HUD count: clamp the word, format
        // it as two zero-padded decimals into the descriptor's
        // string, set the column from a ROM table and the row from
        // the index, and blit. Seven call sites.
        //
        // NO `link.w`, so no stack locals and no `stackargs`: the
        // prologue is `movem.l {A2 D3 D2}` and the two arguments are
        // read straight off SP at (0x10,SP) and (0x17,SP).
        //
        // WHAT THE ROW CAN AND CANNOT SEE. The digits are NOT ours
        // on the cartridge - bios_fmt_dec calls $112 now - so both
        // runs format through Atari's own code and the row is
        // measuring THIS routine: the clamp, the attribute choice,
        // the column lookup and the descriptor it leaves behind.
        // The digits land in the string the long at +2 points at,
        // two indirections away, which no [address, length] witness
        // can follow.
        "name": "286EE",
        "control": 0x286EE,
        // WATCH AND NOT PORT. All seven xrefs sit in ported
        // routines - four in $10504 and three in $28A96 - so our C
        // reaches sis_timer_show directly and the patched entry is
        // entered by nothing. A "port" key would report "never
        // reached rom3_286ee" rather than comparing anything.
        "watch": "sis_timer_show",
        "nargs": 2,
        /* the string pointer, which the routine reads and must not
           disturb */
        "inputs": [[AT.sis_blitdesc + 2, 4]],
        /* the word it formats, at the first argument */
        "before": [[0, 2]],
        "outputs": [],
        /* the column and row it writes, and the link byte it clears */
        "after": [[AT.sis_blitdesc, 2], [AT.sis_blitdesc + 6, 1]],
        // First fire is frame 377, from the census.
        "warmup": 370,
        "answer": false
    },
    #{
        // $10392 clears every object array: six loops, each writing
        // +$18 of 0 and +$19 of the loop counter. No arguments - all
        // six bases are the ROM's own immediates.
        //
        // WHAT HAS TEETH HERE IS +$19, NOT +$18. The arrays are
        // mostly dead by the time this runs, so writing 0 over 0
        // witnesses nothing - the vacuous shape $14966's row turned
        // out to have. The INDEX does not have that problem: record
        // 24 of the $56 array must end up holding 24, so a walk that
        // stopped early or stepped wrong leaves a 0 there and fails.
        // That is why every pair below is read as a WORD at +$18,
        // taking the status and the index together, and why the LAST
        // record of each array is witnessed as well as the first.
        //
        // THREE OF THE SIX ARRAYS, because only these have map cells
        // to name them: $400A9C and $4009A4 directly, and $401302 as
        // sis_cells + $866, which is the contiguity $10392 itself
        // demonstrates - 25 records of $56 land exactly on it. The
        // other three bases are bare literals in src/ and a row
        // cannot spell them.
        "name": "16A20",
        "control": 0x16A20,
        // NOTHING IN ATTRACT OR IN EITHER RECORDING ENTERS IT, so there
        // is no window to compare and this row exists to be skipped
        // rather than to pass quietly: $16A20 runs between two rounds of
        // a real game, and attract never finishes one.
        //
        // WHAT COVERS IT IS diff_16a20.rhai, 54 vectors over both
        // images, which steps over all eight callees and compares the
        // sequence of calls and arguments. That is not a weaker claim
        // than a window would make - the routine's whole body IS its
        // callees - and it reaches arms no recording could: two players
        // with one survivor, the continue arm and the drop arm, and the
        // two levels whose cues are a pair instead of a table lookup.
        "port": "sis_round_over",
        // Nothing executes either entry, so ab_cycles skips it as well.
        // Removing this line is how the claim is tested: ab_sub then
        // throws "the control never reached $16a20" instead of passing.
        "unreachable": true,
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "after": [],
        "answer": false
    },
    #{
        "name": "11B18",
        "control": 0x11B18,
        // NOTHING REACHES IT WITHOUT A PLACING SCORE. Attract never
        // finishes a game and neither recording places one, so there is
        // no window to compare and this row exists to be skipped rather
        // than to pass quietly.
        //
        // WHAT COVERS IT IS diff_11b18.rhai, 26 vectors over both
        // images, which forces BIOS $1C6's answer to reach each arm and
        // drives the entry loop by poking the button latch. Forcing the
        // rank is the only way in: the routine returns 0 on a rank of
        // ten having drawn nothing, and every other arm is behind that
        // one answer.
        "port": "sis_initials_enter",
        // Neither entry executes, so ab_cycles skips it too. Removing
        // this line is how the claim is tested: ab_sub then throws "the
        // control never reached $11b18" instead of passing.
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        "outputs": [],
        "after": [],
        "answer": true
    },
    #{
        "name": "16EC6",
        "control": 0x16EC6,
        // OUR HEADERS MAP ONTO ATARI'S, in the written record pointer: since
        // the terrain was carried this leg carries
        // sis_lN_header where the control carries $2BEE2, and
        // nothing else about the call changed. Mapped rather
        // than masked, so a wrong entry still differs.
        "levelptr": true,
        /* WATCHED, NOT ENTERED. $11452 was substituted and calls this
         * port directly, so the shim at the entry patch is reached
         * by nothing: ab_sub reported "never reached rom3_16ec6".
         * The row still compares the port against Atari's routine;
         * what changes is where the comparison is taken. */
        "watch": "sis_level_enter",
        "nargs": 0,
        "inputs": [[AT.sis_level, 2]],
        "outputs": [],
        /* FIVE FIELDS AND NOT THE TERRAIN. $1A444 and $18FD0 both run
           inside this routine and between them rewrite the reference
           array and the whole cell block, so the windows here are the
           five cells $16EC6 publishes ITSELF. The pair of bank
           requests is covered by diff_16ec6.rhai, which can read the
           pushed argument where an A/B row cannot. */
        "after": [[AT.sis_lvlrec, 4],
                  [AT.sis_access_idx_arg, 2],
                  [AT.sis_access_fixed_arg, 2],
                  [AT.sis_camtotal, 4],
                  [AT.sis_tsearch_bounds, 4]],
        // First fire is frame 311, from the census.
        "warmup": 300,
        /* SIXTY FRAMES A CALL, so the gate's defaults do not fit: the
           call does not return within 400,000 cycles and twelve of
           them stepped on both sides is minutes of wall clock. Nearly
           all of it is $1A444 and $18FD0, which both legs enter the
           same way, so what this row costs is the level build and our
           own few hundred cycles are inside its last digits. It is a
           tripwire on the chain rather than a reading of this port.
           MEASURED: 7,067,519 cycles against 7,138,588, which is
           1.01x. The 71,069 between them is PHASE AND NOT COST: the
           call spans sixty frames because what it reaches waits for
           them, so the total depends on where in a frame the call
           began, and the shim moves that by a few cycles. $18FD0,
           the one callee of this routine that is also ported, reads
           0.99x on 5,367 cycles of its own, so it is not where the
           difference is. */
        "calls": 1,
        "ceiling": 8000000,
        /* THE RETURN WINDOW, AND THE ROW WAS VACUOUS WITHOUT IT. The
           sixty frames above are also what ab_sub allows by default for
           the return, so both legs timed out, both recorded an empty
           window, and comparing them compared nothing: a mutation
           writing $1234 into sis_camtotal at the top of the port left
           this row green, measured at HEAD before $1AD54 went in. Our
           leg got fast enough to return and the row finally reported a
           difference - between a real window and an empty one. 180
           frames clears the return on both legs with room, and ab_sub
           now throws rather than comparing an empty window, so this
           cannot come back quietly.

           TEETH, WITH THE WINDOW OPEN: a camera total off by one and an
           access index read one entry along are both CAUGHT, where at
           HEAD neither was. Not adding the extra total still passes,
           which is the window and not the row - that line sits behind a
           guard level 0 does not take, so group L in test_setup.c is
           what covers it. A mutation at the TOP of the port is no test
           of this row either way: the five fields are read after the
           return, so the routine's own later writes bury it. */
        "retframes": 180,
        "answer": false
    },
    #{
        "name": "10392",
        "control": 0x10392,
        // IT WOKE UP STALE, naming the port that left with the others.
        //
        // AND THEN ITS SHIM WENT UNREACHED, when $1464A was substituted:
        // warmup 240 catches the call at frame 245 and that is the cold
        // boot's, so the port is entered by name and rom3_10392 by
        // nothing. $100E0's row did NOT need the same change, checked
        // rather than assumed: it has a caller left that still arrives
        // through its shim.
        "watch": "sis_records_free",
        "port": "sis_records_free",
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        /* record 24 of the $56 array is at 24 * $56 = $810, so its
           status pair is at $828 - not $82E, which an earlier draft
           had and which the teeth test caught by PASSING */
        "after": [[AT.sis_driverec + 0x18, 2],
                  [AT.sis_driverec + 0x828, 2],
                  [AT.sis_marbrec + 0x18, 2],
                  [AT.sis_marbrec + 0x94, 2],
                  /* THE ACTOR ARRAY BY ITS OWN NAME. These two read
                     AT.sis_driverec + $866, which is $401302 only
                     because the six arrays happen to be contiguous:
                     a cell of its own reached through the cell
                     before it. The arrays are separate map cells and
                     the offsets inside this one are $18 and 3 * $60
                     + $18, which is what the ROM's own stride says. */
                  [AT.sis_actorrec + 0x18, 2],
                  [AT.sis_actorrec + 0x138, 2]],
        // First fire is frame 245, from the census.
        "warmup": 240,
        "answer": false
    },
    #{
        // $25B40 seeds a slot's windrose: clear the selector at
        // +$CA, fill the x and y component arrays at +$74 and +$84
        // from two ROM tables and zero the z array at +$94. Eight
        // words each. The rose starts FLAT and $1771E's rotation
        // tilts it into the surface, so this is a tile's tilt held
        // per slot as eight direction vectors.
        //
        // ONE LONG ARGUMENT, the record, at (0xc,SP) past the two
        // longs `movem.l {D3 D2}` saves. Both tables are the ROM's
        // own immediates, so there is nothing else to pass.
        //
        // THE WITNESSES ARE THE WRITTEN ARRAYS, through the
        // argument, so they follow the record wherever it is. Two
        // words of each array rather than all eight: entries 0 and
        // 1 are the ones the seed supplies, and $1771E derives the
        // other six from them.
        //
        // THE SIGN EXTENSION CANNOT BE WITNESSED, which is worth
        // knowing before someone writes a row believing it can.
        // slots.h warned that a byte with bit 4 set must arrive
        // negative before the shift - but at SIXTEEN BITS the two
        // spellings agree: `<< 11` carries only bits 0 to 4 into
        // the result, so bit 4 lands on bit 15 and the word comes
        // out negative either way. $FE signed is -2 << 11 = $F000;
        // unsigned it is 254 << 11 = $7F000, truncated to $F000.
        // MEASURED, by a teeth test that dropped the extension and
        // PASSED. Atari sign extends at $25B5C and the port
        // matches it, but no output can tell. The host block in
        // tests/test_slots.c is the honest place for that
        // assertion and it keeps it.
        //
        // WHAT THIS ROW DOES CATCH is the shift and the table: a
        // `<< 10` fails it on every word.
        // UNREACHABLE SINCE $259B4 WAS SUBSTITUTED, which is why both
        // board legs skip it: $25AAE was the only call site either gate
        // could see, and it is our own C now, so the ROM never enters
        // rom3_25b40 and ab_sub reports zero calls against the
        // control's one. What carries the routine instead is the
        // snapshot-call oracle in oracle_effects.rhai, which plants the
        // call rather than waiting for one, the planted cost row in
        // cycles_planted.rhai, and group G of tests/test_setup.c.
        //
        // THE SIGN ASSERTION LIVES IN THAT HOST GROUP, as the note
        // above says it should: tests/test_slots.c went to old-ports/,
        // and group G writes the eight expected words of each axis out
        // by hand, negatives included.
        "name": "25B40",
        "control": 0x25B40,
        "port": "sis_rose_seed",
        "unreachable": true,
        "nargs": 1,
        "inputs": [],
        // +$7A IS THERE FOR THE SIGN, and the ROM tables say why.
        // $1D3F4 reads 02 02 00 fe fc fe 00 04, so its first two
        // entries are both POSITIVE and a window over +$74 alone
        // cannot see a dropped sign extension - measured, by a
        // teeth test that passed when it should not have. Entries
        // 3 and 4 at +$7A are $FE and $FC. $1D3FC reads 02 fe fc
        // fe ..., so +$84 already covers a negative.
        "outputs": [[0, 4, 0x74], [0, 4, 0x7A],
                    [0, 4, 0x84], [0, 4, 0x94],
                    [0, 1, 0xCA]],
        "after": [],
        // First fire is frame 374, from the census.
        "warmup": 370,
        "answer": false
    },
    #{
        // $13068 drives one record of the $56-stride kind at
        // $400A9C through a mode dispatch: count the +$1C word down
        // and run the script at zero, bump one of two counter/limit
        // pairs, advance the +$3E cursor, and run the trailing
        // request unless +$1E holds 1. Flavor 3 first steps three
        // countdown pairs that live in work RAM, not in the record.
        //
        // ONE LONG ARGUMENT, the record, at (0x20,SP) past the
        // seven longs `movem.l {A5 A4 A3 A2 D4 D3 D2}` saves.
        //
        // THE WITNESSES GO THROUGH THE ARGUMENT, so they follow the
        // record rather than naming an address: the mode it leaves,
        // the countdown, both counter pairs, the flavor, and the
        // cursor triple at +$3E. A port that took the wrong arm of
        // the dispatch lands somewhere different in all of them.
        // WATCHED AT OUR OWN SYMBOL, since $12FD0 landed right
        // after this did. Its 25-entry drive loop was the only
        // thing reaching this entry, so rom3_13068 runs zero times
        // while the port still runs from inside our own $12FD0.
        // The control still watches Atari's entry and the sequences
        // correspond call for call - the sixty calls below survived
        // the change intact, which is the point of `watch`.
        //
        // AND THE NAME WOKE UP STALE: sis_13068 left with the other
        // ports, and the row named it for the whole time the routine
        // was Atari's. It is sis_drive_step in src/drive.c now.
        "name": "13068",
        "control": 0x13068,
        "watch": "sis_drive_step",
        "nargs": 1,
        "inputs": [],
        /* mode and the countdown on the way in, since the dispatch
           reads them and a differently-phased record would answer
           differently without the port being wrong */
        "before": [[0, 2, 0x1A], [0, 2, 0x1C]],
        /* +$3E AND +$46 HOLD CURSORS INTO CARRIED DATA, so both legs
           compare them as <cell>+<offset> rather than as addresses.
           Mode 3 and 4 point a record at sis_animempty to give it
           nothing to draw, and flavor $27 takes sis_drawreq_16658;
           Atari's copies are at $20C14 and $16658, ours wherever the
           link puts them, so without this the row reported 27 of 60
           calls differing on the addresses alone. */
        "outputs": [[0, 2, 0x1A], [0, 2, 0x1C], [0, 4, 0x20],
                    [0, 4, 0x3E, "rebase"], [0, 4, 0x46, "rebase"]],
        "after": [],
        "rebase": ["sis_animempty", "sis_drawreq_16658",
                   "sis_drawreq_24e2a"],
        // First fire is frame 371, from the census.
        "warmup": 365,
        "answer": false
    },
    #{
        // $12FD0, the setup helper that drives all 25. Gate on the
        // level word holding 2, sweep the player slots, plant a
        // record and copy $42 words into the redirect table, then
        // run $13068 over every drive record at $400A9C.
        //
        // NO ARGUMENTS: `movem.l {D4 D3 D2}` then straight to
        // `cmp.w (0x00400394).l`. Everything is its own literal, so
        // every witness here is a fixed address.
        //
        // THE WITNESSES ARE THE TWO CELLS IT CLEARS and the head of
        // the redirect table it copies into. The 25-entry drive
        // loop's effects are $13068's, and $13068 has its own row
        // of sixty calls - this row's job is the gate, the sweep
        // and the copy, not to re-prove the callee.
        "name": "12FD0",
        "control": 0x12FD0,
        // IT WOKE UP STALE, naming the port that left with the others.
        //
        // AND THEN THE SHIM STOPPED BEING ENTERED. $12FD0 has exactly
        // two callers, $10504 and $10FCE, and both are ports now, so
        // rom3_12fd0 is reached by nothing and `port` timed out. The
        // key has to be `watch`, which breaks at our own symbol.
        "watch": "sis_drive_tick",
        "nargs": 0,
        "inputs": [[AT.sis_level, 2]],
        "outputs": [],
        // THE DRIVE RECORDS WERE ADDED TO THE DORMANT ROW'S WINDOWS,
        // which were sis_rlinks alone. In attract the routine has no
        // writes of its own at all: the plant needs level 2 and a
        // region of 9 or 10, and the sis_rlinks copy needs sis_reccount
        // set. What it does here is hand 25 records to $13068, Atari's
        // code on both sides, so the records are where a wrong walk
        // shows - the first, the last, and the four bytes past the end.
        //
        // IT CATCHES THE DIRECTION AND NOT THE LENGTH, measured rather
        // than assumed: handing every step record 0 fails this row,
        // while stopping one record short and running one too long BOTH
        // PASS IT. Attract's drive records past the first few are dead,
        // so $13068 returns at once for each and writes nothing, and
        // the last record's window never varies. diff_12fd0.rhai stages
        // live records and catches both lengths.
        //
        // EIGHT BYTES IS THE MOST A WINDOW MAY BE. ab_sub's `rd` folds
        // a window into one integer a byte at a time, so a whole $56
        // record overflows the multiply and the gate dies in the
        // reader rather than reporting anything. The fields are the
        // ones $13068 writes: the status, the mode and the countdown
        // the differential watches.
        "after": [[AT.sis_rlinks, 4], [AT.sis_rlinks + 4, 4],
                  [AT.sis_driverec + 0x18, 4],
                  [AT.sis_driverec + 0x1C, 4],
                  [AT.sis_driverec + 24 * 0x56 + 0x18, 4],
                  [AT.sis_driverec + 24 * 0x56 + 0x1C, 4],
                  [AT.sis_driverec + 25 * 0x56, 4]],
        // First fire is frame 371 by the census, 372 by a breakpoint.
        "warmup": 365,
        "answer": false
    },
    #{
        // $28624 uploads the scores: walk the player slots while a
        // counter byte differs from the count word, and for each
        // slot whose request bit is set format the +$BC score long
        // and blit it, then clear the request byte.
        //
        // NO ARGUMENTS: `movem.l {A2 D3 D2}` then
        // `movea.l #0x400018,A2`. Every address is its own literal.
        //
        // THE REQUEST BYTE IS THE WITNESS WITH TEETH. The routine
        // CLEARS it, so a run that formatted nothing and a run that
        // formatted everything differ there, and it is read on the
        // way in as well - the bit mask decides which slots act, so
        // comparing the output without the input cannot tell a
        // wrong answer from a differently-phased one.
        //
        // The descriptor is sis_textdesc, which is NOT the
        // sis_blitdesc $286EE fills: two descriptors, $40041C and
        // $400434, and the map names both now.
        //
        // THE ROW NAMED A PORT THAT NO LONGER EXISTED. It asked for
        // `sis_28624`, which moved to old-ports/, and substituting the
        // routine turned that into a hard error rather than a quiet
        // skip: ab_cycles stops on a missing symbol. That is the good
        // case. The effects row for the same address named a port that
        // DID exist under its new name and reported agreeing probes
        // with no note behind them.
        "name": "28624",
        "control": 0x28624,
        // SAME TWO CALLERS AS $12FD0 AND THE SAME COLLAPSE: $106E2 is
        // in $10504 and $11016 in $10FCE, both ports, so the shim is
        // entered by nothing and this must watch our symbol.
        "watch": "sis_score_upload",
        "nargs": 0,
        "inputs": [[AT.sis_score_request, 1], [AT.sis_nslots, 2]],
        "outputs": [],
        "after": [[AT.sis_score_request, 1],
                  [AT.sis_textdesc, 2], [AT.sis_textdesc + 6, 1]],
        // First fire is frame 376, from the census.
        "warmup": 370,
        "answer": false
    },
    #{
        // $1815A, the attract chaser: walk a script of four-byte
        // entries through the cursor at $400446 - x tile, y tile,
        // speed, sound index - steering the slot toward each, and
        // arm the timer at $40075A when the script ends.
        //
        // ONE LONG ARGUMENT, the slot. Every address is the ROM's
        // own immediate: $400446 at $18218, $40075A at $1820A.
        //
        // THE WITNESSES ARE THE CURSOR AND THE TIMER, which are
        // fixed cells rather than anything at the argument, plus
        // the slot's own velocity pair - the steering is what the
        // routine is for and it lands at +$00 and +$04.
        //
        // ITS SOUND IS NOW PERFORMED, not just witnessed, which is
        // what let this be substituted at all. The row cannot see
        // that: $012A is Atari's own code on both sides and leaves
        // nothing in work RAM this can read.
        // WATCHED AT OUR OWN SYMBOL, one commit after this row was
        // written: $17F66 calls it at $17F8E and is substituted
        // now, so rom3_1815a is entered zero times while sis_1815a
        // still runs from inside our own driver. One long argument
        // in both, so the sequences line up.
        "name": "1815A",
        "control": 0x1815A,
        "watch": "sis_roll_chase",
        "nargs": 1,
        // THE CURSOR CANNOT BE COMPARED AND IS NOT A WITNESS HERE. It
        // held $2419E against our $43B7A once the script became a C
        // array: each leg's cursor points into its own copy of the same
        // 21 steps, so the VALUES differ by design while the steering
        // they produce agrees byte for byte. It was in `inputs` and in
        // `after`, and ab_sub reads both raw, so there is nowhere to
        // rebase it.
        //
        // WHAT IS LEFT STILL CARRIES THE ROUTINE: the velocity pair is
        // what the steering computes from the step it is on, so a
        // cursor off by a step would move the slot differently and show
        // up at +$00 and +$04. The timer is what a consumed waypoint
        // resets, so an advance that did not happen shows up there too.
        //
        // WHAT IS GONE is the cursor's stride, that an advance moves it
        // exactly four bytes. Nothing else witnesses it: no fixture
        // reads sis_chasecur and src/speed.c has no host test. See
        // project-sisyphus-1ywn for the test that would.
        "inputs": [],
        /* the velocity pair the steering writes */
        "outputs": [[0, 4, 0], [0, 4, 4]],
        "after": [[AT.sis_chasetimer, 2]],
        // First fire is frame 378, from the census.
        "warmup": 370,
        "answer": false
    },
    #{
        // $17F66, the marble driver: one slot down one of four
        // paths - dead, attract, steered or falling - dampened on
        // the way out. A +$18 of 2 or 3 returns IMMEDIATELY, before
        // even the dampener, which $17F6E and $17F78 test.
        //
        // THE ATTRACT WORD OUTRANKS EVERYTHING BELOW IT: when
        // $400390 holds 1 the chaser drives the slot and this
        // routine does nothing else. In attract that is the arm
        // the row sees, so what it witnesses is mostly the
        // chaser's effect reached through here.
        //
        // ONE LONG ARGUMENT at (0x10,SP).
        //
        // THE WITNESSES ARE THE SLOT'S VELOCITY PAIR, which every
        // live arm writes at +$00 and +$04, and the effort pair at
        // $4006A8 that the steered arm leaves. The status byte goes
        // in on the way IN because it decides the early return, and
        // a differently-phased slot would otherwise read as a
        // disagreement.
        "name": "17F66",
        "control": 0x17F66,
        /* WATCHED, NOT ENTERED, since $253EC was substituted. EVERY
           call site is inside $253EC - $2573A, $2575E and $257CC, arms
           0, 1 and 5 - and that routine is sis_player_step now, which
           reaches this port as a C call, so nothing executes the
           patched entry and a `port` row fails with "never reached
           rom3_17f66".

           THE CONTROL LEG IS UNCHANGED, so Atari's $253EC still enters
           the ROM's $17F66 and the 60 calls pair as before. */
        "watch": "sis_roll_accel",
        "port": "sis_roll_accel",
        "nargs": 1,
        "inputs": [[AT.sis_effortpair, 4]],
        "before": [[0, 1, 0x18], [0, 1, 0x1A]],
        "outputs": [[0, 4, 0], [0, 4, 4]],
        "after": [[AT.sis_effortpair, 4]],
        // First fire is frame 378, from the census.
        "warmup": 370,
        "answer": false
    },
    #{
        // $283C2 initialises the pen table: blank six words on each
        // of thirty rows, the first three and the last three $4E
        // apart, then paint a run of characters at positions from
        // three ROM tables. Both halves go through the BIOS, $224
        // for the row address and $218 for the poke.
        //
        // NO ARGUMENTS. The one branch in it is the player count at
        // $28412, which picks a twelve-entry column table or a
        // twenty-four-entry one.
        //
        // THE WITNESS IS THE VIDEO WINDOW, which is the only place
        // this routine's work lands - it writes nothing to work RAM
        // at all. $A03000 is the base and a row is $80 bytes on, so
        // the four six-byte pieces are the near three and the far
        // three blanked columns on row 0 and again on ROW 29. The
        // last row matters: with row 0 alone, dropping a whole row
        // from the loop PASSED, which is how these were chosen.
        //
        // THE PAINTED RUN IS A BOX PER PLAYER drawn in line
        // characters - $5F along the top, $DF down the side, $FF
        // and $1B at the corners, $5E along the bottom - at cols
        // $13..$17 for one player and at $D..$11 and $19..$1D for
        // two. THOSE COLUMN SETS ARE DISJOINT, so no single address
        // is painted under both arms. The control reads $1 from
        // $400396 here, so the ONE-PLAYER arm is the one that runs
        // and its box is covered whole: the top run, both sides,
        // and the bottom run. The four single words after it are
        // the two-player boxes' corners, so that arm is not blind
        // if a later frame takes it. A window packs into an integer
        // in ab_sub, so EIGHT BYTES IS THE CAP on one entry.
        "name": "283C2",
        "control": 0x283C2,
        // WATCH AND NOT PORT. Ghidra gives $283C2 exactly two
        // xrefs, $10524 and $10920, and both are inside $10504,
        // which is ours. Our C calls sis_border_draw directly, so
        // nothing ever enters the patched entry and a "port" key
        // reports "never reached rom3_283c2" instead of comparing
        // anything. "watch" names our symbol and still catches a
        // shim entry, since the shim jumps to it.
        "watch": "sis_border_draw",
        "nargs": 0,
        "inputs": [[AT.sis_nslots, 2]],
        "outputs": [],
        "after": [[0xA03000, 6], [0xA03000 + 0x4E, 6],
                  [0xA03000 + 0xE80, 6], [0xA03000 + 0xECE, 6],
                  [0xA03000 + 0x026, 8], [0xA03000 + 0x02E, 2],
                  [0xA03000 + 0x0AE, 2], [0xA03000 + 0x12E, 2],
                  [0xA03000 + 0x1A6, 8], [0xA03000 + 0x1AE, 2],
                  [0xA03000 + 0x022, 2], [0xA03000 + 0x03A, 2],
                  [0xA03000 + 0x1A2, 2], [0xA03000 + 0x1BA, 2]],
        // It fires ONCE, at frame 430, measured.
        //
        // 1.55x: ROM 19873 cycles against our 30849, measured.
        //
        // THE RATIO IS THE BIOS CALL, not the stores. It is C
        // bios_vaddr against the ROM's own, across 180 blanks and 12
        // pokes, and the routine runs ONCE per game, so even the whole
        // 31k is under a third of one frame. NOT a hot path.
        //
        // The 2.07x this row used to carry - 41252 cycles - was the
        // port now in old-ports/, which reached the same tables from
        // literal addresses in the C. Naming them as map cells cost
        // nothing and the rewrite took a quarter of the cycles off.
        "warmup": 365,
        "answer": false
    },
    #{
        // $1344C is the pending-draw commit: it paints a strip into
        // the tile layer, copies the word run behind it into
        // sis_rlinks, publishes sis_drawn_frame and clears the head.
        //
        // COST ONLY, AND abtest IS OFF ON A MEASUREMENT. Over the
        // first 1170 frames of attract sis_upload is entered 400 times
        // and the request is live on EXACTLY ONE of them, gate 1 with
        // flavor $11. An A/B of the state would therefore agree that a
        // null stayed null 399 times out of 400 and would keep
        // agreeing if both painting arms were deleted outright - the
        // shape AGENTS.md calls a check that cannot fail. The cost is
        // a different question and a fair one: the null path is the
        // hot path at 400 calls, and this gate measures it.
        //
        // WHAT PINS THE BEHAVIOR INSTEAD is diff_1344c.rhai, which
        // stages a request rather than waiting for one. It is
        // teeth-tested: reading the two-byte header as a word reddens
        // its first vector at once.
        //
        // WATCH AND NOT PORT, for the reason $283C2 above gives. The
        // single xref is $10564, inside $10504, which is ours, so our
        // C calls sis_upload directly and the patched entry is never
        // executed.
        "name": "1344C",
        "control": 0x1344C,
        "watch": "sis_upload",
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "abtest": false,
        "answer": false
    },
    #{
        // $16F6C is the level build's row painter: $20 playfield rows
        // decoded through $1A668 straight into video RAM, or $21 shifted
        // ones on level 4.
        //
        // COST ONLY, AND ONE CALL. Measured 2026-12-28: over attract
        // sis_paint_rows is entered ONCE, at frame 369 on level 0, and
        // not again inside the next 60 frames. Both of its callers,
        // $1A236 and $10504, build a level, so that is the shape and not
        // a sampling artifact.
        //
        // WHY NOT AN A/B OF THE STATE. The witness would have to be the
        // playfield, through `after` at fixed addresses, and on this
        // board that is worth less than it sounds: the bitstream at
        // $800E4 is inside the Slapstic window and reads open bus, so
        // the decode varies only with the PEN. diff_16f6c.rhai already
        // compares every painted row against the decode its own pen
        // gives, on four staged vectors including both level 4 arms, and
        // it is teeth-tested on four breaks - swapping the two streams,
        // a pen pointer that never advances, one that advances by two,
        // and a missing level 4 shift. A one-shot row over the same
        // open-bus decode would add the game's own header and nothing
        // else, on the frame margin AGENTS.md warns a one-shot row
        // lives on.
        //
        // WATCH AND NOT PORT. Both xrefs, $10638 and $1A274, sit inside
        // routines that are ours, so our C calls sis_paint_rows directly
        // and the patched entry is never executed.
        "name": "16F6C",
        "control": 0x16F6C,
        "watch": "sis_paint_rows",
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        "calls": 1,
        "abtest": false,
        "answer": false
    },
    #{
        // $15A12 plants the steel marbles this level calls for and
        // then sweeps away the one the marble has left behind. Two
        // byte arguments, a class pair the caller derives from the
        // scroll position: c1 takes the range test against a list
        // entry's two span bytes and c2 the equality test, so the
        // pair together says the marble has just crossed a
        // boundary the entry names.
        //
        // WARMED PAST LEVEL 1 ON PURPOSE. The census says one call
        // at frame 371 and that call is VACUOUS: level 1's spawn
        // list at $22706 is empty, so the walk reads the $FF
        // terminator and returns having done nothing. Measured on
        // the genuine ROM, attract plants its first marble at frame
        // 2031 and its second at 2618 - $15B08 writing $400A38 and
        // then $4009BC - which is the enemy marble appearing in
        // attract's level 2 demo. A row warmed to 370 would have
        // agreed about nothing at all.
        //
        // THE WITNESSES ARE BOTH RECORDS, four windows each: the
        // status/index/mode/region run at +$18, the position
        // pair the spawn writes at +$0C, the two graph pointers at
        // +$6E, and the trigger span at +$76. The span matters
        // twice over - it is what the kill sweep queries, and
        // level 2's first entry is the one $15A9A special-cases by
        // taking $10 off it.
        "name": "15A12",
        "control": 0x15A12,
        // A WATCH ROW SINCE $144E4 WAS SUBSTITUTED: sis_scroll_cross
        // calls this directly, so rom3_15a12 is never entered. Its
        // other call sites are all inside routines that are still
        // Atari's, which is why the row survived until now.
        "watch": "sis_marble_spawn",
        "nargs": 2,
        "inputs": [[AT.sis_level, 2]],
        "outputs": [],
        // +$6E AND +$72 ARE POINTERS INTO A CARRIED GRAPH, so they are
        // compared as an offset into the named object. They were one
        // eight-byte read and are two four-byte ones, because a pair
        // read as a single value cannot be rebased.
        "rebase": ["sis_marbpath0", "sis_marbpath1", "sis_marbpath2",
                   "sis_marbpath3"],
        "after": [[AT.sis_marbrec + 0x18, 4], [AT.sis_marbrec + 0x0C, 8],
                  [AT.sis_marbrec + 0x6E, 4, "rebase"],
                  [AT.sis_marbrec + 0x72, 4, "rebase"],
                  [AT.sis_marbrec + 0x76, 4],
                  [AT.sis_marbrec + 0x7C + 0x18, 4],
                  [AT.sis_marbrec + 0x7C + 0x0C, 8],
                  [AT.sis_marbrec + 0x7C + 0x6E, 4, "rebase"],
                  [AT.sis_marbrec + 0x7C + 0x72, 4, "rebase"],
                  [AT.sis_marbrec + 0x7C + 0x76, 4]],
        // The first plant is frame 2031, measured on the ROM.
        "warmup": 2020,
        "answer": false
    },
    #{
        // $14C46 plants the Marble Munchers this level calls for and
        // then sweeps away the one the marble has left behind. It is
        // $15A12's routine with different constants - same level
        // index, same $FF-terminated list of 8-byte entries, same
        // node tile shifted into the head's position pair - and the
        // two rows are deliberately shaped alike.
        //
        // WARMED PAST LEVEL 1, same trap as $15A12: level 1's list
        // at $2257A is empty, so an early call walks to the $FF and
        // returns. Measured on the genuine ROM, attract plants TWO
        // Munchers at frame 2446 and a third at 2462, which is
        // $14D18 writing $40143A and $4013DA together and then
        // $40137A. Warming to 2435 catches the double plant, so one
        // call witnesses two records being built.
        //
        // THREE OF THE FOUR RECORDS ARE WITNESSED, which is what
        // level 2's list holds. Four windows each: the
        // status/index/mode/region run at +$18, the position
        // pair at +$0C, the two graph pointers at +$4A, and the
        // trigger span at +$52. MODE IS PART OF THE FIRST WINDOW on
        // purpose - $14D1E clears it on every plant, and that is the
        // measurement i19p turns on.
        // A WATCH ROW SINCE $144E4 WAS SUBSTITUTED, the third of its
        // callees to lose its shim to it. ab_sub had already retired
        // this row under drift, so check-sub stayed quiet when the
        // entries stopped arriving; ab_cycles is what reported it, as
        // "not reached", because a routine that reports no number at all
        // is a failure there rather than a row that passes.
        "name": "14C46",
        "control": 0x14C46,
        "watch": "sis_actor_spawn",
        "nargs": 2,
        "inputs": [[AT.sis_level, 2]],
        "outputs": [],
        "after": [[0x401302 + 0x60 + 0x18, 4], [0x401302 + 0x60 + 0x0C, 8],
                  [0x401302 + 0x60 + 0x4A, 8], [0x401302 + 0x60 + 0x52, 4],
                  [0x401302 + 0xC0 + 0x18, 4], [0x401302 + 0xC0 + 0x0C, 8],
                  [0x401302 + 0xC0 + 0x4A, 8], [0x401302 + 0xC0 + 0x52, 4],
                  [0x401302 + 0x120 + 0x18, 4], [0x401302 + 0x120 + 0x0C, 8],
                  [0x401302 + 0x120 + 0x4A, 8], [0x401302 + 0x120 + 0x52, 4]],
        // The double plant is frame 2446, measured on the ROM.
        //
        // RETIRED when $13334's context was dropped, and not for a
        // fault of its own - it passed on all 12 calls until then.
        // sis_pubreq loads its nine cells as immediates now instead
        // of dereferencing a context, so its body costs differently
        // and it runs EVERY FRAME through $13068's port; by this
        // row's warmup of 2435 that has moved the whole timeline.
        // The tell is the header, not the diff: the control makes 12
        // calls by frame 2710 and the substituted run 13 by 2743.
        // Arguments and reads agree on every compared call and 11 of
        // 12 written regions match exactly - the one that differs is
        // a Muncher's packed position, the same arc sampled 33 frames
        // along. Measured by ab_cycles still.
        "abtest": false,
        "warmup": 2435,
        "answer": false
    },
    #{
        // $12DFA arms the scripts this level calls for and unplants
        // the ones the marble has left behind. The fifth spawner,
        // and the one that plants BEHAVIOUR: the records at
        // $400A9C are sis_drive_rec, which $12FD0 ticks and $12896
        // runs, so an entry hands over a SCRIPT.
        //
        // NO UNUSUAL WARMUP NEEDED, unlike $17346. Every level's
        // list has entries and level 1's has THIRTEEN, so attract
        // exercises it immediately: three records plant at frame
        // 371, measured, all three from $12F76 inside sis_recctl.
        //
        // THREE RECORDS WITNESSED, three windows each: the
        // status/index/mode/flavor run at +$18, the script pair at
        // +$36 - script and script_src, which is what sis_recctl
        // sub-op 0 actually installs - and the trigger span at
        // +$52, which is all THIS routine writes directly before
        // delegating. A break confined to the span would be
        // invisible in the first two windows.
        //
        // THE RANDOM ARM IS NOT COVERED, and the teeth test is how
        // that is known: breaking span_hi in the null-pointer arm
        // PASSED, breaking it in the fixed arm failed on all three
        // records. Every level 1 entry carries a real pointer, so
        // attract never takes the arm that picks one of the four
        // $1DED8 sub-tables. diff_12dfa covers it instead.
        //
        // What the fixed arm does witness is exact: the three
        // records come back with script_src $1DE9E, $1DA22 and
        // $1DA3A and band $00..$0D, which is the FIRST list read
        // straight out of the ROM at $1DF26. The level word is zero
        // based and this is directory entry 0, which earlier wording
        // here called level 1.
        //
        // THE PORT IS sis_drive_scroll, written from the ROM in
        // src/drive.c. The tables are not parameters and not a context
        // field: $1DEC0 and $1DED8 are map cells, sis_spawndir and
        // sis_spawnroll, read at their own addresses. `nargs` stays 2
        // because rom3_12dfa is what the patched call sites enter and
        // the two longs it is handed are unchanged.
        //
        // 0.83x: ROM 17,023 cycles against 14,203 on 12 of 12. The
        // figure this comment carried before was 1.06x against 18,147,
        // measured on a port that is gone, and the warning it carried
        // with it named two files that went to old-ports/ with it. What
        // replaced them calls sis_drive_holds and sis_drive_op in the
        // same translation unit, so the cross-TU calls that cost the
        // old reading are not there to undo.
        // A WATCH ROW SINCE $144E4 WAS SUBSTITUTED, the fifth routine to
        // lose its shim to its own caller. sis_scroll_cross calls
        // sis_drive_scroll directly, so nothing enters rom3_12dfa and a
        // port row fails on "never reached". The row is worth MORE this
        // way: `nargs` now compares the two bands OUR caller computed
        // against the ones Atari's did, which is the board oracle for
        // $14500's shift and $144FE's origin subtraction.
        "name": "13EE6",
        "control": 0x13EE6,
        // OUR HEADERS MAP ONTO ATARI'S, in the reads: since
        // the terrain was carried this leg carries
        // sis_lN_header where the control carries $2BEE2, and
        // nothing else about the call changed. Mapped rather
        // than masked, so a wrong entry still differs.
        "levelptr": true,
        // NOTHING ENTERS THE SHIM. $13EE6 has no direct caller in the
        // cartridge - substitute.py reports it as reached only
        // indirectly - and our own sis_frame_drive calls the symbol,
        // so a `port` row would fail on "never reached".
        "watch": "sis_frame_scroll",
        "nargs": 0,
        /* sis_drawn_frame HOLDS A CURSOR INTO CARRIED DATA, so it is
           compared as <cell>+<offset>. 7a79261 turned 43 raw cartridge
           addresses in the script stream into named arrays, all of them
           landing in a record's +$3E, which is where this cell's value
           comes from: the control reads Atari's $16658 and we read our
           own copy. sis_draw_rec above needs none of this - a record
           address is RAM and the same on both legs. */
        "inputs": [[AT.sis_level, 2], [AT.sis_nslots, 2],
                   [AT.sis_lvlrec, 4], [AT.sis_draw_rec, 4],
                   [AT.sis_drawn_frame, 4, "rebase"]],
        "outputs": [],
        "rebase": ["sis_animempty", "sis_drawreq_16658",
                   "sis_drawreq_24e2a"],
        // EVERY CELL THE ROUTINE DECIDES, and the row buffer the two
        // halves share. sis_camtotal and sis_yscroll are the camera,
        // the four scroll bytes are the decision, and sis_tilerow is
        // what the paint half built for the next frame to blit.
        "after": [[AT.sis_yscroll, 2], [AT.sis_camtotal, 4],
                  [AT.sis_scroll_dir, 1], [AT.sis_row_request, 1],
                  [AT.sis_scroll_armed, 1], [AT.sis_scroll_step, 1],
                  [AT.sis_scroll_pending, 2], [AT.sis_tilerow, 72]],
        // $13EE6 answers nothing: sis_rom_13ee6 was declared void and
        // sis_frame_drive never read a return.
        "answer": false,
        "warmup": 370,
    },
    #{
        "scriptptr": true,
        "name": "144E4",
        "control": 0x144E4,
        // OUR HEADERS MAP ONTO ATARI'S, in the reads: since
        // the terrain was carried this leg carries
        // sis_lN_header where the control carries $2BEE2, and
        // nothing else about the call changed. Mapped rather
        // than masked, so a wrong entry still differs.
        "levelptr": true,
        // AND NOW IT HAS LOST ITS OWN SHIM THE SAME WAY, one level
        // up: $10504 is a port, and our sis_round_start calls
        // sis_scroll_cross directly at both $105DC and $105F8. The
        // third caller was $14460 in $13EE6, which entered rom3_144e4
        // while that routine was Atari's; sis_frame_scroll is a port
        // now and calls this symbol directly too, so NOTHING enters
        // the shim any more and `watch` is the only key that works.
        "watch": "sis_scroll_cross",
        "nargs": 2,
        "inputs": [[AT.sis_level, 2], [AT.sis_lvlrec, 4]],
        "outputs": [],
        // THE SAME DRIVE RECORDS $12DFA's ROW WATCHES, on purpose. This
        // routine writes exactly one cell of its own, sis_planter_gate,
        // and only on level 4, which attract never reaches; everything
        // else it does it does through five callees. So the witness has
        // to be a callee's, and the drive records are the deepest of
        // them. What this row adds over $12DFA's is the cycle cost of
        // the whole announcement and the comparison of the two
        // positions it is handed.
        "after": [[AT.sis_driverec + 0x18, 4], [AT.sis_driverec + 0x36, 8],
                  [AT.sis_driverec + 0x52, 4],
                  [AT.sis_driverec + 0x56 + 0x18, 4],
                  [AT.sis_driverec + 0x56 + 0x36, 8],
                  [AT.sis_driverec + 0x56 + 0x52, 4],
                  [AT.sis_planter_gate, 1]],
        // $12DFA's first plant is frame 371 and this is its caller.
        "warmup": 365,
        "answer": false
    }
,
        #{
        /* $1464A - THE COLD-BOOT INIT, and the one row in this table
         * that compares a routine the board enters exactly ONCE.
         *
         * IT CAN BE PAIRED BECAUSE IT IS AT THE BOOT, which $100E0's
         * row below already says in its own words: at frame 245 the two
         * images have run identical code from reset, so the usual
         * free-running drift has not started yet. Measured: the entry
         * is frame 245 cycle 87652 and the return is frame 306.
         *
         * ONE CALL, AND THE LOOP STOPS ITSELF. `calls` is 60 for every
         * row, and the search for a second entry costs one 60-frame
         * window and then breaks, so a one-shot needs no knob.
         *
         * `retframes` IS NOT OPTIONAL HERE. The call spans 61 frames,
         * which is past the 60-frame default: both legs would record
         * `returned: false` with an EMPTY window and the row would
         * compare nothing against nothing. That is exactly how $16EC6
         * passed with a wrong cell in it, and ab_sub now throws rather
         * than passing, but only because this knob exists to widen.
         *
         * WHAT THE WINDOW LEAVES OUT IS THE INTERRUPT'S. The window is
         * read AFTER the return, so 61 frames of VBLANK have run over
         * it: sis_inputdbnc is refolded every frame by $2893C, the
         * palette cycle steps sis_palcyc_phase and sis_palcyc_pre,
         * $28A96 ticks sis_countdown and the display drain moves
         * sis_dispq's cursor. Those four are this routine's writes and
         * none of them is still this routine's by the time the window
         * opens, so they are left to diff_1464a, which reads them at
         * the return itself. What is named below has no other writer
         * between the entry and the return.
         *
         * THE TWO BRANCH CELLS ARE THE INPUTS. On a healthy board
         * sis_faultcode is $FF and sis_snd_disable is already zero, so
         * BOTH banner blocks are skipped and this row covers the live
         * path only. The three paths through the fault block and the
         * sound-board wait are diff_1464a's, which stages all four.
         *
         * AND A CLEAR AT COLD BOOT IS NOT A WRITE THIS ROW CAN SEE.
         * The BIOS self test leaves work RAM zeroed, so every `clr`
         * in the prologue stores zero over zero: deleting the marble
         * status clear outright passes this row, measured, because
         * both legs read the same 0 either way. That is a non-
         * difference and not coverage, and it is why the named cells
         * below lean on the ones seeded to a VALUE - $FF in the two
         * pulse cursors, 1 in sis_nslots, the counter answers at the
         * end. diff_1464a stages $5A across both record arrays before
         * it enters, which is what actually checks the clears; the
         * same deletion fails its "clears marble 0 status" vector. */
        "name": "1464A",
        /* WATCHED, NOT ENTERED. $117B2 is sis_main_loop and calls the
         * port directly, so nothing reaches the entry patch. */
        "watch": "sis_boot_init",
        "control": 0x1464A,
        "nargs": 0,
        "inputs": [[AT.sis_faultcode, 1], [AT.sis_snd_disable, 2]],
        "outputs": [],
        /* The prologue's own cells, both slots and both marble records,
         * and the two counter answers at the end. */
        "after": [[AT.sis_yscroll, 2], [AT.sis_yscroll_live, 2],
                  /* $400006 through $40000B: the request byte, the arm
                   * byte and the step byte, with the three unclaimed
                   * bytes between them that the word writers clear. */
                  [AT.sis_row_request, 6],
                  [AT.sis_nslots, 2], [AT.sis_score_request, 1],
                  [AT.sis_ram_45c, 2], [AT.sis_attract_count, 1],
                  [AT.sis_ram_3b2, 1], [AT.sis_ram_3b4, 1],
                  [AT.sis_snd_state, 1], [AT.sis_snd_timer, 2],
                  [AT.sis_attract_jingle, 1],
                  [AT.sis_slots + 0x18, 1], [AT.sis_slots + 0x6E, 1],
                  [AT.sis_slots + 0x70, 2], [AT.sis_slots + 0xC0, 3],
                  [AT.sis_slots + 0xE2 + 0x18, 1],
                  [AT.sis_slots + 0xE2 + 0x6E, 1],
                  [AT.sis_slots + 0xE2 + 0x70, 2],
                  [AT.sis_slots + 0xE2 + 0xC0, 3],
                  [AT.sis_marbrec + 0x18, 1],
                  [AT.sis_marbrec + 0x7C + 0x18, 1],
                  [AT.sis_coinmode, 2], [AT.sis_ram_3dc, 2]],
        /* The entry is frame 245, measured on the stock image. */
        "warmup": 240,
        "retframes": 120,
        /* NO CYCLE COUNT, AND NO PLANTED ROW EITHER, which are two
         * separate facts about the same call.
         *
         * check-cycles: the call spends 61 frames, nearly all of it in
         * the pacing, so ab_cycles.rhai's note on this key is where the
         * reasoning lives. Taking the key off fails the gate.
         *
         * check-effects and check-cycles-planted: BARRED, not merely
         * skipped. src/pace.h says it outright for $28DEA - both plant
         * their call with interrupts OFF, and sis_frame_wait does not
         * return until an interrupt has run - so a row here would HANG
         * the gate rather than fail it. $1464A reaches that wait
         * through sis_frame_hold on every path, so it inherits the
         * bar. What covers the writes instead is diff_1464a, which
         * steps over the pacing by hand. */
        "framepaced": true,
        "answer": false
    }
,
        #{
        "scriptptr": true,
        "name": "12DFA",
        "control": 0x12DFA,
        "watch": "sis_drive_scroll",
        "nargs": 2,
        "inputs": [[AT.sis_level, 2]],
        "outputs": [],
        "after": [[AT.sis_driverec + 0x18, 4], [AT.sis_driverec + 0x36, 8],
                  [AT.sis_driverec + 0x52, 4],
                  [AT.sis_driverec + 0x56 + 0x18, 4],
                  [AT.sis_driverec + 0x56 + 0x36, 8],
                  [AT.sis_driverec + 0x56 + 0x52, 4],
                  [AT.sis_driverec + 0xAC + 0x18, 4],
                  [AT.sis_driverec + 0xAC + 0x36, 8],
                  [AT.sis_driverec + 0xAC + 0x52, 4]],
        // The first plant is frame 371, measured on the ROM.
        "warmup": 365,
        "answer": false
    }
,
        #{
        /* $160F6 - WHAT THE MARBLE IS RESTING ON. Takes the slot at
         * $8(A6) and the ground height at $C(A6), scans the display
         * block's four directions and four diagonals against the
         * extent table into an 8-BIT SUPPORT MASK, and then either
         * settles the slot on it (+$36 = 1, +$37 = the mask, the
         * anchor tile at +$2E/+$30) or, when nothing holds it up,
         * decides it has fallen: +$36 = 2 and the $45 sound.
         *
         * RETIRED FROM ab_sub, and the first row retired for this
         * reason rather than for a fault. Its second argument is the
         * ground height, a ramp falling $8000 a frame, so the frame
         * our cycle cost shifts the substituted run by is enough to
         * make the control's call N carry the value of our call N-1 -
         * every call differs, with nothing wrong. The cells it writes
         * are that same fall one step along, so +$08 and the +$30
         * anchor differ by exactly one step too. ab_cycles still
         * measures it.
         *
         * RETESTED WHEN THE ROUTINE WAS PORTED, as a stale retirement
         * should be, and it reports 23 calls agreeing. THAT PASS IS
         * VACUOUS AND THE ROW STAYS RETIRED BECAUSE OF IT: outputs and
         * after are both empty and answer is false, so the row watches
         * one input byte and nothing any computation here could
         * change. Two breaks were tried against it - the $60000 fall
         * threshold raised tenfold, and bit 0 of the mask losing its
         * lower height bound - and it reported 23 calls agreeing
         * through both. Giving it real `after` cells is what would
         * make it a check, and that is when the ramp above starts
         * biting again. diff_160f6 catches both breaks today.
         *
         * src/slots.h CARRIED THE FULL REASONING and is gone: the
         * slots module dissolved and nothing replaced that file. */
        "name": "160F6",
        "control": 0x160F6,
        /* WATCH AND NOT PORT, because the one caller is substituted
         * too: $12434 is the only JSR to $160F6 in the ROM, and it
         * lives in the stretch src/roll.c ports, so our side calls
         * sis_support by symbol and NEITHER the entry JMP at $160F6
         * NOR the shim at $301B4 is ever entered. Both were probed
         * at the warmup below and neither fires; sis_support does,
         * at frame 376. The row therefore measures the port itself
         * and pays no wrapper, which is what `watch` is for. */
        "watch": "sis_support",
        "nargs": 2,
        "inputs": [[AT.sis_supmask, 1]],
        "outputs": [],
        "after": [],
        "abtest": false,
        /* WARMUP 370 AND NOT 555, which reported "not reached" and
         * failed check-cycles when this routine was substituted.
         * The calls are dense but they are EARLY: in plain attract
         * on the stock set the entry is taken at frames 378, 380,
         * 382 and on every second frame to 408, so a warmup of 555
         * starts past the run and ab_cycles' eight 60-frame hops
         * cover 555 to 1035 and find nothing. 370 lands just before
         * the first of them. Measured, not guessed. */
        "warmup": 370,
        "answer": false
    },
    #{
        // $1B5C2 folds a slot's velocity through the support flags:
        // each component goes through abs or negative abs depending
        // on which way the slot is supported, a changed component
        // is published with its position snapshot, and if anything
        // changed at all the bounce sound is requested.
        //
        // ONE ARGUMENT, the slot, which the port already took first.
        //
        // THE WITNESSES ARE THE VELOCITY PAIR the fold rewrites and
        // THE TWO CHANGED FLAGS at $400666 and $400668, which are
        // the only things it sets outside the slot. The flags are
        // what the sound request keys on, so a fold that moved a
        // component without recording it would show up there and
        // not in the velocities.
        //
        // THE SUPPORT FLAGS GO IN ON THE WAY IN. They live in the
        // display block and decide which way each component folds,
        // so two runs that disagreed about them would look like a
        // velocity bug rather than a different input.
        /* RETIRED FROM ab_sub when $160F6 was substituted, and not for
         * a fault of its own - it passed on all 24 calls before that.
         * $160F6 runs inside the marble's own update, so our cost
         * there moves the whole simulation: the control makes 24 calls
         * by frame 662 and the substituted run 26 by frame 665, and
         * the velocities this row reads are the same arc sampled at a
         * different moment. Measured by ab_cycles still. */
        "name": "1B5C2",
        "control": 0x1B5C2,
        "port": "sis_bounce",
        "nargs": 1,
        "inputs": [[AT.sis_dir0, 2]],
        "before": [[0, 4, 0], [0, 4, 4]],
        "outputs": [[0, 4, 0], [0, 4, 4]],
        "after": [[0x400666, 1], [0x400668, 1]],
        // WARMED TO 555, NOT 370, and the teeth test is why. At
        // 370 the marble is not touching anything: disabling the X
        // publish OUTRIGHT still passed on all 60 calls, so no fold
        // fired and the row witnessed nothing. Measured on the ROM,
        // the X changed flag at $400666 is first set at frame 562
        // by $1B8B6, which is the first real bounce in attract.
        "abtest": false,
        "warmup": 555,
        /* UNREACHABLE SINCE $121B8 WAS SUBSTITUTED, measured rather
         * than assumed: a read watch on $1B5C2 over frames 300-420 of
         * attract fires zero times now, where the shell's chain was
         * the only thing entering it. The cost moved to
         * cycles_planted.rhai, which plants the call and so does not
         * depend on the game entering it at all. */
        "unreachable": true,
        "answer": false
    }
    // $1BBAA HAS NO ROW, and a row was written and then removed
    // rather than guessed at. It agreed on 60 calls and then a
    // teeth test showed the agreement was EMPTY: inverting its
    // flag test - which flips the control flow on every one of
    // those calls - still passed.
    //
    // THE REASON IS THAT IT WRITES NOTHING IN ATTRACT. $10FAC arms
    // $40076C at frame 378 and nothing clears it through frame
    // 2800, so the deeper gate always refuses and the stamping arm
    // never runs. A routine that takes no arguments, returns void
    // and writes nothing has no window an A/B row can compare, so
    // no warmup rescues this one.
    //
    // diff_1bbaa.rhai drives it directly instead, which is the
    // arrangement $17346 has for the same kind of reason.
    // $14966 AND $1493C ARE SUBSTITUTED AND NEITHER HAS A ROW, and
    // the pair is the reason: $14950 inside $1493C is $14966's ONLY
    // call site, so once the caller is ours too the genuine entry is
    // never entered and ab_sub says so outright - "the substituted set
    // never reached rom3_14966". A callee's row cannot outlive the
    // substitution of its caller.
    //
    // THE ROW EXISTED AND WAS RUN FIRST, which is how its worth is
    // known: 60 calls agreed, and FOUR teeth tests showed they agreed
    // about almost nothing. Breaking the chase blend, the no-match arm,
    // the sequence advance and the counter bump each PASSED; only
    // breaking the +$18 dead-slot test itself failed, on call 0, with
    // the control writing nothing at all. Every call returned at
    // $1496E, so the row witnessed that one branch.
    //
    // THE REASON IS THE WINDOW, NOT THE GAME. An earlier note here
    // said "attract has no live Marble Muncher", and that is FALSE:
    // attract's LEVEL 2 demo runs them, and the banner even says
    // DANGER: MARBLE MUNCHER. Measured on the genuine ROM, at frame
    // 2700 three of the four $401302 records are live - +$18 of 1 on
    // records 1, 2 and 3 - while every type $0E record is dead. The
    // row simply warms up in level 1, where they are not.
    //
    // The enemy marble enters around frame 2000, which is where
    // level 2's demo begins; frame 2700 is simply where this was
    // sampled.
    //
    // So a row over this pair CAN be made to witness the chase: warm
    // up past frame ~2000 and the live path runs. That is the fix if
    // one is ever wanted, rather than concluding attract cannot
    // reach it.
    //
    // SO THE COVERAGE IS WHERE IT BELONGS. diff_14966's J0 to J18 pin
    // all three blocks against Atari - J11 to J18 added before the shim
    // for exactly this reason, and J14 caught a real divergence in the
    // divide - and diff_1493c pins the four addresses and the count.
    // src/rom3.c carries the measurements.

    // $180BE IS SUBSTITUTED AND HAS NO ROW, the fourth after $1216A,
    // $1A7A8 and $1605C, and src/rom3.c carries the measurements. The
    // row was written and run rather than reasoned away: it fails on
    // the INPUTS, which is drift, not the port. See that note before
    // writing another one.
    ]
}
