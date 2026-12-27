| Shims that have to be assembly, because the C cannot say what they do.
| Copyright (C) 2026.
| SPDX-License-Identifier: GPL-2.0-or-later
|
| ONE SHIM SO FAR, and the reason it exists took a board oracle to find.
|
| $13A98 ANSWERS IN THE LOW WORD OF %d0 AND LEAVES THE HIGH WORD ALONE.
| Its first instruction on the seed is `move.w $4003A6,%d0` at $13AA2 and
| nothing in its 68 bytes touches the other half, so a caller gets back a
| long whose top word is WHATEVER THAT CALLER LAST PUT IN %d0. Twenty
| call sites, and they do not all read it as a word:
|
|   - $19664, in $1960E, is `jsr (%a3)` and then `tst.l %d0` at $19666.
|     The branch it feeds plants $10 in the record's +$26 and clears both
|     longs at its head, and it is reached only when a kind 9 record
|     draws a zero. With Atari's own routine the high word there is 0 and
|     the test is the answer; with a C port returning int16_t the high
|     word is whatever the compiler left, the test is non-zero whatever
|     the draw said, and the branch never runs.
|
|   - $188D4 and $188FA, in $1881C, are the same `tst.l` and go the other
|     way: there the caller's own `moveq #-1,%d0` makes the long non-zero
|     every time, which is written up in src/enemy.c.
|
| THIS IS WHAT THE EFFECTS ORACLE CAUGHT. $194BA's row failed on probe
| 35, record 6, with 13 bytes differing: +$26 read $10 on the stock
| machine and $08 on ours, and the two record longs at +$00 and +$04 were
| cleared on one side and not the other. Those are exactly the four
| stores behind $1966A's branch. The C port of $13A98 is faithful - the
| answers agree - and the divergence was entirely in a register half that
| no C declaration can describe.
|
| So the shim keeps the caller's high word and merges the answer into the
| low one. The saved long goes on the stack rather than in a register
| because sis_rand is free to clobber every scratch register there is,
| and writing the answer into its low half means the merge costs no
| register at all.
|
| %d2 THROUGH %d7 AND %a2 THROUGH %a6 ARE SAFE without help here:
| sis_rand is an ordinary C function and GCC's m68k ABI preserves them,
| which is also what Atari's routine does by hand at $13A98 and $13ADA.

    .section .rom3_shim,"ax",@progbits
    .align 2
    .global rom3_13a98
rom3_13a98:
    move.l %d0,-(%sp)             | the caller's %d0, for its high word
    move.l 8(%sp),-(%sp)          | the bound, from the caller's 4(%sp)
    jsr sis_rand
    addq.l #4,%sp                 | drop the argument; the ROM's callers
                                  | pop their own, and so does this
    move.w %d0,2(%sp)             | the answer into the saved long's low
                                  | half, big-endian: high word at 0(%sp)
    move.l (%sp)+,%d0             | caller's high word : our answer
    rts

| $10116, THE VBLANK HANDLER, is a shim that is only a jump.
|
| Every other entry in this image is a function the ROM calls and
| returns from. This one the CPU ENTERS with an exception frame already
| pushed, and it has to leave through `rte`. The handler itself is C,
| sis_vblank_isr in src/pace.c, carrying GCC's `interrupt_handler`
| attribute so that GCC writes the register saves and the `rte`.
|
| SO WHY A THUNK AT ALL, rather than letting the entry JMP land on the C
| function directly? Because the redirect is discovered by `nm` looking
| for a symbol spelled rom3_<address>, and the address it records is
| that symbol's own. Naming the C function rom3_10116 would satisfy the
| tooling and lose the readable name; aliasing is a second symbol at one
| address, which reads as a trick at the point where somebody is trying
| to understand an interrupt path. A jump is six bytes and about twelve
| cycles once a frame, and it says what is happening.
|
| NAME THE EDIT THAT MAKES THIS FAIL: point the jump somewhere else, or
| change it to `jsr`. The first breaks every frame, and the second
| returns through `rts` with an exception frame still on the stack,
| which the differential's own first vector catches.

    .section .rom3_shim,"ax",@progbits
    .align 2
    .global rom3_10116
rom3_10116:
    jmp sis_vblank_isr
