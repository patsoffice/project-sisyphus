/* $2FF40'S FOUR SELECTORS, as proven alternate-select fragments.
 *
 * GENERATED, NOT WRITTEN. Regenerate at the org you want and never
 * edit the bytes:
 *
 *   disasm slapstic-encode --chip 103 \\
 *     --switch sel0=0:alt:select --switch sel1=1:alt:select \\
 *     --switch sel2=2:alt:select --switch sel3=3:alt:select \\
 *     --org $(SLAPSWITCH_ORG) --out-source src/slapswitch.S
 *
 * Only the four labels were renamed, from selN_alt_select, and a label
 * emits no bytes: every instruction byte below is the tool's, proven
 * on the emulator's own CPU core with every bus cycle fed to the chip,
 * INSTRUCTION FETCHES INCLUDED.
 *
 * WHAT THESE ARE. $2FF40 is `move.w (A1),(A2)` with A2 indexed by
 * n * 2, which is ONE STEP INSIDE ITS CALLER'S TRANSACTION and not a
 * bank switch: the arm and the commit belong to $2BC5C. So these are
 * fragments, not switches. Each is two `lea`s, padding and a `cmpm`,
 * with no window-base arm and no commit, and bank N is the select
 * address $87A48 + N * 2 - exactly the routine's own index.
 *
 * WHY NOT C. The chip decodes every bus cycle, so the addresses our
 * code is FETCHED FROM are matcher inputs, and Atari relies on that:
 * slapstic-trace shows 2FF54@2FF5A active -> alt-valid, Atari's own
 * prefetch arming the chip from inside this routine. A C body at
 * another address loses that and gains a prefetch of its own in the
 * wrong place; porting it as plain C on 2026-12-29 reproduced
 * project-sisyphus-z83d's address error at $818B9. The NOP runs below
 * are what keep our prefetches clear.
 *
 * ALL THREE PRECONDITIONS AGREE WITH ATARI, measured over 900 frames
 * of our own build: $2BC5C enters armed 84 times and the sequence
 * runs; it enters in bit-load 28 times, where the chip swallows the
 * alt sequence whole and nothing moves; and sis_paint_rows enters once
 * per round start with the chip IDLE, where Atari's copy is a plain
 * idle -> idle no-op. These fragments are inert from both of the
 * latter two by construction, which is why one shape covers all three
 * callers and no arm-plus-select variant is needed.
 *
 * THE ORG IS A PARAMETER AND THE PROOF IS TIED TO IT. The bytes do not
 * encode their own address, so the same bytes elsewhere are unproven;
 * the padding is what is position-specific, and it differs per entry
 * (38 NOPs for the first, 120 for the rest at $48000).
 * sis_slapswitch_org records where they were proven and rom3.ld
 * asserts the section lands there. THIS BLOCK WILL MOVE when the whole
 * program is linked into the cartridge space: change SLAPSWITCH_ORG,
 * regenerate, and the assert keeps the two in step.
 *
 * Each entry is a subroutine: jsr it from an armed chip and the bank
 * is PENDING, not mapped, until the caller's own next window access
 * commits it. Clobbers d0, a0 and a1. */

	.section .slapswitch,"ax",@progbits

/* Where the bytes below were proven; rom3.ld asserts it. */
	.globl sis_slapswitch_org
	.set sis_slapswitch_org, 0x48000

	.globl sis_slap_sel0
	.globl sis_slap_sel1
	.globl sis_slap_sel2
	.globl sis_slap_sel3

sis_slap_sel0:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 048000: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x48            | 048006: lea (0x00087A48).l,a1  address for alt select
    .byte 0x4E,0x71                                | 04800C: nop
    .byte 0x4E,0x71                                | 04800E: nop
    .byte 0x4E,0x71                                | 048010: nop
    .byte 0x4E,0x71                                | 048012: nop
    .byte 0x4E,0x71                                | 048014: nop
    .byte 0x4E,0x71                                | 048016: nop
    .byte 0x4E,0x71                                | 048018: nop
    .byte 0x4E,0x71                                | 04801A: nop
    .byte 0x4E,0x71                                | 04801C: nop
    .byte 0x4E,0x71                                | 04801E: nop
    .byte 0x4E,0x71                                | 048020: nop
    .byte 0x4E,0x71                                | 048022: nop
    .byte 0x4E,0x71                                | 048024: nop
    .byte 0x4E,0x71                                | 048026: nop
    .byte 0x4E,0x71                                | 048028: nop
    .byte 0x4E,0x71                                | 04802A: nop
    .byte 0x4E,0x71                                | 04802C: nop
    .byte 0x4E,0x71                                | 04802E: nop
    .byte 0x4E,0x71                                | 048030: nop
    .byte 0x4E,0x71                                | 048032: nop
    .byte 0x4E,0x71                                | 048034: nop
    .byte 0x4E,0x71                                | 048036: nop
    .byte 0x4E,0x71                                | 048038: nop
    .byte 0x4E,0x71                                | 04803A: nop
    .byte 0x4E,0x71                                | 04803C: nop
    .byte 0x4E,0x71                                | 04803E: nop
    .byte 0x4E,0x71                                | 048040: nop
    .byte 0x4E,0x71                                | 048042: nop
    .byte 0x4E,0x71                                | 048044: nop
    .byte 0x4E,0x71                                | 048046: nop
    .byte 0x4E,0x71                                | 048048: nop
    .byte 0x4E,0x71                                | 04804A: nop
    .byte 0x4E,0x71                                | 04804C: nop
    .byte 0x4E,0x71                                | 04804E: nop
    .byte 0x4E,0x71                                | 048050: nop
    .byte 0x4E,0x71                                | 048052: nop
    .byte 0x4E,0x71                                | 048054: nop
    .byte 0x4E,0x71                                | 048056: nop
    .byte 0xB3,0x08                                | 048058: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x04805A just before them
    .byte 0x4E,0x75                                | 04805A: rts

| bank 1 SELECTED but NOT COMMITTED: an alternate-select fragment, entry 0x4805C
| NOT a switch and NOT callable on its own. The chip must already be
| armed when this runs, and the window still shows the old bank when it
| returns: bank 1 is only pending, and the caller's own next access
| to the window commits it. Arming it here or committing it here would
| do both twice in a transaction that already has them.
sis_slap_sel1:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 04805C: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x4A            | 048062: lea (0x00087A4A).l,a1  address for alt select
    .byte 0x4E,0x71                                | 048068: nop
    .byte 0x4E,0x71                                | 04806A: nop
    .byte 0x4E,0x71                                | 04806C: nop
    .byte 0x4E,0x71                                | 04806E: nop
    .byte 0x4E,0x71                                | 048070: nop
    .byte 0x4E,0x71                                | 048072: nop
    .byte 0x4E,0x71                                | 048074: nop
    .byte 0x4E,0x71                                | 048076: nop
    .byte 0x4E,0x71                                | 048078: nop
    .byte 0x4E,0x71                                | 04807A: nop
    .byte 0x4E,0x71                                | 04807C: nop
    .byte 0x4E,0x71                                | 04807E: nop
    .byte 0x4E,0x71                                | 048080: nop
    .byte 0x4E,0x71                                | 048082: nop
    .byte 0x4E,0x71                                | 048084: nop
    .byte 0x4E,0x71                                | 048086: nop
    .byte 0x4E,0x71                                | 048088: nop
    .byte 0x4E,0x71                                | 04808A: nop
    .byte 0x4E,0x71                                | 04808C: nop
    .byte 0x4E,0x71                                | 04808E: nop
    .byte 0x4E,0x71                                | 048090: nop
    .byte 0x4E,0x71                                | 048092: nop
    .byte 0x4E,0x71                                | 048094: nop
    .byte 0x4E,0x71                                | 048096: nop
    .byte 0x4E,0x71                                | 048098: nop
    .byte 0x4E,0x71                                | 04809A: nop
    .byte 0x4E,0x71                                | 04809C: nop
    .byte 0x4E,0x71                                | 04809E: nop
    .byte 0x4E,0x71                                | 0480A0: nop
    .byte 0x4E,0x71                                | 0480A2: nop
    .byte 0x4E,0x71                                | 0480A4: nop
    .byte 0x4E,0x71                                | 0480A6: nop
    .byte 0x4E,0x71                                | 0480A8: nop
    .byte 0x4E,0x71                                | 0480AA: nop
    .byte 0x4E,0x71                                | 0480AC: nop
    .byte 0x4E,0x71                                | 0480AE: nop
    .byte 0x4E,0x71                                | 0480B0: nop
    .byte 0x4E,0x71                                | 0480B2: nop
    .byte 0x4E,0x71                                | 0480B4: nop
    .byte 0x4E,0x71                                | 0480B6: nop
    .byte 0x4E,0x71                                | 0480B8: nop
    .byte 0x4E,0x71                                | 0480BA: nop
    .byte 0x4E,0x71                                | 0480BC: nop
    .byte 0x4E,0x71                                | 0480BE: nop
    .byte 0x4E,0x71                                | 0480C0: nop
    .byte 0x4E,0x71                                | 0480C2: nop
    .byte 0x4E,0x71                                | 0480C4: nop
    .byte 0x4E,0x71                                | 0480C6: nop
    .byte 0x4E,0x71                                | 0480C8: nop
    .byte 0x4E,0x71                                | 0480CA: nop
    .byte 0x4E,0x71                                | 0480CC: nop
    .byte 0x4E,0x71                                | 0480CE: nop
    .byte 0x4E,0x71                                | 0480D0: nop
    .byte 0x4E,0x71                                | 0480D2: nop
    .byte 0x4E,0x71                                | 0480D4: nop
    .byte 0x4E,0x71                                | 0480D6: nop
    .byte 0x4E,0x71                                | 0480D8: nop
    .byte 0x4E,0x71                                | 0480DA: nop
    .byte 0x4E,0x71                                | 0480DC: nop
    .byte 0x4E,0x71                                | 0480DE: nop
    .byte 0x4E,0x71                                | 0480E0: nop
    .byte 0x4E,0x71                                | 0480E2: nop
    .byte 0x4E,0x71                                | 0480E4: nop
    .byte 0x4E,0x71                                | 0480E6: nop
    .byte 0x4E,0x71                                | 0480E8: nop
    .byte 0x4E,0x71                                | 0480EA: nop
    .byte 0x4E,0x71                                | 0480EC: nop
    .byte 0x4E,0x71                                | 0480EE: nop
    .byte 0x4E,0x71                                | 0480F0: nop
    .byte 0x4E,0x71                                | 0480F2: nop
    .byte 0x4E,0x71                                | 0480F4: nop
    .byte 0x4E,0x71                                | 0480F6: nop
    .byte 0x4E,0x71                                | 0480F8: nop
    .byte 0x4E,0x71                                | 0480FA: nop
    .byte 0x4E,0x71                                | 0480FC: nop
    .byte 0x4E,0x71                                | 0480FE: nop
    .byte 0x4E,0x71                                | 048100: nop
    .byte 0x4E,0x71                                | 048102: nop
    .byte 0x4E,0x71                                | 048104: nop
    .byte 0x4E,0x71                                | 048106: nop
    .byte 0x4E,0x71                                | 048108: nop
    .byte 0x4E,0x71                                | 04810A: nop
    .byte 0x4E,0x71                                | 04810C: nop
    .byte 0x4E,0x71                                | 04810E: nop
    .byte 0x4E,0x71                                | 048110: nop
    .byte 0x4E,0x71                                | 048112: nop
    .byte 0x4E,0x71                                | 048114: nop
    .byte 0x4E,0x71                                | 048116: nop
    .byte 0x4E,0x71                                | 048118: nop
    .byte 0x4E,0x71                                | 04811A: nop
    .byte 0x4E,0x71                                | 04811C: nop
    .byte 0x4E,0x71                                | 04811E: nop
    .byte 0x4E,0x71                                | 048120: nop
    .byte 0x4E,0x71                                | 048122: nop
    .byte 0x4E,0x71                                | 048124: nop
    .byte 0x4E,0x71                                | 048126: nop
    .byte 0x4E,0x71                                | 048128: nop
    .byte 0x4E,0x71                                | 04812A: nop
    .byte 0x4E,0x71                                | 04812C: nop
    .byte 0x4E,0x71                                | 04812E: nop
    .byte 0x4E,0x71                                | 048130: nop
    .byte 0x4E,0x71                                | 048132: nop
    .byte 0x4E,0x71                                | 048134: nop
    .byte 0x4E,0x71                                | 048136: nop
    .byte 0x4E,0x71                                | 048138: nop
    .byte 0x4E,0x71                                | 04813A: nop
    .byte 0x4E,0x71                                | 04813C: nop
    .byte 0x4E,0x71                                | 04813E: nop
    .byte 0x4E,0x71                                | 048140: nop
    .byte 0x4E,0x71                                | 048142: nop
    .byte 0x4E,0x71                                | 048144: nop
    .byte 0x4E,0x71                                | 048146: nop
    .byte 0x4E,0x71                                | 048148: nop
    .byte 0x4E,0x71                                | 04814A: nop
    .byte 0x4E,0x71                                | 04814C: nop
    .byte 0x4E,0x71                                | 04814E: nop
    .byte 0x4E,0x71                                | 048150: nop
    .byte 0x4E,0x71                                | 048152: nop
    .byte 0x4E,0x71                                | 048154: nop
    .byte 0x4E,0x71                                | 048156: nop
    .byte 0xB3,0x08                                | 048158: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x04815A just before them
    .byte 0x4E,0x75                                | 04815A: rts

| bank 2 SELECTED but NOT COMMITTED: an alternate-select fragment, entry 0x4815C
| NOT a switch and NOT callable on its own. The chip must already be
| armed when this runs, and the window still shows the old bank when it
| returns: bank 2 is only pending, and the caller's own next access
| to the window commits it. Arming it here or committing it here would
| do both twice in a transaction that already has them.
sis_slap_sel2:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 04815C: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x4C            | 048162: lea (0x00087A4C).l,a1  address for alt select
    .byte 0x4E,0x71                                | 048168: nop
    .byte 0x4E,0x71                                | 04816A: nop
    .byte 0x4E,0x71                                | 04816C: nop
    .byte 0x4E,0x71                                | 04816E: nop
    .byte 0x4E,0x71                                | 048170: nop
    .byte 0x4E,0x71                                | 048172: nop
    .byte 0x4E,0x71                                | 048174: nop
    .byte 0x4E,0x71                                | 048176: nop
    .byte 0x4E,0x71                                | 048178: nop
    .byte 0x4E,0x71                                | 04817A: nop
    .byte 0x4E,0x71                                | 04817C: nop
    .byte 0x4E,0x71                                | 04817E: nop
    .byte 0x4E,0x71                                | 048180: nop
    .byte 0x4E,0x71                                | 048182: nop
    .byte 0x4E,0x71                                | 048184: nop
    .byte 0x4E,0x71                                | 048186: nop
    .byte 0x4E,0x71                                | 048188: nop
    .byte 0x4E,0x71                                | 04818A: nop
    .byte 0x4E,0x71                                | 04818C: nop
    .byte 0x4E,0x71                                | 04818E: nop
    .byte 0x4E,0x71                                | 048190: nop
    .byte 0x4E,0x71                                | 048192: nop
    .byte 0x4E,0x71                                | 048194: nop
    .byte 0x4E,0x71                                | 048196: nop
    .byte 0x4E,0x71                                | 048198: nop
    .byte 0x4E,0x71                                | 04819A: nop
    .byte 0x4E,0x71                                | 04819C: nop
    .byte 0x4E,0x71                                | 04819E: nop
    .byte 0x4E,0x71                                | 0481A0: nop
    .byte 0x4E,0x71                                | 0481A2: nop
    .byte 0x4E,0x71                                | 0481A4: nop
    .byte 0x4E,0x71                                | 0481A6: nop
    .byte 0x4E,0x71                                | 0481A8: nop
    .byte 0x4E,0x71                                | 0481AA: nop
    .byte 0x4E,0x71                                | 0481AC: nop
    .byte 0x4E,0x71                                | 0481AE: nop
    .byte 0x4E,0x71                                | 0481B0: nop
    .byte 0x4E,0x71                                | 0481B2: nop
    .byte 0x4E,0x71                                | 0481B4: nop
    .byte 0x4E,0x71                                | 0481B6: nop
    .byte 0x4E,0x71                                | 0481B8: nop
    .byte 0x4E,0x71                                | 0481BA: nop
    .byte 0x4E,0x71                                | 0481BC: nop
    .byte 0x4E,0x71                                | 0481BE: nop
    .byte 0x4E,0x71                                | 0481C0: nop
    .byte 0x4E,0x71                                | 0481C2: nop
    .byte 0x4E,0x71                                | 0481C4: nop
    .byte 0x4E,0x71                                | 0481C6: nop
    .byte 0x4E,0x71                                | 0481C8: nop
    .byte 0x4E,0x71                                | 0481CA: nop
    .byte 0x4E,0x71                                | 0481CC: nop
    .byte 0x4E,0x71                                | 0481CE: nop
    .byte 0x4E,0x71                                | 0481D0: nop
    .byte 0x4E,0x71                                | 0481D2: nop
    .byte 0x4E,0x71                                | 0481D4: nop
    .byte 0x4E,0x71                                | 0481D6: nop
    .byte 0x4E,0x71                                | 0481D8: nop
    .byte 0x4E,0x71                                | 0481DA: nop
    .byte 0x4E,0x71                                | 0481DC: nop
    .byte 0x4E,0x71                                | 0481DE: nop
    .byte 0x4E,0x71                                | 0481E0: nop
    .byte 0x4E,0x71                                | 0481E2: nop
    .byte 0x4E,0x71                                | 0481E4: nop
    .byte 0x4E,0x71                                | 0481E6: nop
    .byte 0x4E,0x71                                | 0481E8: nop
    .byte 0x4E,0x71                                | 0481EA: nop
    .byte 0x4E,0x71                                | 0481EC: nop
    .byte 0x4E,0x71                                | 0481EE: nop
    .byte 0x4E,0x71                                | 0481F0: nop
    .byte 0x4E,0x71                                | 0481F2: nop
    .byte 0x4E,0x71                                | 0481F4: nop
    .byte 0x4E,0x71                                | 0481F6: nop
    .byte 0x4E,0x71                                | 0481F8: nop
    .byte 0x4E,0x71                                | 0481FA: nop
    .byte 0x4E,0x71                                | 0481FC: nop
    .byte 0x4E,0x71                                | 0481FE: nop
    .byte 0x4E,0x71                                | 048200: nop
    .byte 0x4E,0x71                                | 048202: nop
    .byte 0x4E,0x71                                | 048204: nop
    .byte 0x4E,0x71                                | 048206: nop
    .byte 0x4E,0x71                                | 048208: nop
    .byte 0x4E,0x71                                | 04820A: nop
    .byte 0x4E,0x71                                | 04820C: nop
    .byte 0x4E,0x71                                | 04820E: nop
    .byte 0x4E,0x71                                | 048210: nop
    .byte 0x4E,0x71                                | 048212: nop
    .byte 0x4E,0x71                                | 048214: nop
    .byte 0x4E,0x71                                | 048216: nop
    .byte 0x4E,0x71                                | 048218: nop
    .byte 0x4E,0x71                                | 04821A: nop
    .byte 0x4E,0x71                                | 04821C: nop
    .byte 0x4E,0x71                                | 04821E: nop
    .byte 0x4E,0x71                                | 048220: nop
    .byte 0x4E,0x71                                | 048222: nop
    .byte 0x4E,0x71                                | 048224: nop
    .byte 0x4E,0x71                                | 048226: nop
    .byte 0x4E,0x71                                | 048228: nop
    .byte 0x4E,0x71                                | 04822A: nop
    .byte 0x4E,0x71                                | 04822C: nop
    .byte 0x4E,0x71                                | 04822E: nop
    .byte 0x4E,0x71                                | 048230: nop
    .byte 0x4E,0x71                                | 048232: nop
    .byte 0x4E,0x71                                | 048234: nop
    .byte 0x4E,0x71                                | 048236: nop
    .byte 0x4E,0x71                                | 048238: nop
    .byte 0x4E,0x71                                | 04823A: nop
    .byte 0x4E,0x71                                | 04823C: nop
    .byte 0x4E,0x71                                | 04823E: nop
    .byte 0x4E,0x71                                | 048240: nop
    .byte 0x4E,0x71                                | 048242: nop
    .byte 0x4E,0x71                                | 048244: nop
    .byte 0x4E,0x71                                | 048246: nop
    .byte 0x4E,0x71                                | 048248: nop
    .byte 0x4E,0x71                                | 04824A: nop
    .byte 0x4E,0x71                                | 04824C: nop
    .byte 0x4E,0x71                                | 04824E: nop
    .byte 0x4E,0x71                                | 048250: nop
    .byte 0x4E,0x71                                | 048252: nop
    .byte 0x4E,0x71                                | 048254: nop
    .byte 0x4E,0x71                                | 048256: nop
    .byte 0xB3,0x08                                | 048258: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x04825A just before them
    .byte 0x4E,0x75                                | 04825A: rts

| bank 3 SELECTED but NOT COMMITTED: an alternate-select fragment, entry 0x4825C
| NOT a switch and NOT callable on its own. The chip must already be
| armed when this runs, and the window still shows the old bank when it
| returns: bank 3 is only pending, and the caller's own next access
| to the window commits it. Arming it here or committing it here would
| do both twice in a transaction that already has them.
sis_slap_sel3:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 04825C: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x4E            | 048262: lea (0x00087A4E).l,a1  address for alt select
    .byte 0x4E,0x71                                | 048268: nop
    .byte 0x4E,0x71                                | 04826A: nop
    .byte 0x4E,0x71                                | 04826C: nop
    .byte 0x4E,0x71                                | 04826E: nop
    .byte 0x4E,0x71                                | 048270: nop
    .byte 0x4E,0x71                                | 048272: nop
    .byte 0x4E,0x71                                | 048274: nop
    .byte 0x4E,0x71                                | 048276: nop
    .byte 0x4E,0x71                                | 048278: nop
    .byte 0x4E,0x71                                | 04827A: nop
    .byte 0x4E,0x71                                | 04827C: nop
    .byte 0x4E,0x71                                | 04827E: nop
    .byte 0x4E,0x71                                | 048280: nop
    .byte 0x4E,0x71                                | 048282: nop
    .byte 0x4E,0x71                                | 048284: nop
    .byte 0x4E,0x71                                | 048286: nop
    .byte 0x4E,0x71                                | 048288: nop
    .byte 0x4E,0x71                                | 04828A: nop
    .byte 0x4E,0x71                                | 04828C: nop
    .byte 0x4E,0x71                                | 04828E: nop
    .byte 0x4E,0x71                                | 048290: nop
    .byte 0x4E,0x71                                | 048292: nop
    .byte 0x4E,0x71                                | 048294: nop
    .byte 0x4E,0x71                                | 048296: nop
    .byte 0x4E,0x71                                | 048298: nop
    .byte 0x4E,0x71                                | 04829A: nop
    .byte 0x4E,0x71                                | 04829C: nop
    .byte 0x4E,0x71                                | 04829E: nop
    .byte 0x4E,0x71                                | 0482A0: nop
    .byte 0x4E,0x71                                | 0482A2: nop
    .byte 0x4E,0x71                                | 0482A4: nop
    .byte 0x4E,0x71                                | 0482A6: nop
    .byte 0x4E,0x71                                | 0482A8: nop
    .byte 0x4E,0x71                                | 0482AA: nop
    .byte 0x4E,0x71                                | 0482AC: nop
    .byte 0x4E,0x71                                | 0482AE: nop
    .byte 0x4E,0x71                                | 0482B0: nop
    .byte 0x4E,0x71                                | 0482B2: nop
    .byte 0x4E,0x71                                | 0482B4: nop
    .byte 0x4E,0x71                                | 0482B6: nop
    .byte 0x4E,0x71                                | 0482B8: nop
    .byte 0x4E,0x71                                | 0482BA: nop
    .byte 0x4E,0x71                                | 0482BC: nop
    .byte 0x4E,0x71                                | 0482BE: nop
    .byte 0x4E,0x71                                | 0482C0: nop
    .byte 0x4E,0x71                                | 0482C2: nop
    .byte 0x4E,0x71                                | 0482C4: nop
    .byte 0x4E,0x71                                | 0482C6: nop
    .byte 0x4E,0x71                                | 0482C8: nop
    .byte 0x4E,0x71                                | 0482CA: nop
    .byte 0x4E,0x71                                | 0482CC: nop
    .byte 0x4E,0x71                                | 0482CE: nop
    .byte 0x4E,0x71                                | 0482D0: nop
    .byte 0x4E,0x71                                | 0482D2: nop
    .byte 0x4E,0x71                                | 0482D4: nop
    .byte 0x4E,0x71                                | 0482D6: nop
    .byte 0x4E,0x71                                | 0482D8: nop
    .byte 0x4E,0x71                                | 0482DA: nop
    .byte 0x4E,0x71                                | 0482DC: nop
    .byte 0x4E,0x71                                | 0482DE: nop
    .byte 0x4E,0x71                                | 0482E0: nop
    .byte 0x4E,0x71                                | 0482E2: nop
    .byte 0x4E,0x71                                | 0482E4: nop
    .byte 0x4E,0x71                                | 0482E6: nop
    .byte 0x4E,0x71                                | 0482E8: nop
    .byte 0x4E,0x71                                | 0482EA: nop
    .byte 0x4E,0x71                                | 0482EC: nop
    .byte 0x4E,0x71                                | 0482EE: nop
    .byte 0x4E,0x71                                | 0482F0: nop
    .byte 0x4E,0x71                                | 0482F2: nop
    .byte 0x4E,0x71                                | 0482F4: nop
    .byte 0x4E,0x71                                | 0482F6: nop
    .byte 0x4E,0x71                                | 0482F8: nop
    .byte 0x4E,0x71                                | 0482FA: nop
    .byte 0x4E,0x71                                | 0482FC: nop
    .byte 0x4E,0x71                                | 0482FE: nop
    .byte 0x4E,0x71                                | 048300: nop
    .byte 0x4E,0x71                                | 048302: nop
    .byte 0x4E,0x71                                | 048304: nop
    .byte 0x4E,0x71                                | 048306: nop
    .byte 0x4E,0x71                                | 048308: nop
    .byte 0x4E,0x71                                | 04830A: nop
    .byte 0x4E,0x71                                | 04830C: nop
    .byte 0x4E,0x71                                | 04830E: nop
    .byte 0x4E,0x71                                | 048310: nop
    .byte 0x4E,0x71                                | 048312: nop
    .byte 0x4E,0x71                                | 048314: nop
    .byte 0x4E,0x71                                | 048316: nop
    .byte 0x4E,0x71                                | 048318: nop
    .byte 0x4E,0x71                                | 04831A: nop
    .byte 0x4E,0x71                                | 04831C: nop
    .byte 0x4E,0x71                                | 04831E: nop
    .byte 0x4E,0x71                                | 048320: nop
    .byte 0x4E,0x71                                | 048322: nop
    .byte 0x4E,0x71                                | 048324: nop
    .byte 0x4E,0x71                                | 048326: nop
    .byte 0x4E,0x71                                | 048328: nop
    .byte 0x4E,0x71                                | 04832A: nop
    .byte 0x4E,0x71                                | 04832C: nop
    .byte 0x4E,0x71                                | 04832E: nop
    .byte 0x4E,0x71                                | 048330: nop
    .byte 0x4E,0x71                                | 048332: nop
    .byte 0x4E,0x71                                | 048334: nop
    .byte 0x4E,0x71                                | 048336: nop
    .byte 0x4E,0x71                                | 048338: nop
    .byte 0x4E,0x71                                | 04833A: nop
    .byte 0x4E,0x71                                | 04833C: nop
    .byte 0x4E,0x71                                | 04833E: nop
    .byte 0x4E,0x71                                | 048340: nop
    .byte 0x4E,0x71                                | 048342: nop
    .byte 0x4E,0x71                                | 048344: nop
    .byte 0x4E,0x71                                | 048346: nop
    .byte 0x4E,0x71                                | 048348: nop
    .byte 0x4E,0x71                                | 04834A: nop
    .byte 0x4E,0x71                                | 04834C: nop
    .byte 0x4E,0x71                                | 04834E: nop
    .byte 0x4E,0x71                                | 048350: nop
    .byte 0x4E,0x71                                | 048352: nop
    .byte 0x4E,0x71                                | 048354: nop
    .byte 0x4E,0x71                                | 048356: nop
    .byte 0xB3,0x08                                | 048358: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x04835A just before them
    .byte 0x4E,0x75                                | 04835A: rts
