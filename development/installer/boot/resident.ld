SECTIONS {
 . = 0x8803f000;
 .text : { KEEP(*(.start)) *(.text*) *(.rodata*) . = ALIGN(4); }
 .data : { *(.data*) *(.sdata*) *(.bss*) *(.sbss*) *(COMMON) }
 ASSERT(SIZEOF(.data) == 0,"no variables: this runs in the flash chip")
 ASSERT(SIZEOF(.text) <= 0xff4,"one sector, with its sum and the word pair at the end")
 /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
