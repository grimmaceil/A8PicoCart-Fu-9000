/* void trk_loop(const uint8_t *b, uint32_t p, int step, int vol, int32_t *o, int n, int kind)
 * The mixing loop: *o++ += (x + (y - x) * (p & 0xffff) / 65536) * vol, x and y the samples at p >> 16 and the next, p += step, n times. kind: bit 0
 * the high bytes of 16 bits, bit 1 unsigned. 18 cycles an output signed 8 bits, 19 of 16 bits, one more unsigned; eight unrolled, 7 cycles around
 * them, some 40 around it all. r0 b, r1 p, r2 step, r3 vol, r4 o, r12 the eights left */
	.syntax unified
	.cpu cortex-m0plus
	.thumb
	.macro ONE kind
	lsrs	r6, r1, #16
	.if \kind & 1
	lsls	r6, r6, #1
	.endif
	.if \kind & 2
	ldrb	r5, [r0, r6]
	adds	r6, #1 + (\kind & 1)
	ldrb	r6, [r0, r6]
	.else
	ldrsb	r5, [r0, r6]
	adds	r6, #1 + (\kind & 1)
	ldrsb	r6, [r0, r6]
	.endif
	subs	r6, r5
	.if \kind & 2
	subs	r5, #128
	.endif
	uxth	r7, r1
	muls	r6, r7
	asrs	r6, r6, #16
	adds	r6, r5
	muls	r6, r3
	ldr	r7, [r4]
	adds	r7, r6
	stmia	r4!, {r7}
	adds	r1, r2
	.endm

	.section .trk_ram.loop, "ax"
	.global	trk_loop
	.type	trk_loop, %function
	.thumb_func
	.balign	4
trk_loop:
	push	{r4-r7, lr}
	ldr	r5, [sp, #28]			@ kind
	lsls	r5, r5, #2
	adr	r6, 9f
	ldr	r6, [r6, r5]
	ldr	r4, [sp, #20]			@ o
	ldr	r5, [sp, #24]			@ n
	lsrs	r7, r5, #3
	mov	r12, r7
	movs	r7, #7
	ands	r5, r7
	mov	lr, r5				@ the n & 7 first, one by one
	bx	r6
	.balign	4
9:	.word	10f + 1, 11f + 1, 12f + 1, 13f + 1
	.irp	kind, 0, 1, 2, 3
1\kind:	mov	r5, lr
	cmp	r5, #0
	beq	2f
1:	ONE	\kind
	mov	r5, lr
	subs	r5, #1
	mov	lr, r5
	bne	1b
2:	mov	r7, r12
	subs	r7, #1
	bcs	3f
	pop	{r4-r7, pc}
3:	mov	r12, r7
	.rept	8
	ONE	\kind
	.endr
	b	2b
	.endr
