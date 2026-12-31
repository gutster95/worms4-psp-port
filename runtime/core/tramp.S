    .set noreorder
    .set noat
    .text
/* Called by a stub: ra -> data words; 0(sp) = caller's ra, 4(sp) = caller's at, caller's sp = sp + 16. */
    .globl emu_tramp
emu_tramp:
    addiu $sp, $sp, -304                 /* 16 bytes of argument area, then Frame: r[32] +16, hi +144, lo +148, f[32] +152 */
    .irp n,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,30
    sw $\n, 16+4*\n($sp)
    .endr
    sw $0, 16($sp)
    lw $2, 304($sp)
    lw $3, 308($sp)
    addiu $4, $sp, 320
    sw $2, 16+4*31($sp)
    sw $3, 16+4*1($sp)
    sw $4, 16+4*29($sp)
    mfhi $2
    mflo $3
    sw $2, 144($sp)
    sw $3, 148($sp)
    .irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    swc1 $f\n, 152+4*\n($sp)
    .endr
    lw $6, 0($26)
    move $5, $31
    lui $2, %hi(emu_run)
    addiu $2, $2, %lo(emu_run)
    jalr $2
    addiu $4, $sp, 16
    move $31, $2
    lw $2, 16+4*31($sp)
    lw $3, 16+4*1($sp)
    sw $2, 304($sp)
    sw $3, 308($sp)
    lw $2, 144($sp)
    lw $3, 148($sp)
    mthi $2
    mtlo $3
    .irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    lwc1 $f\n, 152+4*\n($sp)
    .endr
    .irp n,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,28,30
    lw $\n, 16+4*\n($sp)
    .endr
    jr $31
    addiu $sp, $sp, 304
/* void game_call(u32 fn, u32 *io): a0-a3,t0-t3 from io[0..7], f12-f15 from io[8..11], gp io[12]; v0 -> io[0], f0 -> io[8] */
    .globl game_call
game_call:
    addiu $sp, $sp, -112
    .irp n,16,17,18,19,20,21,22,23
    sw $\n, 4*(\n-16)+16($sp)
    .endr
    sw $28, 48($sp)
    sw $30, 52($sp)
    sw $31, 56($sp)
    sw $5, 60($sp)
    .irp n,20,21,22,23,24,25,26,27,28,29,30,31
    swc1 $f\n, 64+4*(\n-20)($sp)
    .endr
    move $25, $4
    move $24, $5
    .irp n,4,5,6,7,8,9,10,11
    lw $\n, 4*(\n-4)($24)
    .endr
    .irp n,12,13,14,15
    lwc1 $f\n, 32+4*(\n-12)($24)
    .endr
    lw $28, 48($24)
    move $16, $sp                        /* PS2 code expects a stack aligned to 16 bytes (sq/lq round their address down) */
    li $2, -16
    jalr $25
    and $sp, $sp, $2
    move $sp, $16
    lw $5, 60($sp)
    sw $2, 0($5)
    swc1 $f0, 32($5)
    .irp n,16,17,18,19,20,21,22,23
    lw $\n, 4*(\n-16)+16($sp)
    .endr
    lw $28, 48($sp)
    lw $30, 52($sp)
    lw $31, 56($sp)
    .irp n,20,21,22,23,24,25,26,27,28,29,30,31
    lwc1 $f\n, 64+4*(\n-20)($sp)
    .endr
    jr $31
    addiu $sp, $sp, 112
    .globl set_ctx
set_ctx:
    sw $4, 0($26)
    lui $2, 0x3f80                       /* vf0 = 0, 0, 0, 1: native code reads it from here */
    sw $0, 0x228($4)
    sw $0, 0x22c($4)
    sw $0, 0x230($4)
    sw $2, 0x234($4)
    lui $2, 0x0100                       /* like the PS2: denormals are zero, round towards zero, no exceptions */
    ori $2, $2, 1
    ctc1 $2, $31
    nop
    jr $31
    nop
/* Light way into a C hook that replaces a whole game function: at = u32 hook(Frame *, Ctx *). Only what a function may read is
   put into the Frame; everything a caller must not rely on is left alone. Result with sign extension into v0. */
    .globl hook_tramp
hook_tramp:
    addiu $sp, $sp, -304
    .irp n,4,5,6,7,8,9,10,11,16,17,18,19,20,21,22,23,28,30,31
    sw $\n, 16+4*\n($sp)
    .endr
    addiu $2, $sp, 304
    sw $2, 16+4*29($sp)
    .irp n,12,13,14,15,16,17,18,19
    swc1 $f\n, 152+4*\n($sp)
    .endr
    lw $5, 0($26)
    jalr $1
    addiu $4, $sp, 16
    lw $3, 0($26)
    sra $4, $2, 31
    lw $31, 16+4*31($sp)
    lw $28, 16+4*28($sp)
    sw $4, 8($3)
    sw $2, 0x88($3)
    jr $31
    addiu $sp, $sp, 304
/* The same for an observer at the start of a function, which then goes on: at = void observer(Frame *, Ctx *), returns to t9's place */
    .globl obs_tramp
obs_tramp:
    addiu $sp, $sp, -304
    .irp n,4,5,6,7,8,9,10,11,16,17,18,19,20,21,22,23,25,28,30,31
    sw $\n, 16+4*\n($sp)
    .endr
    addiu $2, $sp, 304
    sw $2, 16+4*29($sp)
    .irp n,12,13,14,15,16,17,18,19
    swc1 $f\n, 152+4*\n($sp)
    .endr
    lw $5, 0($26)
    jalr $1
    addiu $4, $sp, 16
    .irp n,4,5,6,7,8,9,10,11,25,28,31
    lw $\n, 16+4*\n($sp)
    .endr
    .irp n,12,13,14,15,16,17,18,19
    lwc1 $f\n, 152+4*\n($sp)
    .endr
    jr $25
    addiu $sp, $sp, 304
/* Stop watches (timed.txt): t8 = number of the watch, enter through obs_tramp, the function returns to time_exit */
    .globl o_time
o_time:
    j time_enter
    move $6, $24
    .globl o_kid
o_kid:
    j kid_enter
    move $6, $24
    .globl time_exit
time_exit:
    addiu $sp, $sp, -48
    sw $2, 16($sp)
    sw $3, 20($sp)
    swc1 $f0, 24($sp)
    swc1 $f1, 28($sp)
    jal time_leave
    nop
    move $31, $2
    lw $2, 16($sp)
    lw $3, 20($sp)
    lwc1 $f0, 24($sp)
    lwc1 $f1, 28($sp)
    jr $31
    addiu $sp, $sp, 48
/* malloc's search (4f4bf0) through a free list for the smallest gap that is large enough, jumped to from 4f4cf8: a3 class, t0 its list, s1 size, result a0, goes on at 4f4d64.
   The original always reads the whole list, a cache miss per gap. This one stops at an exact fit and looks at 24 gaps of a class at most; without a fit among them
   it goes on with the next class, where every gap is large enough. Only if nothing is found that way, everything is read as in the original. */
    .globl best_fit
best_fit:
    lui $6, 0x7ff
    ori $6, $6, 0xfffc
    lui $24, %hi(best_fit_back)
    move $12, $0            /* a class was left early */
    move $13, $7
    move $14, $8
    li $15, 24
1:  move $11, $15
    lw $5, 0($8)
2:  lw $2, 0($5)
    beqz $2, 5f
    and $2, $2, $6
    subu $3, $2, $17
    bltz $3, 3f
    slt $2, $3, $9
    beqz $2, 3f
    nop
    move $9, $3
    beqz $3, 6f
    move $4, $5
3:  addiu $11, $11, -1
    bgtz $11, 2b
    lw $5, 4($5)
    li $12, 1
5:  bnez $4, 6f
    addiu $7, $7, 1
    slti $2, $7, 32
    bnez $2, 1b
    addiu $8, $8, 12
    beqz $12, 6f
    move $12, $0
    move $7, $13
    move $8, $14
    lui $15, 0x7fff
    b 1b
    nop
6:  lw $24, %lo(best_fit_back)($24)
    jr $24
    nop
    .data
    .globl best_fit_back
best_fit_back: .word 0
    .text
/* the same with six arguments: node_call6(a0, a1, a2, a3, t0, t1, fn) */
    .globl node_call6
node_call6:
    addiu $sp, $sp, -32
    sw $16, 16($sp)
    sw $31, 20($sp)
    move $16, $sp
    li $2, -16
    jalr $10
    and $sp, $sp, $2
    move $sp, $16
    lw $31, 20($sp)
    lw $16, 16($sp)
    jr $31
    addiu $sp, $sp, 32
/* the same with eight arguments, the function comes on the stack */
    .globl node_call8
node_call8:
    lw $24, 0($sp)
    addiu $sp, $sp, -32
    sw $16, 16($sp)
    sw $31, 20($sp)
    move $16, $sp
    li $2, -16
    jalr $24
    and $sp, $sp, $2
    move $sp, $16
    lw $31, 20($sp)
    lw $16, 16($sp)
    jr $31
    addiu $sp, $sp, 32
/* the same with three arguments: node_call3(a0, a1, a2, fn) */
    .globl node_call3
node_call3:
    addiu $sp, $sp, -32
    sw $16, 16($sp)
    sw $31, 20($sp)
    move $16, $sp
    li $2, -16
    jalr $7
    and $sp, $sp, $2
    move $sp, $16
    lw $31, 20($sp)
    lw $16, 16($sp)
    jr $31
    addiu $sp, $sp, 32
/* u32 node_call(a0, a1, u32 fn): from C code that runs in place of a game function (gp still is the game's); only aligns the stack */
    .globl node_call
    .globl node_callf          /* the same with a float argument, which comes and goes in f12 */
node_callf:
node_call:
    addiu $sp, $sp, -32
    sw $16, 16($sp)
    sw $31, 20($sp)
    move $16, $sp
    li $2, -16
    jalr $6
    and $sp, $sp, $2
    move $sp, $16
    lw $31, 20($sp)
    lw $16, 16($sp)
    jr $31
    addiu $sp, $sp, 32
