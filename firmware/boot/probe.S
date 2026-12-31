/* Emulator reset entry. No inherited stack, global pointer or startup code. */
.set noreorder
.set noat
.section .start,"ax",@progbits
.globl _start
_start:
    la $sp, stack_top
    la $t0, bss_begin
    la $t1, bss_end
1:  beq $t0,$t1,2f
    nop
    sw $zero,0($t0)
    b 1b
    addiu $t0,$t0,4
2:  jal boot_probe
    nop
.globl probe_done
probe_done:
    b probe_done
    nop
