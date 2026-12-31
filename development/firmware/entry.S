.set noreorder
.set noat
.section .start,"ax",@progbits
.globl _start
_start:
    mfc0 $a0,$12            /* what the monitor leaves: handed to start() */
    nop
    mtc0 $0,$12             /* no interrupts; bit 22 nought: exceptions go to 81c00280 and no longer into the ROM (Night 88040c90) */
    nop
    nop
    nop
    la $t0,slot             /* the way in for interrupts, at the place where the processor wants it, written past the caches */
    la $t1,slot_end
    lui $t2,0xa1c0
    ori $t2,$t2,0x280
1:  lw $t3,0($t0)
    addiu $t0,$t0,4
    sw $t3,0($t2)
    bne $t0,$t1,1b
    addiu $t2,$t2,4
    .word 0xbc000000        /* both caches empty (Night 88075570): this part runs past them, the rest of the program through them */
    nop
    nop
    lui $sp,0xa1c0
    ori $sp,$sp,0x77c0
    la $gp,_gp
    la $t9,start
    jr $t9
    nop
/* Runs at 81c00280 on the stack of the program. The processor needs one command between reading a word from the memory and using it. s0..s8 are kept by irq() itself */
.balign 16
.globl slot
slot:
    addiu $sp,$sp,-104
    sw $at,16($sp)
    sw $v0,20($sp)
    sw $v1,24($sp)
    sw $a0,28($sp)
    sw $a1,32($sp)
    sw $a2,36($sp)
    sw $a3,40($sp)
    sw $t0,44($sp)
    sw $t1,48($sp)
    sw $t2,52($sp)
    sw $t3,56($sp)
    sw $t4,60($sp)
    sw $t5,64($sp)
    sw $t6,68($sp)
    sw $t7,72($sp)
    sw $t8,76($sp)
    sw $t9,80($sp)
    sw $ra,84($sp)
    mflo $t0
    mfhi $t1
    sw $t0,88($sp)
    sw $t1,92($sp)
    mfc0 $a0,$13
.globl slot_epc
slot_epc:
    mfc0 $a1,$14
    nop
    sw $a1,96($sp)
    la $t9,irq
    jalr $t9
    nop
    lw $t0,88($sp)
    lw $t1,92($sp)
    nop
    mtlo $t0
    mthi $t1
    lw $at,16($sp)
    lw $v0,20($sp)
    lw $v1,24($sp)
    lw $a0,28($sp)
    lw $a1,32($sp)
    lw $a2,36($sp)
    lw $a3,40($sp)
    lw $t0,44($sp)
    lw $t1,48($sp)
    lw $t2,52($sp)
    lw $t3,56($sp)
    lw $t4,60($sp)
    lw $t5,64($sp)
    lw $t6,68($sp)
    lw $t7,72($sp)
    lw $t8,76($sp)
    lw $t9,80($sp)
    lw $ra,84($sp)
    lw $k0,96($sp)
    addiu $sp,$sp,104
.globl slot_back
slot_back:
    jr $k0
    .word 0x42000010        /* rfe */
.globl slot_end
slot_end:
