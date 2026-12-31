/* sim_fonts.S -- the ECHO's other fonts (firmware/drivers/fonts/echo), linked in, and the window that
 * drivers/text_load.c loads a font into (firmware_ap.ld), as big as the player's. */
    .data
.macro font name
    .balign 4
    .globl sim_font_\name
    .globl sim_font_\name\()_end
sim_font_\name:
    .incbin "\name\().fnt"
sim_font_\name\()_end:
.endm
    font Tech
    font Round
    font Clear
    font Serif
    font Code
    font Slim

    .bss
    .balign 4
    .globl __fonts_ram_start
    .globl __fonts_ram_end
__fonts_ram_start:
    .zero 99840
__fonts_ram_end:

#ifdef __linux__
    .section .note.GNU-stack,"",@progbits
#endif
