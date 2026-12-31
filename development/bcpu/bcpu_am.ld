ENTRY(am_demod)
SECTIONS {
    . = 0x81e9e700;
    .text : { KEEP(*(.text.entry)) *(.text* .rodata*) }
    /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
