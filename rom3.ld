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
  /* The 17/18 socket pairs. 16KB parts, so four of them, which is
     what Indiana Jones stuffs its 17 pair with - 136036.456/457 at
     $30000/$30001. 32KB parts would fill the window from the 17 pair
     alone, at the same offsets, if a frontier ever needs it. */
  ROM3 (rx) : ORIGIN = 0x030000, LENGTH = 64K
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

  /* .bss IS ALLOWED, and this is where it goes.
     $401C4C is the same address sys1.ld gives our cartridge's own
     .data, and for the same reason: the game's cells fill work RAM up
     to the record block's end at $401C47, so from $401C4C to the
     stack is space the GENUINE cartridge does not use either. A
     substituted routine needing a witness - the painter's bank
     request, whose perform actually makes the access - writes here.

     The risk is stated rather than hidden: this is Atari's machine and
     the claim that $401C4C is free rests on the record block's extent.
     If it is wrong, check-sub is what shows it. */
  .bss 0x401C4C (NOLOAD) : { *(.bss .bss.*) *(COMMON) }
  ASSERT(ADDR(.bss) + SIZEOF(.bss) <= 0x401D00,
         "ROM3: .bss has grown past the slack above the record block")

  /DISCARD/ :
  {
    *(.vectors)
    *(.comment)
    *(.note.*)
  }
}
