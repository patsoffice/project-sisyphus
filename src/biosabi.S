| Sisyphus BIOS call shim.
| Copyright (C) 2026.
| SPDX-License-Identifier: GPL-2.0-or-later
|
| uint32_t bios_perform(uint32_t thunk, uint32_t nargs,
|                       const uint32_t *args)
|
| Answers D0 as the routine left it: nothing after the JSR touches
| it, which is what lets $2A24's free-slot answer reach the caller.
|
| Pushes args[nargs-1] down to args[0], so args[0] lands at the BIOS
| routine's own sp+4, calls the trampoline, then drops the arguments.
| The caller pops, which is what the ROM's own call sites do - see the
| ADDQ.L #8 after every JSR $142 and the LEA $2C(A7) after $4790's
| seven.
|
| Assembly rather than inline asm for three reasons: the argument
| count is variable, the registers a BIOS routine may clobber have to
| be saved around it, and the stack has to be recovered afterwards
| WITHOUT trusting a data register to survive. The saved stack
| pointer therefore lives in a frame local, reached through %a6.
|
| Relying on %a6 is safe and the ROM proves it: $4790 links %a6, calls
| $43D6, $5236, $40D8 and $4442, and goes on using -x(%a6) afterwards.
| A BIOS routine that clobbered %a6 would have broken Atari's own
| code.

    .text
    .align 2
    .global bios_perform
bios_perform:
    link %a6,#-4                  | one local: the stack to come back to
    movem.l %d2-%d7/%a2-%a5,-(%sp)
    move.l 8(%a6),%d0             | thunk
    move.l 12(%a6),%d1            | nargs
    movea.l 16(%a6),%a1           | args
    move.l %d1,%d2
    lsl.l #2,%d2                  | nargs * 4
    adda.l %d2,%a1                | one past the last argument
    move.l %sp,-4(%a6)            | where the stack must return to
    movea.l %d0,%a0               | the trampoline

    | Push from the top down, so args[0] ends up nearest the return
    | address and the routine finds it at sp+4.
1:
    tst.l %d1
    beq 2f
    subq.l #4,%a1
    move.l (%a1),-(%sp)
    subq.l #1,%d1
    bra 1b
2:
    jsr (%a0)
    move.l -4(%a6),%sp            | drop the arguments, whatever d2 holds
    movem.l (%sp)+,%d2-%d7/%a2-%a5
    unlk %a6
    rts
