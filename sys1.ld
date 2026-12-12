/* Sisyphus linker script -- cartridge (daughterboard) program ROM.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The game lives at $010000-$02FFFF. The motherboard BIOS owns
 * $000000-$007FFF (vectors, POST) and jumps to the cartridge entry
 * at $010000: a jump table (.cart_entry) leading to crt0, with the
 * checksum directory at $10080 and code from $100A0. The .vectors
 * section is discarded if any object emits one: vectors belong to
 * the BIOS image, never the cartridge. RAM $400000-$401FFF holds
 * .data and .bss. Nothing is placed in the Slapstic window
 * $080000-$087FFF: any access there arms the bank switcher.
 * Stack top $401F00 matches the sibling System 1 homebrew layout.
 *
 * Checksum fixups: the directory checks the region in 32KB passes,
 * and the checksum tool solves the last even/odd byte of every
 * pass, which must read zero in the fresh image. Code is therefore
 * chunked around the four fixup pairs at $17FFE, $1FFFE, $27FFE,
 * and $2FFFE, each reserved by an explicit zero section. A chunk
 * that overflows its pass fails the link with an overlap error,
 * and the checksum tool refuses to overwrite a fixup that holds
 * code; a new object file lands in .text_c through the catch-all
 * until it is dealt a chunk of its own. Chunk D at $28000 holds
 * respawn.o, the first such dealing; chunk E at $29C00 holds
 * t6g.o; chunk F at $12000 holds dchain.o, carved from the first
 * pass slack when the display chain overflowed chunk C; chunk G
 * at $13C00 holds the slots.o dispatch pair, sectioned out when
 * the marble dispatch overflowed chunk B; chunk H at $14000
 * holds the respawn.o scatter pair, sectioned out when the
 * scatter overflowed chunk D; chunk I at $14400 holds the
 * slots.o setup-leaf slice, sectioned out when the cursor
 * seeder overflowed chunk B, and the BIOS $401Fxx services when
 * the catch-all chunk C filled. round.o joined them whole rather
 * than by section, because every routine in it is a setup leaf -
 * until the continue countdown took chunk I to within $120 of its
 * fixup, and round.o moved to chunk J at $10E00, the gap above
 * chunk A. That gap is $1248, and round.o has the whole of it;
 * when the rest of $10504 outgrows it the file wants splitting
 * across two chunks, since no single gap left in the image is
 * much bigger. Later slices follow the same pattern.
 */
ENTRY(_cart_entry)

MEMORY
{
  CART (rx) : ORIGIN = 0x010000, LENGTH = 128K
  RAM (rwx) : ORIGIN = 0x400000, LENGTH = 8K
}

SECTIONS
{
  /* Jump table the BIOS chains through: entry + VBLANK + spares. */
  .cart_entry 0x010000 :
  {
    KEEP(*(.cart_entry))
  } > CART
  ASSERT(. <= 0x10054,
         "the jump table has grown into the self-test hook slot at $10054")

  /* RESERVED, not merely empty: the BIOS tests for a JMP opcode
     ($4EF9) at $10054 and calls it as a cartridge self-test hook.
     We decline the hook, so this word must never be $4EF9 - see the
     long comment in src/crt0.S and project-sisyphus-v12o. Giving it
     a section of its own stops anything drifting into the gap
     between the jump table and the checksum directory, which is
     otherwise just objcopy fill. */
  .selftest_hook 0x10054 :
  {
    KEEP(*(.selftest_hook))
  } > CART
  ASSERT(. <= 0x10080,
         "the self-test hook slot overlaps the checksum directory")

  /* Checksum directory the BIOS walks. */
  .cartdir 0x10080 :
  {
    KEEP(*(.cartdir))
  } > CART

  .text_a 0x100A0 :
  {
    *crt0.o(.text .text.*)
    *main.o(.text .text.*)
    *rand.o(.text .text.*)
    *frame.o(.text .text.*)
    *delay.o(.text .text.*)
    *overlap.o(.text .text.*)
    *interp.o(.text .text.*)
    *olist.o(.text .text.*)
    *tile.o(.text .text.*)
  } > CART

  .text_j 0x10E00 :
  {
    *round.o(.text .text.*)
  } > CART

  .text_f 0x12000 :
  {
    *dchain.o(.text)
  } > CART

  .text_g 0x13C00 :
  {
    *slots.o(.text.atl)
  } > CART

  .text_h 0x14000 :
  {
    *respawn.o(.text.atl)
  } > CART

  .text_i 0x14400 :
  {
    *slots.o(.text.setup)
    *dchain.o(.text.setup)
    *bios.o(.text.setup)
  } > CART

  .text_k 0x17700 :
  {
    *round2.o(.text .text.*)
  } > CART

  .fixup0 0x17FFE :
  {
    SHORT(0)
  } > CART

  .text_b 0x18000 :
  {
    *slots.o(.text .text.*)
  } > CART

  .fixup1 0x1FFFE :
  {
    SHORT(0)
  } > CART

  .text_c 0x20000 :
  {
    *display.o(.text .text.*)
    *phys.o(.text .text.*)
    *extents.o(.text .text.*)
    *(EXCLUDE_FILE (*respawn.o *t6g.o *dchain.o) .text)
    *(EXCLUDE_FILE (*respawn.o *t6g.o *dchain.o) .text.*)
  } > CART

  .text_d 0x28000 :
  {
    *respawn.o(.text .text.*)
  } > CART

  .text_e 0x29c00 :
  {
    *t6g.o(.text .text.*)
  } > CART

  .rodata :
  {
    *(.rodata)
    *(.rodata.*)
  } > CART

  /* Vectors belong to the BIOS image, never the cartridge. */
  /DISCARD/ :
  {
    *(.vectors)
  }

  /* $401C48, not $400000. The game's own cells fill work RAM from
   * $400000, and the record block the terrain builder clears runs
   * $400A9C-$401C47, so anything the linker puts at the bottom is
   * on top of live state: vblank_count at $400000 was sitting on
   * the first scroll word, which both $1464A and $1101E clear.
   * $401C48 is the first byte above that block, and the stack
   * comes down from $401F00, so what is left is small on purpose -
   * the port's own globals belong in ROM as const wherever they
   * can be, and the ASSERT below keeps the two apart. */
  .data 0x401C48 :
  {
    _data_start = .;
    *(.data)
    *(.data.*)
    _data_end = .;
  } > RAM AT > CART

  _data_load = LOADADDR(.data);

  .fixup2 0x27FFE :
  {
    SHORT(0)
  } > CART

  .fixup3 0x2FFFE :
  {
    SHORT(0)
  } > CART

  .bss :
  {
    _bss_start = .;
    *(.bss)
    *(.bss.*)
    *(COMMON)
    _bss_end = .;
  } > RAM

  _stack_top = 0x401F00;

  /* Leave the stack at least $200 to come down into. If this ever
   * trips, the answer is to make more of the port's context tables
   * const so they land in ROM, not to move the stack. */
  ASSERT(_bss_end <= _stack_top - 0x200,
         "RAM: .bss has grown into the stack's headroom below $401F00")
}
