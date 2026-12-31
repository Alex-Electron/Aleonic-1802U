/* the program runs through the caches (8...), all variables, the picture and the stack lie past them (a...). Used: the places that the loader of 0.36A has proven on the radio (boot/map.h) */
ENTRY(_start)
SECTIONS {
 /* in the big memory: letters, tables, and the code that is needed once. It comes in pieces (pieces_in in main.c) */
 .words 0x821fc000 : { labels_start = .; *app.o(.rodata.*.str1.4) *pages.o(.rodata.*.str1.4) *satui.o(.rodata.*.str1.4) labels_end = .; }
 ASSERT(labels_end <= 0x82200000,"labels")
 /* Separate from Night variables (end 820c0000), audio slots (82110000+)
    and the normal image. Only the boot code writes these LCD functions. */
 .lcd 0x820e0000 : { lcd_start = .; *app.o(.text.app_draw .text.rl_draw*) *pages.o(.text.curve_draw) *satui.o(.text.su_draw) lcd_end = .; }
 ASSERT(lcd_end <= 0x820f0000,"LCD code")
 .big 0x82140000 : { big_begin = .;
   *rxtrace.o(.text* .rodata*) *satstage.o(.text* .rodata*) *sat155.o(.text* .rodata*) *satui.o(.text* .rodata*) *pmr_axis.o(.text* .rodata*) *arts.o(.text* .rodata*) *app.o(.text* .rodata* .data*) *view.o(.text* .rodata* .data*) *scan.o(.text* .rodata* .data*) *sweep.o(.text* .rodata* .data*) *edit.o(.text* .rodata* .data*) *write.o(.text* .rodata* .data*) *text.o(.text* .rodata* .data*) *slots.o(.text* .rodata* .data*) *origin.o(.text* .rodata* .data*) *keep.o(.text* .rodata* .data*) *rec.o(.text* .rodata* .data*)
   *(.rodata.probe_audio) *(.text.far) *fonts.o(.text* .rodata* .data*) *gfx.o(.text* .rodata* .data*) *pages.o(.text* .rodata* .data*) *spectrum.o(.text* .rodata* .data*) *bridge.o(.text* .rodata* .data*) *chip.o(.text* .rodata* .data*) *fast.o(.data*) *nv.o(.text* .rodata* .data*) *voice.o(.text* .rodata* .data*) *sms.o(.text* .rodata* .data*) *speech.o(.text* .rodata* .data*)
   *main.o(.text.run .rodata.run .text.keys .text.whole .text.push .text.to_panel .text.measure .text.clock_check .text.millis .text.light_level .text.lamp .text.lights .text.light_off .text.uart_set)
   /* Post-load only. Keep start, IRQ and clock paths in their original regions. */
   *radio.o(.text.move .text.walk .text.filters .text.halve .text.receiver_on .text.rf_shift .text.rf_far .text.set_zero)
   *core.o(.text.sum .text.core_sound) *sound.o(.text.sound_gain .text.sound_beep) *aleonic_rx.o(.text.arx_init .text.arx_end .rodata* .text.level31_target*)
   *radio.o(.rodata* .text.tx_zero .text.tx_halve .text.rf_tables .text.table .text.steps .text.serial .text.rf_width .text.rf_hop .text.rf_words .text.rf_tune .text.rf_turn) *core.o(.text.automatic_ok* .text.tx_close* .text.tx_fill .text.core_start .rodata.bcpu_am_code .rodata.bcpu_am_hook .text.core_dmr .text.core_listen .text.core_quiet .text.air_* .text.tx_fill .text.tx_open .text.tx_load .text.tx_follow .text.tx_send .text.text_step .text.text_burst .text.text_shut .text.dmr_give .text.dmr_open .text.tx_talk .text.talk_* .rodata.talk_none .text.tx_sound .rodata.ramp_up .rodata.mic_hp) *sound.o(.text.sound_open .text.change .text.conv .text.am_telemetry .text.am_atan2 .text.am_isqrt .text.am_reset .text.sound_follow .rodata*)
   *(.labels) . = ALIGN(4); lcd_blob = .; KEEP(*(.lcdpack)) lcd_limit = .; *(.data*) . = ALIGN(16); _gp = . + 0x7ff0; *(.sdata*) . = ALIGN(4); big_end = .; }
 .bigbss (NOLOAD) : { bigbss_begin = .; *(.sbss*) *rxtrace.o(.bss*) *sound.o(.bss.mic_level) *fonts.o(.bss*) *satstage.o(.bss*) *app.o(.bss* COMMON) *view.o(.bss* COMMON) *scan.o(.bss* COMMON) *sweep.o(.bss* COMMON) *edit.o(.bss* COMMON) *text.o(.bss* COMMON) *slots.o(.bss* COMMON) *origin.o(.bss* COMMON) *keep.o(.bss* COMMON)
   *gfx.o(.bss* COMMON) *pages.o(.bss* COMMON) *spectrum.o(.bss* COMMON) *bridge.o(.bss* COMMON) *chip.o(.bss* .sbss* COMMON) *fast.o(.bss* COMMON) *nv.o(.bss* COMMON) *voice.o(.bss* .sbss* COMMON) *sms.o(.bss* .sbss* COMMON) *speech.o(.bss* .sbss* COMMON) *rec.o(.bss* .sbss* COMMON) . = ALIGN(4); bigbss_end = .; . = ALIGN(16); . += 0x8000; stack_top = .; }
 ASSERT(stack_top <= 0x821fc000,"too much for the place in the big memory")
 . = 0x81c08000;
 .image : { KEEP(*(.start)) *(.ui_pair) *(.tiny_meter) *(.text*) *(.rodata*) . = ALIGN(4); }
 ASSERT(. <= 0x81c0ec00,"program too big")
 . = 0xa1c00800;
 .live (NOLOAD) : { *(.live) }
 .bss (NOLOAD) : { bss_begin = .; *(.small_bss) *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); bss_end = .; }
 ASSERT(bss_end <= 0xa1c05800,"data too big")
 /DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
