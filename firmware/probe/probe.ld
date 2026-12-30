/* probe.ld -- the ECHO's test program (probe.c): the start contract of firmware_ap.ld without its overlays.
 * Code runs in place at 0x03050000; .data follows it in the image, begins with the entry's two words and is
 * copied to 0x03004000 by the boot ROM; the 16 KiB below 0x03004000 are the stack and nothing else. */
ENTRY(PowerOn_Entry)
MEMORY
{
    FW_CODE (rx)  : ORIGIN = 0x03050000, LENGTH = 0x8000
    FW_RAM  (rwx) : ORIGIN = 0x03004000, LENGTH = 0x4000
}
SECTIONS
{
    .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) *(.ovl.* .ovl_*) . = ALIGN(4); } > FW_CODE
    .data : { KEEP(*(.data.ram_vectors)) *(.data*) . = ALIGN(4); } > FW_RAM AT> FW_CODE
    .bss (NOLOAD) : { _bss_start = .; *(.bss* COMMON) . = ALIGN(4); _bss_end = .; } > FW_RAM
    .noinit (NOLOAD) : { *(.noinit) } > FW_RAM
    /DISCARD/ : { *(.ARM.exidx*) *(.comment) *(.note*) *(.ARM.attributes) }
    ASSERT(ADDR(.data) == 0x03004000, "the entry's two words must be at 0x03004000")
}
