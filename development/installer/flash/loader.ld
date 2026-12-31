SECTIONS {
 . = MODULE_AT;
 .image : { KEEP(*(.header)) *(.text*) *(.rodata*) *(.data*) *(.sdata*) . = ALIGN(4); own = .; own.o(.own) . = ALIGN(4); image_end = .; }
 .bss (NOLOAD) : { *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); bss_end = .; }
 image_size = image_end - MODULE_AT;
 ASSERT(image_end <= MODULE_AT + 0x1f000,"too big for a slot")
 /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
