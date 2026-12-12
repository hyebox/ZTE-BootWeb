ENTRY(_start)

MEMORY
{
    RAM (rwx) : ORIGIN = 0x8f000000, LENGTH = 0x00400000
}

SECTIONS
{
    . = ORIGIN(RAM);
    .text.boot : { KEEP(*(.text.boot)) } > RAM
    .text : ALIGN(16) { *(.text .text.*) } > RAM
    .rodata : ALIGN(16) { *(.rodata .rodata.*) } > RAM
    .data : ALIGN(16) { *(.data .data.*) } > RAM

    . = ALIGN(16);
    __bss_start = .;
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } > RAM
    . = ALIGN(16);
    __bss_end = .;

    . = ALIGN(64);
    _stack_bottom = .;
    . += 0x10000;
    _stack_top = .;
    _image_end = .;

    ASSERT(_image_end <= ORIGIN(RAM) + LENGTH(RAM),
           "HX3 BootWeb exceeds reserved 4 MiB RAM window")
}
