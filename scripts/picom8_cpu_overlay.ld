/* picoM8 CPU overlays. scripts/cpu_overlay.py splices this block into the
 * framework's generated memmap_default.ld, inside SECTIONS, after .heap.
 *
 * Only one emulated CPU runs per boot, so each CPU's SRAM-resident code and
 * tables get their own section, end-aligned at the top of main SRAM. Both
 * lie inside the heap region and are not copied by crt0:
 * platform/cpu_overlay.c copies the selected CPU there after the machine is
 * chosen and moves the heap limit down to its start. The other CPU's
 * reservation becomes heap.
 *
 * Reserves are fixed so the sections can be end-aligned. If one grows, the
 * ASSERT below fails; raise the reserve (in 256-byte steps). A build that
 * keeps a CPU in flash passes -Wl,--defsym=PICOM8_Z80_RESERVE=0.
 */
    PROVIDE(PICOM8_Z80_RESERVE = 0x6800);
    PROVIDE(PICOM8_I8080_RESERVE = 0x2400);

    .picom8_z80 (ORIGIN(RAM) + LENGTH(RAM) - PICOM8_Z80_RESERVE) :
    {
        __picom8_z80_start = .;
        *(.picom8_z80.text.*)
        *(.picom8_z80.rodata*)
        . = ALIGN(4);
        __picom8_z80_end = .;
    } AT > FLASH
    __picom8_z80_load = LOADADDR(.picom8_z80);

    .picom8_i8080 (ORIGIN(RAM) + LENGTH(RAM) - PICOM8_I8080_RESERVE) :
    {
        __picom8_i8080_start = .;
        *(.picom8_i8080.text.*)
        *(.picom8_i8080.rodata*)
        . = ALIGN(4);
        __picom8_i8080_end = .;
    } AT > FLASH
    __picom8_i8080_load = LOADADDR(.picom8_i8080);

    ASSERT(__picom8_z80_end <= ORIGIN(RAM) + LENGTH(RAM),
           "Z80 overlay exceeds PICOM8_Z80_RESERVE")
    ASSERT(__picom8_i8080_end <= ORIGIN(RAM) + LENGTH(RAM),
           "8080 overlay exceeds PICOM8_I8080_RESERVE")
    ASSERT(MIN(__picom8_z80_start, __picom8_i8080_start) >= __end__,
           "CPU overlays do not fit above static RAM")

