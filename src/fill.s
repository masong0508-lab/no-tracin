@ Span fill for Mode 4, run from IWRAM as ARM code.
@
@ void hspan(volatile u16 *p, s32 count, u32 value)
@   Stores `count` (> 0) halfwords of `value` (the pixel pair repeated in
@   both halves) starting at the halfword-aligned address p.

    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global hspan
hspan:
    tst     r0, #2                  @ align to a word boundary
    strhne  r2, [r0], #2
    subne   r1, r1, #1
    subs    r1, r1, #16             @ 16 halfwords = one 8-register store
    blt     2f
    push    {r4-r9}
    mov     r3, r2
    mov     r4, r2
    mov     r5, r2
    mov     r6, r2
    mov     r7, r2
    mov     r8, r2
    mov     r9, r2
1:  stmia   r0!, {r2-r9}
    subs    r1, r1, #16
    bge     1b
    pop     {r4-r9}
2:  @ r1 = remainder - 16; its low four bits are the remainder (0..15).
    mov     r3, r2
    tst     r1, #8
    stmiane r0!, {r2, r3}
    stmiane r0!, {r2, r3}
    tst     r1, #4
    stmiane r0!, {r2, r3}
    tst     r1, #2
    strne   r2, [r0], #4
    tst     r1, #1
    strhne  r2, [r0]
    bx      lr

@ Exact pixel-pair clipping and shared full/half/fine span walker.
@ r7 is span length minus one until the bulk fill. The short path reuses
@ comparison flags, and fine dots no longer call the C span fill per row.
    .macro span_rows name, stride, fine=0, exact=0
    .align 2
    .global \name
    .type \name,%function
\name:
    push {r4-r11,lr}
    ldr r4,[sp,#36]
    ldr r5,[sp,#40]
    cmp r4,#0
    ble 8f
    .if \exact
    @ LR is saved. Zero rotation keeps the color pair, eight swaps its bytes.
    ldr lr,[sp,#44]
    cmp lr,#0
    movne lr,#8
    .endif
    .if !\fine && !\exact
    mov r9,r5
    mov r10,r5
    mov r11,r5
    mov r12,r5
    .endif
3:
    ldrsh r6,[r1],#\stride
    .if \exact
    mov r7,r2,asr #12
    cmp r6,r7
    movgt r8,r6
    movgt r6,r7
    movgt r7,r8
    cmp r6,#0
    movlt r6,#0
    cmp r7,#239
    movgt r7,#239
    cmp r7,r6
    blt 7f
    tst r6,#1
    beq 9f
    bic r8,r6,#1
    add r8,r0,r8
    ldrh r9,[r8]
    and r9,r9,#255
    and r10,r5,#0xff00
    orr r9,r9,r10
    strh r9,[r8]
    add r6,r6,#1
9:
    tst r7,#1
    bne 10f
    add r8,r0,r7
    ldrh r9,[r8]
    bic r9,r9,#255
    and r10,r5,#255
    orr r9,r9,r10
    strh r9,[r8]
    sub r7,r7,#1
10:
    @ The remaining endpoints are even and odd. The first pixel is also
    @ its byte offset in Mode 4; half their difference is length minus one.
    subs r7,r7,r6
    blt 7f
    mov r7,r7,lsr #1
    add r8,r0,r6
    .else
    mov r6,r6,asr #1
    mov r7,r2,asr #13
    cmp r6,r7
    movgt r8,r6
    movgt r6,r7
    movgt r7,r8
    cmp r6,#0
    movlt r6,#0
    cmp r7,#119
    movgt r7,#119
    subs r7,r7,r6
    blt 7f
    add r8,r0,r6,lsl #1
    .endif
    cmp r7,#1
    ble 6f
    .if \fine || \exact
    mov r9,r5
    mov r10,r5
    mov r11,r5
    mov r12,r5
    .endif
    tst r8,#2
    strhne r5,[r8],#2
    subne r7,r7,#1
    subs r7,r7,#7
    blt 5f
4:
    stmia r8!,{r9-r12}
    subs r7,r7,#8
    bge 4b
5:
    tst r7,#4
    stmiane r8!,{r9-r10}
    tst r7,#2
    strne r5,[r8],#4
    tst r7,#1
    strhne r5,[r8]
    b 7f
6:
    strh r5,[r8]
    strheq r5,[r8,#2]
7:
    .if \exact
    mov r5,r5,ror lr
    .elseif \fine
    mov r5,r5,ror #8
    .endif
    add r0,r0,#240
    add r2,r2,r3
    subs r4,r4,#1
    bne 3b
8:
    pop {r4-r11,lr}
    bx lr
    .size \name,.-\name
    .endm

    span_rows hspan_rows, 2
    span_rows hspan_rows_half, 4
    span_rows hspan_rows_fine, 2, 1


@ Exact unsigned 32-bit floor square root, also used by suspension/contact.
@ Same power-of-four setup and restoring recurrence as the host reference.
@ Conditional arithmetic preserves the comparison flags and eliminates
@ the former result-register copy on each digit. No tables, RAM or stack.
    .align 2
    .global isqrt
    .type isqrt,%function
isqrt:
    mov r2,#0x40000000
    cmp r0,#65536
    movlo r2,#16384
    cmp r0,r2,lsr #8
    movlo r2,r2,lsr #8
    cmp r0,r2,lsr #4
    movlo r2,r2,lsr #4
    cmp r0,r2,lsr #2
    movlo r2,r2,lsr #2
    cmp r0,r2
    movlo r2,r2,lsr #2
    mov r1,#0
    cmp r2,#0
    beq 2f
1:
    add r3,r1,r2
    cmp r0,r3
    subhs r0,r0,r3
    mov r1,r1,lsr #1
    addhs r1,r1,r2
    movs r2,r2,lsr #2
    bne 1b
2:
    mov r0,r1
    bx lr
    .size isqrt,.-isqrt

@ Precise Remaster spans are a separate ROM path. No additional IWRAM
@ allocation; the legacy full/half/fine paths remain unchanged.
    .section .text.hspan_rows_pixel,"ax",%progbits
    span_rows hspan_rows_pixel, 2, 0, 1
