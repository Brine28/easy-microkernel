ENTRY(_start)
SECTIONS
{
    . = 0x400000;
    .text   : { *(.text.entry) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data   : { *(.data .data.*) }
    /DISCARD/ : { *(.eh_frame*) *(.note .note.*) *(.comment) *(.bss .bss.*) }
}
