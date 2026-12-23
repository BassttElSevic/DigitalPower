ENTRY(Reset_Handler)
MEMORY {
    IMAGE (rx) : ORIGIN = 0x08000000, LENGTH = 16K
    RAM (rw)   : ORIGIN = 0x20000000, LENGTH = 256K
}
INCLUDE Core/sections.ld
