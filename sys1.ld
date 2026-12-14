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
  ASSERT(. <= 0x1006C,
         "the self-test hook slot overlaps the cartridge config bytes")

  /* Cartridge configuration the BIOS and the audit services read
     back out of ROM: $1006F is bios_counter's counter $D and
     $10072 is bios_vinit's layout byte. Settings, not extracted
     data - see src/crt0.S. */
  .cartcfg 0x1006C :
  {
    KEEP(*(.cartcfg))
  } > CART
  ASSERT(. <= 0x10080,
         "the cartridge config bytes overlap the checksum directory")

  /* Checksum directory the BIOS walks. */
  .cartdir 0x10080 :
  {
    KEEP(*(.cartdir))
  } > CART

  /* CODE REGIONS. The data run at $1D35F-$251DD splits the image,
     and the two checksum fixups inside the code split it again, so
     there are four regions to pack 83KB of code and rodata into:

       A1  $100A0-$17FFD   32606
       A2  $18000-$1D35B   21340
       B1  $251DE-$27FFD   11808
       B2  $28000-$2FFFD   32766
                           ------
                            98520

     The addresses below leave slack, but not much in A2 and B2. A
     chunk that overflows its region fails the link with an overlap
     error against the next section; move the offending object to a
     region with room rather than growing one into a fixup. */

  /* ---- region A1 ---- */

  /* $100C0, not $100A0: the directory is three entries and a
     terminator now, so it runs to $100BF. */
  .text_a 0x100C0 :
  {
    *crt0.o(.text .text.*)
    *main.o(.text .text.*)
    *frame.o(.text .text.*)
    *overlap.o(.text .text.*)
    *interp.o(.text .text.*)
    *olist.o(.text .text.*)
    *tile.o(.text .text.*)
    *sysctl.o(.text .text.*)
    *boot.o(.text .text.*)
  } > CART

  /* PACKED FROM HERE, no explicit addresses. These used to sit on
     round numbers with padding between them, which cost A1 about
     4KB in gaps - and the level data below needs every byte of it.
     The fixup at $17FFE is still explicit, so an overrun trips the
     linker rather than sliding. */
  .text_j :
  {
    *round.o(.text .text.*)
  } > CART

  .text_f :
  {
    *dchain.o(.text)
  } > CART

  .text_k :
  {
    *round2.o(.text .text.*)
  } > CART

  /* respawn.o and t6g.o moved up out of $28000/$29C00: the old
     chunk D and E addresses are still code space, but B2 now has
     to hold the whole catch-all chunk C, which is the biggest
     single object group in the image. */
  .text_d :
  {
    *respawn.o(.text .text.*)
  } > CART

  .text_e :
  {
    *t6g.o(.text .text.*)
  } > CART

  /* The level data, 10640 bytes, relocated against _level_data by
     tools/extents.py. It goes HERE rather than at the ROM's $2BE00
     because the pointers inside it are symbol-relative now, so the
     only requirement is a contiguous hole - and after packing, A1 is
     the one place in a 128KB image with one big enough.
     docs/ab-ram.md has the arithmetic and why level 6 is left out. */
  .level_data :
  {
    KEEP(*cartdata.o(.level_data))
  } > CART

  .fixup0 0x17FFE :
  {
    SHORT(0)
  } > CART

  /* ---- region A2 ---- */

  /* `.text` alone, NOT `.text .text.*`: .text_i claims slots.o's
     setup slice and .text_g its dispatch pair, and both now sit
     LATER in this script than .text_b. The linker gives an input
     section to the first output section that matches, so a wildcard
     here would swallow them. */
  .text_b 0x18000 :
  {
    *slots.o(.text)
  } > CART

  .rodata 0x1C000 :
  {
    *(.rodata)
    *(.rodata.*)
  } > CART

  /* Moved out of A1 to make the level data fit: packing A1 left it
     644 bytes short, and these two are 960 together. A2 had 1796
     spare. They are `.text.atl` by name so nothing above swallows
     them - see the note on .text_b. */
  .text_g :
  {
    *slots.o(.text.atl)
  } > CART

  .text_h :
  {
    *respawn.o(.text.atl)
  } > CART

  /* And these two, for the last 37 bytes. Moving .text_g and
     .text_h still left .level_data ending at $18023 against the
     $17FFE fixup, so rand.o and delay.o came across as well - two
     of the smallest objects in the image, and nothing cares where
     they sit. */
  .text_l :
  {
    *rand.o(.text .text.*)
    *delay.o(.text .text.*)
  } > CART

  /* The second checksum pass is shortened so its fixup lands here,
     in our own padding, instead of at $1FFFE which is inside the
     data run. src/crt0.S's directory carries the matching entry. */
  .fixup1 0x1D35C :
  {
    SHORT(0)
  } > CART

  /* ---- the data run ---- */

  /* $1D35F is ODD and must stay that way: every table inside the
     run is reached by a computed address, so a byte of drift
     silently moves all of them. The section has no alignment. */
  .cartdata_1d35f 0x1D35F :
  {
    KEEP(*(.cartdata_1d35f))
  } > CART
  ASSERT(. == 0x251DE,
         "the $1D35F data run is not 32383 bytes; re-run tools/extents.py")

  /* ---- region B1 ---- */

  .text_i 0x251DE :
  {
    *slots.o(.text.setup)
    *dchain.o(.text.setup)
    *bios.o(.text.setup)
  } > CART

  /* board.o moved out of .text_a and down here. A1 is packed tight
     against the level data - 10640 bytes needing one contiguous
     hole, and A1 is the only region with one - so every byte the
     board wiring gains there pushes the blob into the $17FFE fixup.
     It gained sixty for the staged accesses and the link stopped.
     B1 has room and the wiring only grows from here. */
  .text_m :
  {
    *board.o(.text .text.*)
  } > CART

  .fixup2 0x27FFE :
  {
    SHORT(0)
  } > CART

  /* ---- region B2 ---- */

  /* The catch-all. It is the biggest group in the image, so it gets
     the whole of the last pass to itself. */
  .text_c 0x28000 :
  {
    *display.o(.text .text.*)
    *phys.o(.text .text.*)
    *extents.o(.text .text.*)
    *(EXCLUDE_FILE (*respawn.o *t6g.o *dchain.o) .text)
    *(EXCLUDE_FILE (*respawn.o *t6g.o *dchain.o) .text.*)
  } > CART

  .fixup3 0x2FFFE :
  {
    SHORT(0)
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
  /* The stand-in sound latch, pinned at a FIXED address so the
     board contexts can name it as a compile-time constant. $158AC
     hands the sound id to the driver through $23C on the real
     board, so there is no RAM cell to borrow and this byte is ours;
     putting it here rather than letting the linker place it in
     .bss is what lets every context holding it stay const in ROM,
     which work RAM cannot afford. src/board.c's B_SND_LATCH must
     match this address - the ASSERT below is the tie. */
  .sndlatch 0x401C48 (NOLOAD) :
  {
    *(.sndlatch)
  } > RAM
  ASSERT(ADDR(.sndlatch) == 0x401C48,
         "RAM: the sound latch moved; src/board.c's B_SND_LATCH must agree")

  .data 0x401C4C :
  {
    _data_start = .;
    *(.data)
    *(.data.*)
    _data_end = .;
  } > RAM AT > CART

  _data_load = LOADADDR(.data);

  .bss :
  {
    _bss_start = .;
    *(.bss)
    *(.bss.*)
    *(COMMON)
    _bss_end = .;
  } > RAM

  /* THE WORK-RAM RECORD. The game's fixed cells are not allocated -
     the board's layout fixes them - so each run is an absolute symbol
     and an `extern uint8_t[]` in the generated header. Naming them
     lets the compiler emit absolute addressing, which is what the ROM
     does: `clr.b $400008` in six bytes, against the eight an address
     carried in a context field costs, and with no register tied up
     across calls.

     INCLUDED, NOT WRITTEN HERE. tools/memmap.py holds the map and
     emits this fragment, a header for the C, and real objects for
     host builds. The first attempt at this put one cell's address in
     two linker scripts and a comment, which is the same duplication a
     name was supposed to end. */
  INCLUDE build/memmap.ld

  /* .bss is the lowest thing this script allocates in work RAM, so a
     cell drifting under it would be silently overwritten at runtime.
     The checks are generated from the same table - their lengths come
     from it - and this names the limit they test against. */
  _memmap_limit = ADDR(.bss);
  INCLUDE build/memmap_assert.ld

  _stack_top = 0x401F00;

  /* Leave the stack at least $200 to come down into. If this ever
   * trips, the answer is to make more of the port's context tables
   * const so they land in ROM, not to move the stack. */
  ASSERT(_bss_end <= _stack_top - 0x200,
         "RAM: .bss has grown into the stack's headroom below $401F00")
}
