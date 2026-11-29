@ Freestanding ARM EABI division for the LLVM fallback build.
@ ARM7TDMI has no hardware divide. Quotient/remainder are returned together.
.syntax unified
.arm
.section .iwram,"ax",%progbits
.align 2
.global __aeabi_uidiv
.global __aeabi_uidivmod
.type __aeabi_uidiv,%function
.type __aeabi_uidivmod,%function
__aeabi_uidiv:
__aeabi_uidivmod:
    cmp r1,#0
    beq .Lzero32
    mov r2,r1
    mov r1,r0
    mov r0,#0
    cmp r1,r2
    bxlo lr
    mov r3,#1
    @ Align in 16/8/4/2/1-bit jumps, then process four quotient bits
    @ per loop. This retains exact unsigned quotient/remainder, including
    @ full-width operands and the existing division-by-zero policy.
    cmp r2,r1,lsr #16
    movls r2,r2,lsl #16
    movls r3,r3,lsl #16
    cmp r2,r1,lsr #8
    movls r2,r2,lsl #8
    movls r3,r3,lsl #8
    cmp r2,r1,lsr #4
    movls r2,r2,lsl #4
    movls r3,r3,lsl #4
    cmp r2,r1,lsr #2
    movls r2,r2,lsl #2
    movls r3,r3,lsl #2
    cmp r2,r1,lsr #1
    movls r2,r2,lsl #1
    movls r3,r3,lsl #1
.Ldivide4:
    cmp r3,#8
    blo .Ldivide32
    cmp r1,r2
    subcs r1,r1,r2
    orrcs r0,r0,r3
    cmp r1,r2,lsr #1
    subcs r1,r1,r2,lsr #1
    orrcs r0,r0,r3,lsr #1
    cmp r1,r2,lsr #2
    subcs r1,r1,r2,lsr #2
    orrcs r0,r0,r3,lsr #2
    cmp r1,r2,lsr #3
    subcs r1,r1,r2,lsr #3
    orrcs r0,r0,r3,lsr #3
    mov r2,r2,lsr #4
    movs r3,r3,lsr #4
    beq .Ldivide_done
    b .Ldivide4
.Ldivide32:
    cmp r1,r2
    subcs r1,r1,r2
    orrcs r0,r0,r3
    mov r2,r2,lsr #1
    movs r3,r3,lsr #1
    bne .Ldivide32
.Ldivide_done:
    bx lr
.Lzero32:
    mov r1,r0
    mov r0,#0
    bx lr
.global __aeabi_idiv
.global __aeabi_idivmod
.type __aeabi_idiv,%function
.type __aeabi_idivmod,%function
__aeabi_idiv:
__aeabi_idivmod:
    push {r4,r5,r6,lr}
    eor r4,r0,r1
    mov r5,r0
    cmp r0,#0
    rsbmi r0,r0,#0
    cmp r1,#0
    rsbmi r1,r1,#0
    bl __aeabi_uidivmod
    cmp r4,#0
    rsbmi r0,r0,#0
    cmp r5,#0
    rsbmi r1,r1,#0
    pop {r4,r5,r6,lr}
    bx lr
.global __aeabi_uldivmod
.type __aeabi_uldivmod,%function
__aeabi_uldivmod:
    push {r4-r10,lr}
    orrs r4,r2,r3
    beq .Lzero64
    mov r4,#0     @ remainder low
    mov r5,#0     @ remainder high
    mov r6,#0     @ quotient low
    mov r7,#0     @ quotient high
    mov r8,#64
.Ldivide64:
    adds r0,r0,r0
    adcs r1,r1,r1
    adcs r4,r4,r4
    adcs r5,r5,r5
    bcs .Lsubtract64
    cmp r5,r3
    cmpeq r4,r2
    blo .Lno_sub64
.Lsubtract64:
    subs r4,r4,r2
    sbc r5,r5,r3
    adds r6,r6,r6
    adc r7,r7,r7
    orr r6,r6,#1
    b .Lnext64
.Lno_sub64:
    adds r6,r6,r6
    adc r7,r7,r7
.Lnext64:
    subs r8,r8,#1
    bne .Ldivide64
    mov r0,r6
    mov r1,r7
    mov r2,r4
    mov r3,r5
    pop {r4-r10,lr}
    bx lr
.Lzero64:
    mov r2,r0
    mov r3,r1
    mov r0,#0
    mov r1,#0
    pop {r4-r10,lr}
    bx lr
.global __aeabi_ldivmod
.type __aeabi_ldivmod,%function
__aeabi_ldivmod:
    push {r4-r6,lr}
    eor r4,r1,r3
    mov r5,r1
    cmp r1,#0
    bpl .Lpositive_n
    rsbs r0,r0,#0
    rsc r1,r1,#0
.Lpositive_n:
    cmp r3,#0
    bpl .Lpositive_d
    rsbs r2,r2,#0
    rsc r3,r3,#0
.Lpositive_d:
    bl __aeabi_uldivmod
    cmp r4,#0
    bpl .Lpositive_q
    rsbs r0,r0,#0
    rsc r1,r1,#0
.Lpositive_q:
    cmp r5,#0
    bpl .Lpositive_r
    rsbs r2,r2,#0
    rsc r3,r3,#0
.Lpositive_r:
    pop {r4-r6,lr}
    bx lr
