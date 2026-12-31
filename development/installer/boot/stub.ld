ENTRY(stub_entry)
SECTIONS {
 . = 0x81c08000;
 .text : { KEEP(*(.start)) *(.text*) *(.rodata*) }
 .data : { *(.data*) *(.sdata*) *(.bss*) *(.sbss*) *(COMMON) }
 ASSERT(SIZEOF(.data)==0,"stub must be stateless")
 ASSERT(. <= 0x81c08c00,"stub too big")
 /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
