/* Sisyphus linker script -- cartridge (daughterboard) program ROM.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The game lives at $010000-$02FFFF. The motherboard BIOS owns
 * $000000-$007FFF (vectors, POST), jumps to the cartridge entry at
 * $010000, and walks a checksum directory at $10080. Work RAM
 * $400000-$401FFF holds .data and .bss, with the stack coming down
 * from $401F00. Vectors belong to the BIOS image, never the
 * cartridge, and are discarded here if any object emits one.
 *
 * FOUR HOLES, NOT ONE REGION. The 32383-byte data run at
 * $1D35F-$251DD splits the image, and two of the four checksum
 * fixups land inside code, splitting it again:
 *
 *     A1  $100C0-$17FFD   32574
 *     A2  $18000-$1D35B   21340
 *     B1  $251DE-$27FFD   11808
 *     B2  $28000-$2FFFD   32766
 *
 * ld fills an output section and then errors; it never spills into
 * the next hole. So WHICH OBJECTS LIVE IN WHICH HOLE has to be
 * stated, and that - nothing else - is why a linker script carries
 * object file names. An overflow fails the link with an overlap
 * against the next section, and the fix is to move an object to a
 * hole with room, never to grow one into a fixup.
 *
 * The fixup reservations are not padding. The checksum tool solves
 * the last even and the last odd byte of each pass, so a byte of code
 * sitting on one would be overwritten in the shipped image; the tool
 * refuses rather than doing it, and the explicit zero sections are
 * what keep code away in the first place. WHERE each pair sits is the
 * PASSES table's answer, not this script's: a fixup is derived from
 * the pass that produces it, so the sections below name sis_fixupN
 * and src/crt0.S's directory comes from the same table.
 *
 * Nothing is placed in the banked window $080000-$087FFF.
 */
ENTRY(_cart_entry)

MEMORY
{
  CART (rx) : ORIGIN = 0x010000, LENGTH = 128K
  RAM (rwx) : ORIGIN = 0x400000, LENGTH = 8K
}

/* THE MAP, AT FILE SCOPE so the names below can be addresses rather
   than numbers. tools/memmap.py holds it and emits this fragment, a
   header for the C and src/crt0.S, and real objects for host builds.
   Each entry is an absolute symbol, allocating nothing, which is the
   idiom this script already used for _stack_top.

   The split of duties: the map owns WHERE a named place is, this
   script owns WHAT GOES THERE. So a section below names its address
   and asserts against the next cell's, and no address in the BIOS
   contract is written here at all. */
INCLUDE build/memmap.ld

SECTIONS
{
  /* ---- the BIOS contract: fixed addresses, not our choices ----
     The four slots tile, so each cell's address is the bound on the
     one before it and the assertions need no numbers. */

  /* Jump table the BIOS chains through: entry + VBLANK + spares. */
  .cart_entry sis_cart_entry :
  {
    KEEP(*(.cart_entry))
  } > CART
  ASSERT(. <= sis_selftest_hook,
         "the jump table has grown into the self-test hook slot")

  /* RESERVED, not merely empty: the BIOS tests for a JMP opcode
     ($4EF9) here and calls it as a cartridge self-test hook. Giving
     it a section of its own stops anything drifting into the gap
     between the jump table and the checksum directory, which is
     otherwise just objcopy fill. See src/crt0.S. */
  .selftest_hook sis_selftest_hook :
  {
    KEEP(*(.selftest_hook))
  } > CART
  ASSERT(. <= sis_cartcfg,
         "the self-test hook slot overlaps the cartridge config bytes")

  /* Cartridge configuration the BIOS and the audit services read back
     out of ROM. Settings, not extracted data - see src/crt0.S. */
  .cartcfg sis_cartcfg :
  {
    KEEP(*(.cartcfg))
  } > CART
  ASSERT(. <= sis_cartdir,
         "the cartridge config bytes overlap the checksum directory")

  /* Checksum directory the BIOS walks. */
  .cartdir sis_cartdir :
  {
    KEEP(*(.cartdir))
  } > CART

  /* ---- A1, from the end of the directory to $17FFD ----
     No address: the first hole starts wherever the BIOS contract
     above ends, which is what $100C0 used to mean. Packed from here
     too - sitting objects on round numbers cost this hole about 4KB
     in gaps, and the level data needs every byte. */

  .text_a1 :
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
    *round.o(.text .text.*)
    *round2.o(.text .text.*)
    *respawn.o(.text .text.*)
    *t6g.o(.text .text.*)
    /* `.text` alone: dchain.o's setup leaves are claimed by B1. */
    *dchain.o(.text)
    /* Dealt a hole rather than left to B2's catch-all. A1 had 11786
       bytes spare and B2 was 26354 over; nothing about these three
       wants to be here, they are simply the biggest. */
    *heightfield.o(.text .text.*)
    *proxwalk.o(.text .text.*)
    *speed.o(.text .text.*)
  } > CART

  /* THE LEVEL DATA, AND IT IS OURS NOW. This held Atari's blob,
     relocated out of $2BE00 by tools/extents.py, until romdata.py
     transcribed all six levels; the arrays in romdata_levels.h are the
     same terrain as C, so carrying both put two definitions of
     sis_level_data and sis_tile_pens in one link. The extent is gone
     and this is what replaced it.

     STILL HERE AND NOT IN .rodata, for the reason the extent was: A1
     is the one contiguous hole in a 128KB image big enough for 16KB of
     terrain, and leaving it to .rodata pushes A2 into the $1D35F run.
     Every pointer inside is a symbol now, so the only requirement is
     that the hole be contiguous.

     NOT `KEEP`: --gc-sections must still be able to drop the blob, so
     a directory nothing reaches shows up as an empty section rather
     than as 16KB nobody notices. */
  .leveldata :
  {
    *(.leveldata)
  } > CART

  .fixup0 sis_fixup0 :
  {
    SHORT(0)
  } > CART

  /* ---- A2  $18000-$1D35B ---- */

  .text_a2 0x18000 :
  {
    /* `.text` alone, NOT `.text .text.*`: B1 claims slots.o's setup
       slice by name and the .atl pair is claimed just below, and the
       linker gives an input section to the first output section that
       matches - a wildcard here would swallow both. */
    *slots.o(.text)
    /* setup.o's two slices are sis_setup and sis_slotreset, which this
       chunk held while they lived in slots.c: the first in plain .text
       and the second in .text.atl. Naming both here keeps them in A2
       rather than letting them fall through to B2's catch-all. */
    *setup.o(.text)
    *slots.o(.text.atl)
    *setup.o(.text.atl)
    *respawn.o(.text.atl)
    *rand.o(.text .text.*)
    *delay.o(.text .text.*)
    /* A2's share of what B2 could not hold. */
    *display_list.o(.text .text.*)
    *mini.o(.text .text.*)
  } > CART

  /* ---- .rodata, and what would not fit beside it ----
     tools/cartpack.py names the arrays that go in the holes
     tools/extents.py frees, and in what is left of each code hole once
     its text is in. THE INCLUDE COMES FIRST because the linker gives an
     input section to the first output section that matches, and the
     wildcard below would otherwise take every array before a hole
     could.

     .rodata's address is spelled rather than flowed: the sections the
     include places sit at absolute addresses ABOVE this one, so `.` is
     past the end of A2 by the time we get here and a bare `.rodata :`
     would start there. ADDR + SIZEOF puts it back where .text_a2
     ends, which is where it has always been. */
  INCLUDE build/cartfill.ld

  .rodata ADDR(.text_a2) + SIZEOF(.text_a2) :
  {
    *(.rodata)
    *(.rodata.*)
  } > CART

  /* The second checksum pass is shortened so its fixup lands here, in
     our own padding, instead of at $1FFFE which is inside the data
     run. src/crt0.S's directory carries the matching entry. */
  .fixup1 sis_fixup1 :
  {
    SHORT(0)
  } > CART

  /* ---- the data extent, $1D35F-$251DD ----
     ONE SECTION PER SURVIVING RUN, generated. tools/extents.py drops
     every cell a C array already holds and no src/ line still reads,
     so the extent is cut into runs with holes between them, and the
     holes are bytes this image no longer carries.

     CUTTING HOLES MOVES NOTHING. Each run is placed at its own
     absolute address below, so every table our code still reaches by
     SIS_*_ADDR keeps the address Atari gave it. $1D35F is ODD, and so
     is at least one run start, which is why the generated sections
     carry no alignment: a byte of drift would silently move every
     table in a run. */
  INCLUDE build/extents.ld

  /* ---- B1  $251DE-$27FFD ----
     The setup leaves, and the board wiring. A1 is packed tight
     against the level data, so every byte the wiring gains there
     pushes the blob into the $17FFE fixup; it gained sixty for the
     staged accesses and the link stopped. The wiring only grows from
     here, and B1 has room. */

  .text_b1 0x251DE :
  {
    *slots.o(.text.setup)
    *dchain.o(.text.setup)
    *bios.o(.text.setup)
    *board.o(.text .text.*)
    /* B1's share. It was the emptiest hole in the image: 1054 bytes
       used of 11808, because the wiring it was reserved for never
       grew into it. */
    *actor.o(.text .text.*)
    *display_mob.o(.text .text.*)
    *playerstate.o(.text .text.*)
    *score.o(.text .text.*)
    *attractseq.o(.text .text.*)
    *countdown.o(.text .text.*)
  } > CART

  .fixup2 sis_fixup2 :
  {
    SHORT(0)
  } > CART

  /* ---- B2  $28000-$2FFFD ----
     The catch-all. It is the biggest group in the image, so it gets
     the whole of the last pass to itself, and anything added to the
     port lands here until it is dealt a hole of its own. */

  .text_b2 0x28000 :
  {
    *(.text)
    *(.text.*)
  } > CART

  /* $2FF40, AND THE ADDRESS IS NOT A PREFERENCE. sis_bank_write_at is
     Atari's own thirty bytes, and selecting a bank needs the chip taken
     through three states:

       fetch of $2FF5A   active     -> alt-valid
       read  of $87A28   alt-valid  -> alt-select
       write of $87A48+n alt-select -> alt-commit

     The FIRST of those is a prefetch of the routine's own penultimate
     instruction. $2FF5A is the only address that reaches the alt-valid
     matcher at all, so the thirty bytes work at $2FF40 and nowhere
     else: built at $2ECD4 on 2027-01-01 and traced, the other two steps
     still ran and slapstic-trace found zero of all three transitions
     against stock's 24 of each, with 41 bank changes against 27.

     SO THE ASSERT IS THE WHOLE POINT OF THIS SECTION. It replaces the
     796 bytes of generated constant-bank fragments this file used to
     place at an org, and unlike that org this address is Atari's,
     derived rather than searched for. The four holes report gains the
     difference. */
  .slapstic_at 0x2FF40 :
  {
    KEEP(*slapstic.o(.slapstic_at))
  } > CART
  ASSERT(ADDR(.slapstic_at) == 0x2FF40,
         "CART: sis_bank_write_at is not at $2FF40; its first chip transition is a prefetch of its own $2FF5A and it selects nothing anywhere else")
  ASSERT(SIZEOF(.slapstic_at) == 30,
         "CART: sis_bank_write_at is not Atari's 30 bytes; the prefetch only lands on $2FF5A if every instruction before it is the length Atari made it")

  .fixup3 sis_fixup3 :
  {
    SHORT(0)
  } > CART

  /* Vectors belong to the BIOS image, never the cartridge. */
  /DISCARD/ :
  {
    *(.vectors)
  }

  /* ---- work RAM ----
     $401C48, not $400000. The game's own cells fill work RAM from
     $400000, and the record block the terrain builder clears runs
     $400A9C-$401C47, so anything the linker puts at the bottom lands
     on live state: vblank_count at $400000 was sitting on the first
     scroll word, which both $1464A and $1101E clear. $401C48 is the
     first byte above that block, and the stack comes down from
     $401F00, so what is left is small on purpose. */

  /* The stand-in sound latch used to be a variable here, reserved by
     a section of its own and tied to src/board.c by an ASSERT. It is
     sis_snd_latch in the generated map below now, so neither the
     section nor the ASSERT is needed: the map reserves the byte and
     the bound check comes from the table. */

  /* sis_work_free: the slack above the record block, the one piece of
     work RAM that is ours. rom3.ld puts its witness at the same place
     and neither script spells the address. */
  .data sis_work_free :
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

  /* The work-RAM cells are in the map included at the top of this
     script. They are not allocated - the board's layout fixes them -
     so each run is an absolute symbol, which lets the compiler emit
     the absolute addressing the ROM does: `clr.b $400008` in six
     bytes, against the eight an address carried in a context field
     costs, and with no register tied up across calls. */

  /* .bss is the lowest thing this script allocates in work RAM, so a
     cell drifting under it would be silently overwritten at runtime.
     The checks are generated from the same table - their lengths come
     from it - and this names the limit they test against. */
  _memmap_limit = ADDR(.bss);
  INCLUDE build/memmap_assert.ld

  /* The stack comes down from the top of the slack, which is where
     sis_work_free ends - LESS THE OPERATOR BLOCK. $4F80 carves that
     block out of the stack pointer it is handed and leaves
     sis_bios_hictl pointing into it, so a cartridge that starts its
     stack at the cell's end is handing the BIOS its own live frames;
     the real cartridge never reloads A7 at all. Both the length and
     the reasoning come from the map. */
  _stack_top = sis_work_free_end - _bios_opblock;

  /* How far the stack may then DESCEND is the other reservation, and
     it is the generated one rom3.ld already includes: 0x1BE, measured
     off the genuine cartridge rather than guessed. This script used to
     assert its own 0x200 instead, which was both a magic number and,
     once _stack_top moved down, a stricter bound than the measurement
     - it would have failed a layout that is fine. */
  INCLUDE build/memmap_free.ld
}
