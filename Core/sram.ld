ENTRY(Reset_Handler)
MEMORY {
    IMAGE (rx) : ORIGIN = 0x20008000, LENGTH = 64K
    RAM (rw)   : ORIGIN = 0x20018000, LENGTH = 160K
}
INCLUDE Core/sections.ld
