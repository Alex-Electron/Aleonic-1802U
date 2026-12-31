ENTRY(_start)
SECTIONS {
  .text 0x81c08000 : { KEEP(*(.start)) *(.text*) *(.rodata*) . = ALIGN(4); }
  .bss (NOLOAD) : { bss_begin = .; *(.bss* COMMON) . = ALIGN(4); bss_end = .; }
  stack_top = 0x81c0e000;
  ASSERT(bss_end + 4096 <= stack_top, "probe overlaps reserved stack")
  /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
