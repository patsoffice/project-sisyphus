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
    *(.rodata .rodata.*)
    *(.rodata.str1.1)
  } > ROM3

  /* STILL NO .data. An initialised writable object would need its
     image copied into RAM before first use, and there is no startup
     path here - the shims are entered cold, one call at a time, by a
     ROM that knows nothing about us. A routine wanting one should use
     .bss and assign in the shim instead. */
  .data : { *(.data .data.*) } > ROM3
  ASSERT(SIZEOF(.data) == 0,
         "ROM3: .data is not empty; use .bss and assign in the shim")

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
