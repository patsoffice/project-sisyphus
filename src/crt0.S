| Sisyphus crt0 -- Atari System 1 cartridge (68010, bare metal).
| Copyright (C) 2026.
| SPDX-License-Identifier: GPL-2.0-or-later
|
| Cartridge contract, per the motherboard BIOS: the BIOS jumps flat
| to $10000 on handoff and chains interrupts through the slots that
| follow it. $10006 is the VBLANK slot, jumped to without return, so
| its handler acks and returns with RTE. Spare slots point at _trap
| until real handlers exist; a chained jump landing there parks with
| a marker instead of running away.
|
| m68k GAS uses '|' for comments.
|
| The generated memory map is included for the addresses the BIOS
| contract fixes; its C half is behind an __ASSEMBLER__ guard, so what
| arrives here is the _ADDR macros and nothing else.

#include "memmap.h"

    .section .cart_entry,"ax"
    .align 2
    .global _cart_entry
_cart_entry:
    jmp _reset                  | $10000, the entry
    jmp _vblank                 | $10006, the VBLANK slot
    jmp _trap                   | $1000C
    jmp _trap                   | $10012
    jmp _trap                   | $10018

    | $1001E, THE SOUND SLOT, AND IT MUST NOT BE ZERO.
    |
    | The BIOS's level 6 handler at $36C - the sound CPU answering
    | over $FC0000 - does `tstw $1001E` and jumps here only when the
    | word is non-zero. A zero slot sends it to $386 instead, which
    | reads $FC0000 to clear the latch and rte's, DISCARDING the
    | response.
    |
    | That is not a missed nicety. The response is what completes
    | the BIOS's own slice transfer: $4C3E arms slice+$16 with a
    | destination and slice+$14 with a count, and $4D1A - reached
    | from here - fills the destination, decrements the count and
    | clears the pointer when it hits zero. With the response
    | thrown away, slice+$16 stays armed, and $4C3E's second gate
    | refuses every later send for the life of the machine. $100E0
    | arms $4003B8 at 300, $1464A gates its second drain on that
    | cell, and the drain re-arms it through $100E0 - so the cold
    | boot never returned and main's frame loop never ran.
    | See project-sisyphus-level6-missing-vrzy.
    |
    | The real cartridge puts `jmp $17E` here, which is the BIOS's
    | own trampoline to $4D1A, so the cartridge declines the work
    | and hands it straight back. We do exactly the same: there is
    | nothing of ours to run, and the BIOS already does it right.
    | Spelled as raw bytes because `jmp 0x17E` assembles to the
    | absolute SHORT form (4EF8, four bytes) and every slot in this
    | table is six, so a short entry would shift anything added
    | after it. These are the bytes the real cartridge has.
    .word 0x4EF9                | jmp absolute long
    .long 0x0000017E            | $1001E -> BIOS $17E -> $4D1A

    | $10024, THE EXCEPTION GATE, AND EVERY CPU FAULT ARRIVES HERE.
    |
    | The vector table at $8 through $3C is one address repeated: bus
    | error, address error, illegal instruction, zero divide, CHK,
    | TRAPV, privilege violation and trace all enter the BIOS stub at
    | $300, which is
    |
    |     000300  tst.w   $10024
    |     000306  beq     $312
    |     00030A  clr.w   %d0
    |     00030C  jmp     $10024
    |     000312  rte
    |
    | so a ZERO SLOT IS NOT A DECLINE. The rte returns to the faulting
    | instruction, which faults again: one recoverable fault became 225
    | of them and the dog reset the board in seven frames. That is what
    | made the frame-308 stack bug and the frame-327 class-search fault
    | both present as a hang rather than as themselves.
    |
    | The real cartridge puts `jmp $100D8` here. $100D8 stores D0 in
    | sis_faultcode and falls into the entry's own tail at $100B0, so a
    | fault RESTARTS the cartridge with a reason code - and src/boot.c
    | already reads that byte and branches three ways on it ($14774,
    | $14794, $147EA). Until this slot existed nothing could ever write
    | a non-negative code, so that reader was unreachable.
    |
    | The stub clears D0 before jumping, so every exception that comes
    | through $300 leaves a code of zero, which is exactly the value
    | $14794 puts the banner up for.
    jmp _faultgate              | $10024

    | Checksum directory the BIOS walks at $10080: one entry
    | covering the whole 128KB program region in 32KB passes,
    | then a zero second long as terminator.
    .section .cartdir,"a"
    .align 2
    .global _cart_dir
_cart_dir:
    | GENERATED, from the PASSES table in tools/memmap.py. The pair
    | count here and the fixup address sys1.ld reserves used to be two
    | spellings of one decision, in two files, with nothing checking
    | they agreed - and the decision is not obvious: the second pass is
    | SHORTENED because a full one from $18000 would put its fixup at
    | $1FFFE, inside the extracted data run at $1D35F-$251DD, and a
    | fixup has to be our own padding. The table carries that reasoning
    | and derives both sides of it.
#include "memmap_cartdir.inc"

    | RESERVED: the BIOS's optional cartridge self-test hook.
    |
    | During its power-on self test the BIOS does this, at $3DEA:
    |
    |     cmpi.w  #$4EF9,$10054     | a JMP opcode there?
    |     bne.s   $3DFC             | no  -> skip the hook
    |     movea.l #$10054,a0
    |     jsr     (a0)              | yes -> call it
    |     tst.l   d0                | and act on what it returns
    |
    | The real cartridge supplies one: $10054 holds "jmp $1ACE0",
    | which the board reaches at frame 27, long before the $10000
    | handoff at 245. WE NOW SUPPLY ONE TOO - see below for why
    | declining was worse than answering.
    |
    | $10054 lies in the gap between the jump table and the
    | checksum directory, which objcopy fills with zeroes. That is
    | not a guarantee: a jump table that grew, or any object placed
    | in the gap, could put $4EF9 here. So the slot is a section of
    | its own and the linker script places it, which now also keeps
    | OUR vector where the BIOS looks for it.
    |
    | WHY DECLINING WAS NOT NEUTRAL. The guard's bne.s branches to
    | $3DFC, which IS the tst.l - so declining does not bypass the
    | verdict, it inherits whatever D0 holds. Measured on the board,
    | ours arrived carrying $FFFE left by the BIOS's preceding loop
    | and passed on that; the real cartridge arrives with the $1
    | its hook returned. Passing on a stale register is not a
    | position worth keeping, and had that path ever left D0 zero
    | the BIOS would have called our cartridge's self-test failed.
    |
    | $1ACE0 is sis_board_selftest: four passes over the banked
    | window, one byte total, 1 when it comes out $FB. Proven on
    | the board before this slot was filled.
    .section .selftest_hook,"a"
    .align 2
    .global _selftest_hook
_selftest_hook:
    | Raw opcode and address rather than `jmp sis_board_selftest`,
    | for the same reason the $1001E entry is spelled this way: the
    | assembler is free to pick a shorter form, and the BIOS tests
    | for $4EF9 exactly.
    .word 0x4EF9                | jmp absolute long
    .long sis_board_selftest

    | Cartridge configuration, in the gap between the self-test hook
    | and the checksum directory. These are not data to extract -
    | they are settings the cartridge declares about itself, and the
    | BIOS and the audit services read them back out of ROM. Every
    | value here matches the real cartridge byte for byte, checked
    | by diffing $1006C-$1007F against it, so the services behave
    | the same; the two the port reads itself are called out.
    .section .cartcfg,"a"
    .global _cart_cfg
_cart_cfg:                  | $1006C
    .byte 0x00
    .byte 0x00
    .byte 0x01
    .byte 0xE3              | $1006F, bios_counter's counter $D:
                            | rows = 3, the $7974 index is 0 so the
                            | buckets are ten minutes, offset 7
    .byte 0xE0
    .byte 0x02
    .byte 0x00              | $10072, bios_vinit's layout byte:
                            | zero means row-major, not rotated
    .byte 0x00

    | $10074: three pointers to the labels the BIOS prints in its
    | input self test, which the real cartridge declares here and
    | we were leaving as linker zero fill.
    |
    | Found by diffing this whole region against the real cartridge
    | rather than by reading code: the comment above used to claim
    | the values match, and for $10074 onwards they did not.
    |
    | THE SYMBOLS AND NOT ATARI'S ADDRESSES. These were three bare
    | longs pointing into the $1D35F data run, which is the shape
    | src/ is barred from using and which assembly let through: a
    | literal with no symbol is invisible to every check the project
    | has, so tools/romcells.py reported the strings as referenced
    | by nothing. Now the linker fills them in from the objects
    | tools/romdata.py declares.
    .long sis_str_player_1_start
    .long sis_str_player_2_start
    .long sis_str_trakball

    .text
    .align 2

    | $100D8's half of the pair. D0 is the BIOS stub's reason code and
    | the init below clobbers it, so it moves to D1 first; D1 survives
    | because neither the .data copy nor the .bss zero touches it.
    |
    | THE STACK IS NOT UNWOUND BY THE STUB. $300 reached here with a
    | `jmp`, so the exception frame is still on the faulting stack.
    | Atari's gate leaves it there and lets $100B0 record that A7 as
    | the stack floor; ours falls into the reset's own `move.l` below
    | instead, which discards the frame rather than leaking one per
    | fault. A restart wants a clean stack more than it wants the
    | frame.
    .global _faultgate
_faultgate:
    move.l %d0,%d1             | the reason code, before the init lands
    bra.s reset_common

    .global _reset
_reset:
    moveq #-1,%d1              | $100A8's own store: the ordinary boot
reset_common:
    move.w #0x2700,%sr         | supervisor, mask everything during init
    move.l #_stack_top,%a7    | explicit stack, as a program would
    move.b #0,0x880001        | pet the watchdog: any write clears it

    | Copy .data from its ROM load address to RAM.
    lea _data_start,%a0
    lea _data_load,%a1
    lea _data_end,%a2
copy_data:
    cmpa.l %a2,%a0
    bhs copy_done
    move.b (%a1)+,(%a0)+
    bra copy_data
copy_done:

    | Zero .bss.
    lea _bss_start,%a0
    lea _bss_end,%a1
zero_bss:
    cmpa.l %a1,%a0
    bhs zero_done
    move.b #0,(%a0)+
    bra zero_bss
zero_done:

    | The cartridge entry prologue, $100A8 on the real ROM: the cell
    | writes the entry makes before it reaches $117B2 and the cold
    | boot. sis_board_entry owns the addresses; the stack pointer is
    | passed in because it is the one value only this side knows.
    | Before the unmask, as the ROM has it - $1464A does its own
    | unmasking partway through.
    move.l %a7,%d0
    move.l %d1,%sp@-            | the reason code: -1 here, D0 at the gate
    move.l %d0,%sp@-
    jsr sis_board_entry
    addq.l #8,%sp

    | NO UNMASK HERE. $1464A does its own, partway through, and this
    | used to do it first - which opened VBLANK before the cold boot
    | had run. The board servies $10116 only after $1464A and $1010A;
    | ours serviced one before them, which is the whole of what
    | tests/phosphor/ab_calls.rhai reported as a frame-245 divergence.
    | sis_irq_unmask() is the same `move.w #0x2000,%sr` this was.
    jsr main                   | ELF target: no leading underscore

    | main() returned (it never should): park here, dog fed.
halt:
    move.b #0,0x880001
    bra halt

    | VBLANK handler owns the frame: count it, set the tick the
    | frame pacer spins on, pet the watchdog, ack the latch, RTE.
    |
    | THE PET BELONGS HERE, not only in main's loop. Anything that
    | waits on frames - $28DB8's paced delay, $28DEA's spin, the two
    | drains in $1464A - runs with main's loop parked, and the dog
    | fires in about eight frames. $1464A alone paces sixty, so with
    | the pet only in the loop the cold boot never finished: it got
    | as far as $26B2A, reset, and started the BIOS self-test over,
    | round and round.
    |
    | The BIOS pets constantly while IT is running - every write seen
    | in a 300-frame trace came from $486 - but nothing in the chain
    | pets once the cartridge has control, and the real cartridge ROM
    | writes $880000 only twice, both inside $1464A itself. So this
    | is ours to supply rather than something the port reproduces.
    .global _vblank
_vblank:
    | A C call clobbers d0/d1/a0/a1 under the m68k ABI, and an
    | interrupt handler owes the interrupted code every register it
    | touches. The four callee-saved ones sis_board_vblank may use
    | are its own responsibility.
    moveml %d0-%d1/%a0-%a1,%sp@-
    addq.w #1,vblank_count
    move.b #1,tick_flag
    | $400016, the tick $28DEA spins on, is NOT bumped here. It used
    | to be, on the grounds that $10116 bumps it every VBLANK on the
    | real board - true, and that is exactly why: the body below is
    | the port of $10116 and bumps sis_tick itself. Doing both
    | advanced the tick TWICE a frame and every pacer wait in the
    | port completed in half its frames. The bug could only ever
    | appear here, because this file is in no other link.
    move.b #0,0x880001         | pet the watchdog: any write clears it
    clr.w 0x8A0000             | ack VBLANK: any access clears the latch
    | The VBLANK body, such as we have of it. This is what clears
    | the $4003B8 the cold boot's drain gate reads, and it has to
    | happen here rather than in main's loop: main is parked inside
    | the cold boot's 60-frame wait while it matters. See cart.c.
    jsr sis_board_vblank
    moveml %sp@+,%d0-%d1/%a0-%a1
    rte

    | Stray exception: record $DEAD in trap_marker, then park with
    | the dog fed so the harness sees the trap word instead of a
    | reboot. trap_marker lives in .bss and floats with the link, so
    | reference it by name, never by address.
    .global _trap
_trap:
    move.w #0xDEAD,trap_marker
trap_loop:
    move.b #0,0x880001
    bra trap_loop
