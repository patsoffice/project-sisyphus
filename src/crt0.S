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

    | Checksum directory the BIOS walks at $10080: one entry
    | covering the whole 128KB program region in 32KB passes,
    | then a zero second long as terminator.
    .section .cartdir,"a"
    .align 2
    .global _cart_dir
_cart_dir:
    | Three entries, not one 32KB sweep, because the data run at
    | $1D35F-$251DD sits where the second pass would put its fixup.
    | A pass may COVER the run - summing real data is fine - but the
    | two bytes it solves have to be our own padding, and $1FFFE is
    | inside it. So the second pass is shortened to end at $1D35D,
    | where sys1.ld reserves .fixup1, and the slice from $1D35E to
    | $1FFFF goes unchecksummed. That is 11426 bytes of extracted
    | data the BIOS does not verify; it verifies all of our code.
    |
    | The first start is the cartridge entry, named rather than
    | spelled: it is the same address sys1.ld places .cart_entry at.
    | The pass bounds beside it are still numbers - they are this
    | script's and sys1.ld's shared choice of where the fixups land,
    | and are not cells in the map yet.
    |
    |      start               end     pairs  flags   pass fixups
    .long SIS_CART_ENTRY_ADDR, 0x17FFF, 0x4000, 1 | $17FFE
    .long 0x18000, 0x18000, 0x29AF, 1      | $1D35C
    .long 0x20000, 0x2FFFE, 0x4000, 1      | $27FFE, $2FFFE
    .long 0, 0, 0, 0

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
    | we were leaving as linker zero fill. They point at "PLAYER 1
    | START", "PLAYER 2 START" and "TRAKBALL", sixteen bytes apart
    | inside the $1D35F data run, so the strings are already in our
    | image and only the declaration was missing.
    |
    | Found by diffing this whole region against the real cartridge
    | rather than by reading code: the comment above used to claim
    | the values match, and for $10074 onwards they did not.
    .long 0x00022EC6
    .long 0x00022ED6
    .long 0x00022EE6

    .text
    .align 2
    .global _reset
_reset:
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
    move.l %d0,%sp@-
    jsr sis_board_entry
    addq.l #4,%sp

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
    | $400016 is the tick $28DEA spins on, bumped here because
    | $10116 bumps it every VBLANK on the real board. Without it
    | every frame wait in the port that uses the BOARD's pacer
    | cells - which the cold boot now does - would never complete.
    addq.b #1,0x400016
    move.b #0,0x880001         | pet the watchdog: any write clears it
    clr.w 0x8A0000             | ack VBLANK: any access clears the latch
    | The VBLANK body, such as we have of it. This is what clears
    | the $4003B8 the cold boot's drain gate reads, and it has to
    | happen here rather than in main's loop: main is parked inside
    | the cold boot's 60-frame wait while it matters. See board.c.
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
