SECTIONS {
 . = MODULE_AT;                                      /* from boot/map.h, see tools/build.sh */
 .image : { KEEP(*(.header)) *(.text*) *(.rodata*) *(.data*) *(.sdata*) . = ALIGN(4); image_end = .; }
 .bss (NOLOAD) : { *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); bss_end = .; }
 image_size = image_end - MODULE_AT;
 ASSERT(bss_end <= MODULE_AT + 0x1400,"the list begins there")
 /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
