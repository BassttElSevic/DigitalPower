_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
    .isr_vector : { KEEP(*(.isr_vector)) } > IMAGE
    .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > IMAGE
    .ARM.exidx : { *(.ARM.exidx*) } > IMAGE
    .data : {
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT> IMAGE
    _sidata = LOADADDR(.data);
    .bss (NOLOAD) : {
        _sbss = .;
        *(.bss*) *(COMMON)
        . = ALIGN(8);
        _ebss = .;
    } > RAM
    ASSERT(_ebss <= _estack - 4096, "Main stack overlaps static memory")
}
