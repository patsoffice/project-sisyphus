/* Place the script stream at its ROM address, for `make
 * check-scriptdata` only. This is NOT part of any shipped link: the
 * cartridge build puts sis_scripts wherever rom3.ld leaves it, and
 * nothing cares, because every reader of it is substituted and reaches
 * it by symbol.
 *
 * WHY THE ADDRESS MATTERS HERE. Three longs inside the stream point
 * back into it, and in Atari's copy they hold absolute addresses into
 * $1D40C..$1DEC0. Linking our copy at that same base makes the linker
 * resolve them to the same values, so the comparison covers those
 * twelve bytes instead of excusing them. At any other base the stream
 * is correct and the bytes differ, which would leave the only
 * relocating part of the data unchecked.
 *
 * --section-start cannot do this. The default link script matches
 * .rodata.* into .rodata before a --section-start on the input name can
 * apply, so the stream lands after the spawn tables and every pointer
 * in it comes out 0x214 bytes high. That failure LOOKS like a bad
 * generator, which is why it is written down here.
 */
SECTIONS {
    . = 0x1D40C;
    .scripts : { KEEP(*(.rodata.sis_scripts)) }

    /* Everything else, anywhere: the tables and the three port entry
     * pointers are real data with real relocations, so they have to be
     * placed for the link to succeed, but they are outside the compared
     * range. */
    .rest : {
        *(.rodata*)
        *(.data*)
        *(.bss*)
        *(COMMON)
    }

    /DISCARD/ : { *(.comment) *(.note*) }
}
