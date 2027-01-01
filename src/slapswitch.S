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
	.set sis_slapswitch_org, 0x49800

	.globl sis_slap_sel0
	.globl sis_slap_sel1
	.globl sis_slap_sel2
	.globl sis_slap_sel3

sis_slap_sel0:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 049800: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x48            | 049806: lea (0x00087A48).l,a1  address for alt select
    .byte 0x4E,0x71                                | 04980C: nop
    .byte 0x4E,0x71                                | 04980E: nop
    .byte 0x4E,0x71                                | 049810: nop
    .byte 0x4E,0x71                                | 049812: nop
    .byte 0x4E,0x71                                | 049814: nop
    .byte 0x4E,0x71                                | 049816: nop
    .byte 0x4E,0x71                                | 049818: nop
    .byte 0x4E,0x71                                | 04981A: nop
    .byte 0x4E,0x71                                | 04981C: nop
    .byte 0x4E,0x71                                | 04981E: nop
    .byte 0x4E,0x71                                | 049820: nop
    .byte 0x4E,0x71                                | 049822: nop
    .byte 0x4E,0x71                                | 049824: nop
    .byte 0x4E,0x71                                | 049826: nop
    .byte 0x4E,0x71                                | 049828: nop
    .byte 0x4E,0x71                                | 04982A: nop
    .byte 0x4E,0x71                                | 04982C: nop
    .byte 0x4E,0x71                                | 04982E: nop
    .byte 0x4E,0x71                                | 049830: nop
    .byte 0x4E,0x71                                | 049832: nop
    .byte 0x4E,0x71                                | 049834: nop
    .byte 0x4E,0x71                                | 049836: nop
    .byte 0x4E,0x71                                | 049838: nop
    .byte 0x4E,0x71                                | 04983A: nop
    .byte 0x4E,0x71                                | 04983C: nop
    .byte 0x4E,0x71                                | 04983E: nop
    .byte 0x4E,0x71                                | 049840: nop
    .byte 0x4E,0x71                                | 049842: nop
    .byte 0x4E,0x71                                | 049844: nop
    .byte 0x4E,0x71                                | 049846: nop
    .byte 0x4E,0x71                                | 049848: nop
    .byte 0x4E,0x71                                | 04984A: nop
    .byte 0x4E,0x71                                | 04984C: nop
    .byte 0x4E,0x71                                | 04984E: nop
    .byte 0x4E,0x71                                | 049850: nop
    .byte 0x4E,0x71                                | 049852: nop
    .byte 0x4E,0x71                                | 049854: nop
    .byte 0x4E,0x71                                | 049856: nop
    .byte 0xB3,0x08                                | 049858: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x04985A just before them
    .byte 0x4E,0x75                                | 04985A: rts

| bank 1 SELECTED but NOT COMMITTED: an alternate-select fragment, entry 0x4985C
| NOT a switch and NOT callable on its own. The chip must already be
| armed when this runs, and the window still shows the old bank when it
| returns: bank 1 is only pending, and the caller's own next access
| to the window commits it. Arming it here or committing it here would
| do both twice in a transaction that already has them.
sis_slap_sel1:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 04985C: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x4A            | 049862: lea (0x00087A4A).l,a1  address for alt select
    .byte 0x4E,0x71                                | 049868: nop
    .byte 0x4E,0x71                                | 04986A: nop
    .byte 0x4E,0x71                                | 04986C: nop
    .byte 0x4E,0x71                                | 04986E: nop
    .byte 0x4E,0x71                                | 049870: nop
    .byte 0x4E,0x71                                | 049872: nop
    .byte 0x4E,0x71                                | 049874: nop
    .byte 0x4E,0x71                                | 049876: nop
    .byte 0x4E,0x71                                | 049878: nop
    .byte 0x4E,0x71                                | 04987A: nop
    .byte 0x4E,0x71                                | 04987C: nop
    .byte 0x4E,0x71                                | 04987E: nop
    .byte 0x4E,0x71                                | 049880: nop
    .byte 0x4E,0x71                                | 049882: nop
    .byte 0x4E,0x71                                | 049884: nop
    .byte 0x4E,0x71                                | 049886: nop
    .byte 0x4E,0x71                                | 049888: nop
    .byte 0x4E,0x71                                | 04988A: nop
    .byte 0x4E,0x71                                | 04988C: nop
    .byte 0x4E,0x71                                | 04988E: nop
    .byte 0x4E,0x71                                | 049890: nop
    .byte 0x4E,0x71                                | 049892: nop
    .byte 0x4E,0x71                                | 049894: nop
    .byte 0x4E,0x71                                | 049896: nop
    .byte 0x4E,0x71                                | 049898: nop
    .byte 0x4E,0x71                                | 04989A: nop
    .byte 0x4E,0x71                                | 04989C: nop
    .byte 0x4E,0x71                                | 04989E: nop
    .byte 0x4E,0x71                                | 0498A0: nop
    .byte 0x4E,0x71                                | 0498A2: nop
    .byte 0x4E,0x71                                | 0498A4: nop
    .byte 0x4E,0x71                                | 0498A6: nop
    .byte 0x4E,0x71                                | 0498A8: nop
    .byte 0x4E,0x71                                | 0498AA: nop
    .byte 0x4E,0x71                                | 0498AC: nop
    .byte 0x4E,0x71                                | 0498AE: nop
    .byte 0x4E,0x71                                | 0498B0: nop
    .byte 0x4E,0x71                                | 0498B2: nop
    .byte 0x4E,0x71                                | 0498B4: nop
    .byte 0x4E,0x71                                | 0498B6: nop
    .byte 0x4E,0x71                                | 0498B8: nop
    .byte 0x4E,0x71                                | 0498BA: nop
    .byte 0x4E,0x71                                | 0498BC: nop
    .byte 0x4E,0x71                                | 0498BE: nop
    .byte 0x4E,0x71                                | 0498C0: nop
    .byte 0x4E,0x71                                | 0498C2: nop
    .byte 0x4E,0x71                                | 0498C4: nop
    .byte 0x4E,0x71                                | 0498C6: nop
    .byte 0x4E,0x71                                | 0498C8: nop
    .byte 0x4E,0x71                                | 0498CA: nop
    .byte 0x4E,0x71                                | 0498CC: nop
    .byte 0x4E,0x71                                | 0498CE: nop
    .byte 0x4E,0x71                                | 0498D0: nop
    .byte 0x4E,0x71                                | 0498D2: nop
    .byte 0x4E,0x71                                | 0498D4: nop
    .byte 0x4E,0x71                                | 0498D6: nop
    .byte 0x4E,0x71                                | 0498D8: nop
    .byte 0x4E,0x71                                | 0498DA: nop
    .byte 0x4E,0x71                                | 0498DC: nop
    .byte 0x4E,0x71                                | 0498DE: nop
    .byte 0x4E,0x71                                | 0498E0: nop
    .byte 0x4E,0x71                                | 0498E2: nop
    .byte 0x4E,0x71                                | 0498E4: nop
    .byte 0x4E,0x71                                | 0498E6: nop
    .byte 0x4E,0x71                                | 0498E8: nop
    .byte 0x4E,0x71                                | 0498EA: nop
    .byte 0x4E,0x71                                | 0498EC: nop
    .byte 0x4E,0x71                                | 0498EE: nop
    .byte 0x4E,0x71                                | 0498F0: nop
    .byte 0x4E,0x71                                | 0498F2: nop
    .byte 0x4E,0x71                                | 0498F4: nop
    .byte 0x4E,0x71                                | 0498F6: nop
    .byte 0x4E,0x71                                | 0498F8: nop
    .byte 0x4E,0x71                                | 0498FA: nop
    .byte 0x4E,0x71                                | 0498FC: nop
    .byte 0x4E,0x71                                | 0498FE: nop
    .byte 0x4E,0x71                                | 049900: nop
    .byte 0x4E,0x71                                | 049902: nop
    .byte 0x4E,0x71                                | 049904: nop
    .byte 0x4E,0x71                                | 049906: nop
    .byte 0x4E,0x71                                | 049908: nop
    .byte 0x4E,0x71                                | 04990A: nop
    .byte 0x4E,0x71                                | 04990C: nop
    .byte 0x4E,0x71                                | 04990E: nop
    .byte 0x4E,0x71                                | 049910: nop
    .byte 0x4E,0x71                                | 049912: nop
    .byte 0x4E,0x71                                | 049914: nop
    .byte 0x4E,0x71                                | 049916: nop
    .byte 0x4E,0x71                                | 049918: nop
    .byte 0x4E,0x71                                | 04991A: nop
    .byte 0x4E,0x71                                | 04991C: nop
    .byte 0x4E,0x71                                | 04991E: nop
    .byte 0x4E,0x71                                | 049920: nop
    .byte 0x4E,0x71                                | 049922: nop
    .byte 0x4E,0x71                                | 049924: nop
    .byte 0x4E,0x71                                | 049926: nop
    .byte 0x4E,0x71                                | 049928: nop
    .byte 0x4E,0x71                                | 04992A: nop
    .byte 0x4E,0x71                                | 04992C: nop
    .byte 0x4E,0x71                                | 04992E: nop
    .byte 0x4E,0x71                                | 049930: nop
    .byte 0x4E,0x71                                | 049932: nop
    .byte 0x4E,0x71                                | 049934: nop
    .byte 0x4E,0x71                                | 049936: nop
    .byte 0x4E,0x71                                | 049938: nop
    .byte 0x4E,0x71                                | 04993A: nop
    .byte 0x4E,0x71                                | 04993C: nop
    .byte 0x4E,0x71                                | 04993E: nop
    .byte 0x4E,0x71                                | 049940: nop
    .byte 0x4E,0x71                                | 049942: nop
    .byte 0x4E,0x71                                | 049944: nop
    .byte 0x4E,0x71                                | 049946: nop
    .byte 0x4E,0x71                                | 049948: nop
    .byte 0x4E,0x71                                | 04994A: nop
    .byte 0x4E,0x71                                | 04994C: nop
    .byte 0x4E,0x71                                | 04994E: nop
    .byte 0x4E,0x71                                | 049950: nop
    .byte 0x4E,0x71                                | 049952: nop
    .byte 0x4E,0x71                                | 049954: nop
    .byte 0x4E,0x71                                | 049956: nop
    .byte 0xB3,0x08                                | 049958: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x04995A just before them
    .byte 0x4E,0x75                                | 04995A: rts

| bank 2 SELECTED but NOT COMMITTED: an alternate-select fragment, entry 0x4995C
| NOT a switch and NOT callable on its own. The chip must already be
| armed when this runs, and the window still shows the old bank when it
| returns: bank 2 is only pending, and the caller's own next access
| to the window commits it. Arming it here or committing it here would
| do both twice in a transaction that already has them.
sis_slap_sel2:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 04995C: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x4C            | 049962: lea (0x00087A4C).l,a1  address for alt select
    .byte 0x4E,0x71                                | 049968: nop
    .byte 0x4E,0x71                                | 04996A: nop
    .byte 0x4E,0x71                                | 04996C: nop
    .byte 0x4E,0x71                                | 04996E: nop
    .byte 0x4E,0x71                                | 049970: nop
    .byte 0x4E,0x71                                | 049972: nop
    .byte 0x4E,0x71                                | 049974: nop
    .byte 0x4E,0x71                                | 049976: nop
    .byte 0x4E,0x71                                | 049978: nop
    .byte 0x4E,0x71                                | 04997A: nop
    .byte 0x4E,0x71                                | 04997C: nop
    .byte 0x4E,0x71                                | 04997E: nop
    .byte 0x4E,0x71                                | 049980: nop
    .byte 0x4E,0x71                                | 049982: nop
    .byte 0x4E,0x71                                | 049984: nop
    .byte 0x4E,0x71                                | 049986: nop
    .byte 0x4E,0x71                                | 049988: nop
    .byte 0x4E,0x71                                | 04998A: nop
    .byte 0x4E,0x71                                | 04998C: nop
    .byte 0x4E,0x71                                | 04998E: nop
    .byte 0x4E,0x71                                | 049990: nop
    .byte 0x4E,0x71                                | 049992: nop
    .byte 0x4E,0x71                                | 049994: nop
    .byte 0x4E,0x71                                | 049996: nop
    .byte 0x4E,0x71                                | 049998: nop
    .byte 0x4E,0x71                                | 04999A: nop
    .byte 0x4E,0x71                                | 04999C: nop
    .byte 0x4E,0x71                                | 04999E: nop
    .byte 0x4E,0x71                                | 0499A0: nop
    .byte 0x4E,0x71                                | 0499A2: nop
    .byte 0x4E,0x71                                | 0499A4: nop
    .byte 0x4E,0x71                                | 0499A6: nop
    .byte 0x4E,0x71                                | 0499A8: nop
    .byte 0x4E,0x71                                | 0499AA: nop
    .byte 0x4E,0x71                                | 0499AC: nop
    .byte 0x4E,0x71                                | 0499AE: nop
    .byte 0x4E,0x71                                | 0499B0: nop
    .byte 0x4E,0x71                                | 0499B2: nop
    .byte 0x4E,0x71                                | 0499B4: nop
    .byte 0x4E,0x71                                | 0499B6: nop
    .byte 0x4E,0x71                                | 0499B8: nop
    .byte 0x4E,0x71                                | 0499BA: nop
    .byte 0x4E,0x71                                | 0499BC: nop
    .byte 0x4E,0x71                                | 0499BE: nop
    .byte 0x4E,0x71                                | 0499C0: nop
    .byte 0x4E,0x71                                | 0499C2: nop
    .byte 0x4E,0x71                                | 0499C4: nop
    .byte 0x4E,0x71                                | 0499C6: nop
    .byte 0x4E,0x71                                | 0499C8: nop
    .byte 0x4E,0x71                                | 0499CA: nop
    .byte 0x4E,0x71                                | 0499CC: nop
    .byte 0x4E,0x71                                | 0499CE: nop
    .byte 0x4E,0x71                                | 0499D0: nop
    .byte 0x4E,0x71                                | 0499D2: nop
    .byte 0x4E,0x71                                | 0499D4: nop
    .byte 0x4E,0x71                                | 0499D6: nop
    .byte 0x4E,0x71                                | 0499D8: nop
    .byte 0x4E,0x71                                | 0499DA: nop
    .byte 0x4E,0x71                                | 0499DC: nop
    .byte 0x4E,0x71                                | 0499DE: nop
    .byte 0x4E,0x71                                | 0499E0: nop
    .byte 0x4E,0x71                                | 0499E2: nop
    .byte 0x4E,0x71                                | 0499E4: nop
    .byte 0x4E,0x71                                | 0499E6: nop
    .byte 0x4E,0x71                                | 0499E8: nop
    .byte 0x4E,0x71                                | 0499EA: nop
    .byte 0x4E,0x71                                | 0499EC: nop
    .byte 0x4E,0x71                                | 0499EE: nop
    .byte 0x4E,0x71                                | 0499F0: nop
    .byte 0x4E,0x71                                | 0499F2: nop
    .byte 0x4E,0x71                                | 0499F4: nop
    .byte 0x4E,0x71                                | 0499F6: nop
    .byte 0x4E,0x71                                | 0499F8: nop
    .byte 0x4E,0x71                                | 0499FA: nop
    .byte 0x4E,0x71                                | 0499FC: nop
    .byte 0x4E,0x71                                | 0499FE: nop
    .byte 0x4E,0x71                                | 049A00: nop
    .byte 0x4E,0x71                                | 049A02: nop
    .byte 0x4E,0x71                                | 049A04: nop
    .byte 0x4E,0x71                                | 049A06: nop
    .byte 0x4E,0x71                                | 049A08: nop
    .byte 0x4E,0x71                                | 049A0A: nop
    .byte 0x4E,0x71                                | 049A0C: nop
    .byte 0x4E,0x71                                | 049A0E: nop
    .byte 0x4E,0x71                                | 049A10: nop
    .byte 0x4E,0x71                                | 049A12: nop
    .byte 0x4E,0x71                                | 049A14: nop
    .byte 0x4E,0x71                                | 049A16: nop
    .byte 0x4E,0x71                                | 049A18: nop
    .byte 0x4E,0x71                                | 049A1A: nop
    .byte 0x4E,0x71                                | 049A1C: nop
    .byte 0x4E,0x71                                | 049A1E: nop
    .byte 0x4E,0x71                                | 049A20: nop
    .byte 0x4E,0x71                                | 049A22: nop
    .byte 0x4E,0x71                                | 049A24: nop
    .byte 0x4E,0x71                                | 049A26: nop
    .byte 0x4E,0x71                                | 049A28: nop
    .byte 0x4E,0x71                                | 049A2A: nop
    .byte 0x4E,0x71                                | 049A2C: nop
    .byte 0x4E,0x71                                | 049A2E: nop
    .byte 0x4E,0x71                                | 049A30: nop
    .byte 0x4E,0x71                                | 049A32: nop
    .byte 0x4E,0x71                                | 049A34: nop
    .byte 0x4E,0x71                                | 049A36: nop
    .byte 0x4E,0x71                                | 049A38: nop
    .byte 0x4E,0x71                                | 049A3A: nop
    .byte 0x4E,0x71                                | 049A3C: nop
    .byte 0x4E,0x71                                | 049A3E: nop
    .byte 0x4E,0x71                                | 049A40: nop
    .byte 0x4E,0x71                                | 049A42: nop
    .byte 0x4E,0x71                                | 049A44: nop
    .byte 0x4E,0x71                                | 049A46: nop
    .byte 0x4E,0x71                                | 049A48: nop
    .byte 0x4E,0x71                                | 049A4A: nop
    .byte 0x4E,0x71                                | 049A4C: nop
    .byte 0x4E,0x71                                | 049A4E: nop
    .byte 0x4E,0x71                                | 049A50: nop
    .byte 0x4E,0x71                                | 049A52: nop
    .byte 0x4E,0x71                                | 049A54: nop
    .byte 0x4E,0x71                                | 049A56: nop
    .byte 0xB3,0x08                                | 049A58: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x049A5A just before them
    .byte 0x4E,0x75                                | 049A5A: rts

| bank 3 SELECTED but NOT COMMITTED: an alternate-select fragment, entry 0x49A5C
| NOT a switch and NOT callable on its own. The chip must already be
| armed when this runs, and the window still shows the old bank when it
| returns: bank 3 is only pending, and the caller's own next access
| to the window commits it. Arming it here or committing it here would
| do both twice in a transaction that already has them.
sis_slap_sel3:
    .byte 0x41,0xF9,0x00,0x08,0x7A,0x28            | 049A5C: lea (0x00087A28).l,a0  address for alt valid
    .byte 0x43,0xF9,0x00,0x08,0x7A,0x4E            | 049A62: lea (0x00087A4E).l,a1  address for alt select
    .byte 0x4E,0x71                                | 049A68: nop
    .byte 0x4E,0x71                                | 049A6A: nop
    .byte 0x4E,0x71                                | 049A6C: nop
    .byte 0x4E,0x71                                | 049A6E: nop
    .byte 0x4E,0x71                                | 049A70: nop
    .byte 0x4E,0x71                                | 049A72: nop
    .byte 0x4E,0x71                                | 049A74: nop
    .byte 0x4E,0x71                                | 049A76: nop
    .byte 0x4E,0x71                                | 049A78: nop
    .byte 0x4E,0x71                                | 049A7A: nop
    .byte 0x4E,0x71                                | 049A7C: nop
    .byte 0x4E,0x71                                | 049A7E: nop
    .byte 0x4E,0x71                                | 049A80: nop
    .byte 0x4E,0x71                                | 049A82: nop
    .byte 0x4E,0x71                                | 049A84: nop
    .byte 0x4E,0x71                                | 049A86: nop
    .byte 0x4E,0x71                                | 049A88: nop
    .byte 0x4E,0x71                                | 049A8A: nop
    .byte 0x4E,0x71                                | 049A8C: nop
    .byte 0x4E,0x71                                | 049A8E: nop
    .byte 0x4E,0x71                                | 049A90: nop
    .byte 0x4E,0x71                                | 049A92: nop
    .byte 0x4E,0x71                                | 049A94: nop
    .byte 0x4E,0x71                                | 049A96: nop
    .byte 0x4E,0x71                                | 049A98: nop
    .byte 0x4E,0x71                                | 049A9A: nop
    .byte 0x4E,0x71                                | 049A9C: nop
    .byte 0x4E,0x71                                | 049A9E: nop
    .byte 0x4E,0x71                                | 049AA0: nop
    .byte 0x4E,0x71                                | 049AA2: nop
    .byte 0x4E,0x71                                | 049AA4: nop
    .byte 0x4E,0x71                                | 049AA6: nop
    .byte 0x4E,0x71                                | 049AA8: nop
    .byte 0x4E,0x71                                | 049AAA: nop
    .byte 0x4E,0x71                                | 049AAC: nop
    .byte 0x4E,0x71                                | 049AAE: nop
    .byte 0x4E,0x71                                | 049AB0: nop
    .byte 0x4E,0x71                                | 049AB2: nop
    .byte 0x4E,0x71                                | 049AB4: nop
    .byte 0x4E,0x71                                | 049AB6: nop
    .byte 0x4E,0x71                                | 049AB8: nop
    .byte 0x4E,0x71                                | 049ABA: nop
    .byte 0x4E,0x71                                | 049ABC: nop
    .byte 0x4E,0x71                                | 049ABE: nop
    .byte 0x4E,0x71                                | 049AC0: nop
    .byte 0x4E,0x71                                | 049AC2: nop
    .byte 0x4E,0x71                                | 049AC4: nop
    .byte 0x4E,0x71                                | 049AC6: nop
    .byte 0x4E,0x71                                | 049AC8: nop
    .byte 0x4E,0x71                                | 049ACA: nop
    .byte 0x4E,0x71                                | 049ACC: nop
    .byte 0x4E,0x71                                | 049ACE: nop
    .byte 0x4E,0x71                                | 049AD0: nop
    .byte 0x4E,0x71                                | 049AD2: nop
    .byte 0x4E,0x71                                | 049AD4: nop
    .byte 0x4E,0x71                                | 049AD6: nop
    .byte 0x4E,0x71                                | 049AD8: nop
    .byte 0x4E,0x71                                | 049ADA: nop
    .byte 0x4E,0x71                                | 049ADC: nop
    .byte 0x4E,0x71                                | 049ADE: nop
    .byte 0x4E,0x71                                | 049AE0: nop
    .byte 0x4E,0x71                                | 049AE2: nop
    .byte 0x4E,0x71                                | 049AE4: nop
    .byte 0x4E,0x71                                | 049AE6: nop
    .byte 0x4E,0x71                                | 049AE8: nop
    .byte 0x4E,0x71                                | 049AEA: nop
    .byte 0x4E,0x71                                | 049AEC: nop
    .byte 0x4E,0x71                                | 049AEE: nop
    .byte 0x4E,0x71                                | 049AF0: nop
    .byte 0x4E,0x71                                | 049AF2: nop
    .byte 0x4E,0x71                                | 049AF4: nop
    .byte 0x4E,0x71                                | 049AF6: nop
    .byte 0x4E,0x71                                | 049AF8: nop
    .byte 0x4E,0x71                                | 049AFA: nop
    .byte 0x4E,0x71                                | 049AFC: nop
    .byte 0x4E,0x71                                | 049AFE: nop
    .byte 0x4E,0x71                                | 049B00: nop
    .byte 0x4E,0x71                                | 049B02: nop
    .byte 0x4E,0x71                                | 049B04: nop
    .byte 0x4E,0x71                                | 049B06: nop
    .byte 0x4E,0x71                                | 049B08: nop
    .byte 0x4E,0x71                                | 049B0A: nop
    .byte 0x4E,0x71                                | 049B0C: nop
    .byte 0x4E,0x71                                | 049B0E: nop
    .byte 0x4E,0x71                                | 049B10: nop
    .byte 0x4E,0x71                                | 049B12: nop
    .byte 0x4E,0x71                                | 049B14: nop
    .byte 0x4E,0x71                                | 049B16: nop
    .byte 0x4E,0x71                                | 049B18: nop
    .byte 0x4E,0x71                                | 049B1A: nop
    .byte 0x4E,0x71                                | 049B1C: nop
    .byte 0x4E,0x71                                | 049B1E: nop
    .byte 0x4E,0x71                                | 049B20: nop
    .byte 0x4E,0x71                                | 049B22: nop
    .byte 0x4E,0x71                                | 049B24: nop
    .byte 0x4E,0x71                                | 049B26: nop
    .byte 0x4E,0x71                                | 049B28: nop
    .byte 0x4E,0x71                                | 049B2A: nop
    .byte 0x4E,0x71                                | 049B2C: nop
    .byte 0x4E,0x71                                | 049B2E: nop
    .byte 0x4E,0x71                                | 049B30: nop
    .byte 0x4E,0x71                                | 049B32: nop
    .byte 0x4E,0x71                                | 049B34: nop
    .byte 0x4E,0x71                                | 049B36: nop
    .byte 0x4E,0x71                                | 049B38: nop
    .byte 0x4E,0x71                                | 049B3A: nop
    .byte 0x4E,0x71                                | 049B3C: nop
    .byte 0x4E,0x71                                | 049B3E: nop
    .byte 0x4E,0x71                                | 049B40: nop
    .byte 0x4E,0x71                                | 049B42: nop
    .byte 0x4E,0x71                                | 049B44: nop
    .byte 0x4E,0x71                                | 049B46: nop
    .byte 0x4E,0x71                                | 049B48: nop
    .byte 0x4E,0x71                                | 049B4A: nop
    .byte 0x4E,0x71                                | 049B4C: nop
    .byte 0x4E,0x71                                | 049B4E: nop
    .byte 0x4E,0x71                                | 049B50: nop
    .byte 0x4E,0x71                                | 049B52: nop
    .byte 0x4E,0x71                                | 049B54: nop
    .byte 0x4E,0x71                                | 049B56: nop
    .byte 0xB3,0x08                                | 049B58: cmpm.b (a0)+,(a1)+  alt valid, then alt select; alt start is the prefetch of 0x049B5A just before them
    .byte 0x4E,0x75                                | 049B5A: rts
