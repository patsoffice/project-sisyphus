/* Link one routine - and only what it needs - into the ROM3 window.
 *
 * The cartridge has four empty program sockets, 17D/18D/17E/18E, and
 * docs/cartridge-expansion.md confirms the window they fill,
 * $30000-$3FFFF, is wired on a Marble board and decoded by the
 * motherboard. MAME maps $000000-$07FFFF as ROM outright, so the
 * address space is already there; the sockets are simply unstuffed.
 *
 * WHAT THIS IS FOR. A routine built here can be substituted for the
 * ROM's own: patch the cartridge's call sites to reach $30000 instead
 * of $1xxxx and the genuine game calls OUR version, with its real
 * inputs, in its real order. That turns "is this port correct" from an
 * argument about fixtures into a pass or fail, one function at a time,
 * working up from the leaves. tests/phosphor/callrec.rhai records the
 * two runs and diffs them by call index.
 *
 * TEMPORARY BY DESIGN. The end state is the port fitting in the
 * cartridge's own 128K, with ROM3 empty as Atari shipped it. Nothing
 * here should grow a dependency that assumes otherwise.
 *
 * WHY A SEPARATE SCRIPT rather than a section in sys1.ld: the objects
 * are the SAME objects, linked a second time at a different origin.
 * sys1.ld places whole object files by name, which would drag every
 * routine in a translation unit along with the one wanted. Here the
 * objects are built with -ffunction-sections and the link runs with
 * --gc-sections, so the shim is the only root and the linker keeps
 * exactly its transitive closure. The size of the output is therefore
 * a measurement: it says what a routine actually depends on.
 */
ENTRY(_rom3_entry)

/* The map, for its symbols rather than its placement: nothing here
   allocates a cell, but a substituted routine is debugged against the
   GENUINE game, where a backtrace runs through real BIOS and real
   cartridge code. phosphor names an address from the ELF, so these
   are what make such a trace readable. */
INCLUDE build/memmap.ld

MEMORY
{
  /* The 17/18 socket pairs, 32KB parts with OP3 at 256: four of them,
     128KB, spanning $30000-$4FFFF. Pin 27 is /PGM or NC on a 16KB part
     and A14 on a 32KB one, so the jumper that straps MA15 there either
     SPLITS this window between the two pairs (16KB: pair 17 at
     $30000-$37FFF, pair 18 at $38000-$3FFFF) or feeds a part address
     line so that one pair spans a whole 64KB window (32KB, which is
     what marble2/3 ships). tools/cartrom.py's add_rom3 does the
     de-interleave at whichever base the part size implies.

     THE SOCKETS HOLD 128KB; A STOCK CARTRIDGE CANNOT REACH IT. The
     Marble edge carries MA1-MA15, fifteen lines, which is 32K words
     whatever is in the sockets, and nothing on the cartridge generates
     a select to tell the second pair from the first. $40000 aliases
     ROM0, the BIOS, on the motherboard decode besides, so this layout
     is wrong on a board twice over. Road Blasters and Indiana Jones
     reach $50000+ through a different PCB, LSI Cartridge 4, which
     carries MA18 and its own decode; both leave ROM3's sockets empty.

     THAT IS ACCEPTED RATHER THAN OVERLOOKED, because this window is
     scaffolding and never ships. phosphor maps $000000-$07FFFF as one
     flat program ROM with no window decode at all, which is what makes
     128KB work under the gates, and the end state has our code in the
     cartridge's own 128K with ROM3 empty as Atari shipped it. The
     faithful second half would be ROM3's A18 alias at $70000-$7FFFF,
     and it buys nothing: both layouts need a decode a Marble cartridge
     does not have, so the contiguous one is the cheap wrong answer
     instead of the expensive one.

     THREE THINGS SIZE THIS WINDOW AND THEY MOVE TOGETHER: LENGTH here,
     ROM3_SIZE and ROM3_CHIP_SIZE in tools/roms.py with add_rom3's pair
     base, and MARBLE_EXT_PROGRAM_ROM in phosphor's marblemadness.rs,
     whose entry sizes are enforced on load. A set whose zip and
     manifest disagree does not boot. */
  ROM3 (rx) : ORIGIN = 0x030000, LENGTH = 128K
}

SECTIONS
{
  /* The shims are the roots: each is an entry the patched ROM jumps
     to, reachable from nothing inside this image, so KEEP is what
     stops --gc-sections discarding the lot. Their addresses are what
     the call-site patcher writes, so they come first and in a fixed
     order - a shim that moved between builds would need every patch
     recomputed. */
  .shims 0x030000 :
  {
    KEEP(*(.rom3_shim))
    KEEP(*(.rom3_shim.*))
  } > ROM3

  /* Everything the shims reach, and nothing else. */
  .text :
  {
    *(.text .text.*)
  } > ROM3

  .rodata :
  {
    /* DATA NO CODE REACHES, which --gc-sections would drop. The list
       at $21EF2 is named by nothing in the program and is the only
       long naming the frame at $21EDA, which in turn is the only
       frame naming the group at $29B74. Atari shipped all three, so
       our image carries all three; keeping the list keeps the two
       below it, because it references them. */
    KEEP(*(.rodata.sis_anim_21ef2))
    *(.rodata .rodata.*)
    *(.rodata.str1.1)
  } > ROM3

  /* $2FF40'S SELECTORS, AT THE ADDRESS THEY WERE PROVEN AT.
     src/slapswitch.S is generated by `disasm slapstic-encode`, which
     proves each fragment on the emulator's own core with every bus
     cycle fed to the chip, instruction fetches included. The chip sees
     the addresses our code is FETCHED FROM, so the same bytes at
     another address are unproven: the NOP runs in them are placed to
     keep every prefetch off the alternate-address matchers, and their
     length is position-specific.

     SO THE ADDRESS IS PART OF THE ARTEFACT. The file records where it
     was proven in sis_slapswitch_org and the first assert fails the
     LINK if the section lands anywhere else. The second stops .rodata
     growing into it: if the image ever reaches this far the link fails
     rather than the board. Both will need a new org once the whole
     program is linked into the cartridge space; regenerate then. */
  .slapswitch sis_slapswitch_org :
  {
    KEEP(*(.slapswitch))
  } > ROM3
  ASSERT(ADDR(.slapswitch) == sis_slapswitch_org,
         "ROM3: .slapswitch is not at the org src/slapswitch.S was proven at; regenerate with disasm slapstic-encode --org")
  ASSERT(ADDR(.rodata) + SIZEOF(.rodata) <= sis_slapswitch_org,
         "ROM3: .rodata has grown into the slapstic fragments; raise SLAPSWITCH_ORG and regenerate")

  /* THE LEVEL TERRAIN, ABOVE THE FRAGMENTS. The six levels are 16KB of
     ordinary read-only data and have nothing to do with the slapstic;
     they are here only because .rodata below the fragments is not big
     enough for them and the space above is empty. romdata.py tags every
     array with SIS_LEVELDATA to land them here.

     NOT `KEEP`: --gc-sections must still be able to drop the whole blob,
     so that a directory nothing reaches shows up as an empty section
     rather than as 16KB of dead weight nobody notices. */
  .leveldata : { *(.leveldata) } > ROM3
  ASSERT(ADDR(.leveldata) >= sis_slapswitch_org + SIZEOF(.slapswitch),
         "ROM3: .leveldata overlaps the slapstic fragments")

  /* STILL NO .data. An initialised writable object would need its
     image copied into RAM before first use, and there is no startup
     path here - the shims are entered cold, one call at a time, by a
     ROM that knows nothing about us. A routine wanting one should use
     .bss and assign in the shim instead. */
  .data : { *(.data .data.*) } > ROM3
  ASSERT(SIZEOF(.data) == 0,
         "ROM3: .data is not empty; use .bss and assign in the shim")

  /* NO SYMBOL HERE RESOLVES INTO ATARI'S IMAGE ANY MORE, and this
     comment is what is left of the two that did.

     `sis_level_data = 0x2BE00` sat here until level 1 was transcribed.
     It was the directory, and every level's terrain was reached through
     it, so the single line was worth about 16KB of Atari's cartridge
     read under our own name. The directory is a real object now, in
     atari-assets/romdata_level1.h, with entry 0 pointing at our
     sis_l1_header; entries 1 to 5 still carry Atari's addresses, but
     they carry them as C initializers that romdata.py generated from
     the image, not as a symbol the linker invented.

     `sis_tile_pens = 0x2BE18` sat on the line after it for the same
     reason: src/level.h declared `extern uint8_t sis_tile_pens[202];`,
     nothing defined it, this resolved it, and all 202 bytes were read
     out of the cartridge every frame while our build carried none of
     them. It had no comment of its own and inherited the directory's.

     ANYTHING ADDED HERE NEEDS ITS OWN REASON, in writing, and
     `make check-invariants` fails on an assignment below $030000 that
     is not on romcells.py's allowlist with one.  */

  /* .bss IS ALLOWED, and it goes in sis_work_free - the slack above
     the record block, the one piece of work RAM that is ours rather
     than Atari's. A substituted routine needing a witness, like the
     painter's request whose perform makes the access, writes here.
     sys1.ld puts the cartridge's own .data at the same place, and
     neither script spells the address any more.

     The risk is stated rather than hidden: this is Atari's machine and
     the claim rests on the record block's extent. If it is wrong,
     check-sub is what shows it. */
  .bss sis_work_free (NOLOAD) : { *(.bss .bss.*) *(COMMON) }
  INCLUDE build/memmap_free.ld

  /DISCARD/ :
  {
    *(.vectors)
    *(.comment)
    *(.note.*)
  }
}
