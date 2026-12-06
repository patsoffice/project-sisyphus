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

    .section .cart_entry,"ax"
    .align 2
    .global _cart_entry
_cart_entry:
    jmp _reset
    jmp _vblank
    jmp _trap
    jmp _trap
    jmp _trap

    | Checksum directory the BIOS walks at $10080: one entry
    | covering the whole 128KB program region in 32KB passes,
    | then a zero second long as terminator.
    .section .cartdir,"a"
    .align 2
    .global _cart_dir
_cart_dir:
    .long 0x10000, 0x2FFFE, 0x4000, 1
    .long 0, 0, 0, 0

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

    move.w #0x2000,%sr         | supervisor, unmask everything: VBLANK
                               | and later IRQs must fire from here on
    jsr main                   | ELF target: no leading underscore

    | main() returned (it never should): park here, dog fed.
halt:
    move.b #0,0x880001
    bra halt

    | VBLANK handler owns the frame: count it, set the tick the
    | frame pacer spins on, ack the latch, RTE.
    .global _vblank
_vblank:
    addq.w #1,vblank_count
    move.b #1,tick_flag
    clr.w 0x8A0000             | ack VBLANK: any access clears the latch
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
