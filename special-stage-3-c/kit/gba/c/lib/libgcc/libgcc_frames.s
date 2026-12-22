@ The compiler's routines for doubles, whose twins in libgcc.c are C, for the console's stack (tools/README.md, The
@ console's stack): what a product of two doubles leaves under the function that asked for it. Each is the routine as its
@ twin's console build has it, written by hand from the console's instructions as `npm run dp -- read` prints them.
@
@ The stack tool assembles it with the tools' own assembler and reads each routine's pushes, stores to the stack and
@ calls (tools/gba/stack-map.mjs, routineMap), so its twin leaves the stack as the routine does, with values from the
@ Dreamport's own state as it runs. The notes that start dp: pair the routine with its twin's C. A double taken apart
@ into the caller's own locals isn't written, as those are the C's. `npm run dp -- libraries <version> --frames`
@ compares each routine with the bytes of a version's copy.

	.align 2, 0
	.global __pack_d
	.thumb
	.thumb_func
	.type __pack_d, function
__pack_d:
	push {r4-r7, lr}
	sub sp, #8
	mov r1, r0
	ldr r4, [r1, #12]
	ldr r5, [r1, #16]
	ldr r7, [r1, #4]
	mov r6, #0
	mov r2, #0
	ldr r0, [r1, #0]
	cmp r0, #1
	bhi pack_d_18
	mov r2, #1
pack_d_18:
	cmp r2, #0
	beq pack_d_38
	ldr r6, pack_d_2c
	ldr r2, pack_d_30
	ldr r3, pack_d_34
	mov r0, r4
	mov r1, r5
	orr r1, r3
	b pack_d_f0
	.hword 0x0000
pack_d_2c:
	.word 0x000007FF
pack_d_30:
	.word 0x00000000
pack_d_34:
	.word 0x00080000
pack_d_38:
	mov r2, #0
	cmp r0, #4
	bne pack_d_40
	mov r2, #1
pack_d_40:
	cmp r2, #0
	bne pack_d_8c
	mov r2, #0
	cmp r0, #2
	bne pack_d_4c
	mov r2, #1
pack_d_4c:
	cmp r2, #0
	beq pack_d_56
	mov r4, #0
	mov r5, #0
	b pack_d_f4
pack_d_56:
	mov r0, r5
	orr r0, r4
	cmp r0, #0
	beq pack_d_f4
	ldr r2, [r1, #8]
	ldr r0, pack_d_74
	cmp r2, r0
	bge pack_d_86
	sub r2, r0, r2
	cmp r2, #56
	ble pack_d_78
	mov r4, #0
	mov r5, #0
	b pack_d_e6
	.hword 0x0000
pack_d_74:
	.word 0xFFFFFC02
pack_d_78:
	mov r1, r5
	mov r0, r4
	bl __lshrdi3 @ dp:call __lshrdi3 @ dp:value r4=(unsigned int)fraction @ dp:value r5=(unsigned int)(fraction >> 32) @ dp:value r7=parts->sign
	mov r5, r1
	mov r4, r0
	b pack_d_e6
pack_d_86:
	ldr r0, pack_d_94
	cmp r2, r0
	ble pack_d_9c
pack_d_8c:
	ldr r6, pack_d_98
	mov r4, #0
	mov r5, #0
	b pack_d_f4
pack_d_94:
	.word 0x000003FF
pack_d_98:
	.word 0x000007FF
pack_d_9c:
	ldr r0, pack_d_c4
	add r6, r2, r0
	mov r0, #255
	mov r1, r4
	and r1, r0
	mov r2, #0
	cmp r1, #128
	bne pack_d_c8
	cmp r2, #0
	bne pack_d_c8
	add r0, #1
	mov r1, r4
	and r1, r0
	mov r0, r2
	orr r0, r1
	cmp r0, #0
	beq pack_d_d0
	mov r0, #128
	mov r1, #0
	b pack_d_cc
pack_d_c4:
	.word 0x000003FF
pack_d_c8:
	mov r0, #127
	mov r1, #0
pack_d_cc:
	add r4, r4, r0
	adc r5, r1
pack_d_d0:
	ldr r0, pack_d_134
	cmp r5, r0
	bls pack_d_e6
	lsl r3, r5, #31
	lsr r2, r4, #1
	mov r0, r3
	orr r0, r2
	lsr r1, r5, #1
	mov r5, r1
	mov r4, r0
	add r6, #1
pack_d_e6:
	lsl r3, r5, #24
	lsr r2, r4, #8
	mov r0, r3
	orr r0, r2
	lsr r1, r5, #8
pack_d_f0:
	mov r5, r1
	mov r4, r0
pack_d_f4:
	str r4, [sp, #0] @ dp:value (unsigned int)fraction
	ldr r2, pack_d_138
	and r2, r5
	ldr r0, [sp, #4]
	ldr r1, pack_d_13c
	and r0, r1
	orr r0, r2
	str r0, [sp, #4] @ dp:value high
	mov r2, sp
	ldr r1, pack_d_140
	mov r0, r1
	and r6, r0
	lsl r1, r6, #4
	ldr r0, pack_d_144
	ldrh r3, [r2, #6]
	and r0, r3
	orr r0, r1
	strh r0, [r2, #6] @ dp:value high >> 16
	lsl r1, r7, #7
	mov r0, #127
	ldrb r3, [r2, #7]
	and r0, r3
	orr r0, r1
	strb r0, [r2, #7] @ dp:value high >> 24
	ldr r1, [sp, #0]
	ldr r0, [sp, #4]
	str r0, [sp, #0] @ dp:value high
	str r1, [sp, #4] @ dp:value (unsigned int)fraction
	ldr r0, [sp, #0]
	ldr r1, [sp, #4]
	add sp, #8
	pop {r4-r7, pc} @ dp:return
pack_d_134:
	.word 0x1FFFFFFF
pack_d_138:
	.word 0x000FFFFF
pack_d_13c:
	.word 0xFFF00000
pack_d_140:
	.word 0x000007FF
pack_d_144:
	.word 0xFFFF800F
	.size __pack_d, .-__pack_d

	.align 2, 0
	.global __unpack_d
	.thumb
	.thumb_func
	.type __unpack_d, function
__unpack_d:
	push {r4-r7, lr}
	sub sp, #8
	mov r2, r0
	mov r6, r1
	ldr r1, [r2, #4]
	str r1, [sp, #0] @ dp:value low
	ldr r0, [r2, #0]
	str r0, [sp, #4] @ dp:value high
	mov r2, sp
	mov r4, r1
	lsl r0, r0, #12
	lsr r5, r0, #12
	ldrh r3, [r2, #6]
	lsl r0, r3, #17
	lsr r3, r0, #21
	ldrb r2, [r2, #7]
	lsr r0, r2, #7
	str r0, [r6, #4]
	cmp r3, #0
	bne unpack_d_74
	orr r1, r5
	cmp r1, #0
	bne unpack_d_34
	mov r0, #2
	str r0, [r6, #0]
	b unpack_d_c8
unpack_d_34:
	ldr r0, unpack_d_6c
	str r0, [r6, #8]
	lsr r3, r4, #24
	lsl r2, r5, #8
	mov r1, r3
	orr r1, r2
	lsl r0, r4, #8
	mov r5, r1
	mov r4, r0
	mov r0, #3
	str r0, [r6, #0]
	ldr r0, unpack_d_70
	cmp r5, r0
	bhi unpack_d_a4
	mov r7, r0
unpack_d_52:
	lsr r3, r4, #31
	lsl r2, r5, #1
	mov r1, r3
	orr r1, r2
	lsl r0, r4, #1
	mov r5, r1
	mov r4, r0
	ldr r0, [r6, #8]
	sub r0, #1
	str r0, [r6, #8]
	cmp r5, r7
	bls unpack_d_52
	b unpack_d_a4
unpack_d_6c:
	.word 0xFFFFFC02
unpack_d_70:
	.word 0x0FFFFFFF
unpack_d_74:
	ldr r0, unpack_d_88
	cmp r3, r0
	bne unpack_d_aa
	orr r1, r5
	cmp r1, #0
	bne unpack_d_8c
	mov r0, #4
	str r0, [r6, #0]
	b unpack_d_c8
	.hword 0x0000
unpack_d_88:
	.word 0x000007FF
unpack_d_8c:
	mov r2, #128
	lsl r2, r2, #12
	mov r0, #0
	mov r1, r5
	and r1, r2
	orr r1, r0
	cmp r1, #0
	beq unpack_d_a2
	mov r0, #1
	str r0, [r6, #0]
	b unpack_d_a4
unpack_d_a2:
	str r1, [r6, #0]
unpack_d_a4:
	str r4, [r6, #12]
	str r5, [r6, #16]
	b unpack_d_c8
unpack_d_aa:
	ldr r1, unpack_d_cc
	add r0, r3, r1
	str r0, [r6, #8]
	mov r0, #3
	str r0, [r6, #0]
	lsr r3, r4, #24
	lsl r2, r5, #8
	mov r1, r3
	orr r1, r2
	lsl r0, r4, #8
	ldr r2, unpack_d_d0
	ldr r3, unpack_d_d4
	orr r1, r3
	str r0, [r6, #12]
	str r1, [r6, #16]
unpack_d_c8:
	add sp, #8
	pop {r4-r7, pc} @ dp:return
unpack_d_cc:
	.word 0xFFFFFC01
unpack_d_d0:
	.word 0x00000000
unpack_d_d4:
	.word 0x10000000
	.size __unpack_d, .-__unpack_d

	.align 2, 0
	.global __muldf3
	.thumb
	.thumb_func
	.type __muldf3, function
__muldf3:
	push {r4-r7, lr}
	mov r7, r10
	mov r6, r9
	mov r5, r8
	push {r5-r7}
	sub sp, #116
	str r0, [sp, #60] @ dp:value aHigh
	str r1, [sp, #64] @ dp:value aLow
	str r2, [sp, #68] @ dp:value bHigh
	str r3, [sp, #72] @ dp:value bLow
	add r0, sp, #60
	mov r1, sp
	bl __unpack_d @ dp:call __unpack_d #1
	add r0, sp, #68
	add r4, sp, #20
	mov r1, r4
	bl __unpack_d @ dp:call __unpack_d #2
	mov r8, sp
	add r0, sp, #40
	mov r10, r0
	mov r0, #0
	ldr r1, [sp, #0]
	cmp r1, #1
	bhi muldf3_36
	mov r0, #1
muldf3_36:
	cmp r0, #0
	bne muldf3_9a
	mov r2, #0
	ldr r0, [sp, #20]
	cmp r0, #1
	bhi muldf3_44
	mov r2, #1
muldf3_44:
	cmp r2, #0
	beq muldf3_4c
	ldr r0, [sp, #4]
	b muldf3_bc
muldf3_4c:
	mov r2, #0
	cmp r1, #4
	bne muldf3_54
	mov r2, #1
muldf3_54:
	cmp r2, #0
	beq muldf3_66
	mov r1, #0
	cmp r0, #2
	bne muldf3_60
	mov r1, #1
muldf3_60:
	cmp r1, #0
	bne muldf3_7e
	b muldf3_9a
muldf3_66:
	mov r2, #0
	cmp r0, #4
	bne muldf3_6e
	mov r2, #1
muldf3_6e:
	cmp r2, #0
	beq muldf3_8e
	mov r0, #0
	cmp r1, #2
	bne muldf3_7a
	mov r0, #1
muldf3_7a:
	cmp r0, #0
	beq muldf3_88
muldf3_7e:
	ldr r0, muldf3_84
	b muldf3_286
	.hword 0x0000
muldf3_84:
	.word __thenan_df
muldf3_88:
	mov r1, r8
	ldr r0, [r1, #4]
	b muldf3_bc
muldf3_8e:
	mov r2, #0
	cmp r1, #2
	bne muldf3_96
	mov r2, #1
muldf3_96:
	cmp r2, #0
	beq muldf3_ac
muldf3_9a:
	ldr r0, [sp, #4]
	ldr r1, [sp, #24]
	eor r0, r1
	neg r1, r0
	orr r1, r0
	lsr r1, r1, #31
	str r1, [sp, #4]
	mov r0, sp
	b muldf3_286
muldf3_ac:
	mov r1, #0
	cmp r0, #2
	bne muldf3_b4
	mov r1, #1
muldf3_b4:
	cmp r1, #0
	beq muldf3_cc
	mov r2, r8
	ldr r0, [r2, #4]
muldf3_bc:
	ldr r1, [sp, #24]
	eor r0, r1
	neg r1, r0
	orr r1, r0
	lsr r1, r1, #31
	str r1, [sp, #24]
	mov r0, r4
	b muldf3_286
muldf3_cc:
	mov r4, r8
	ldr r0, [r4, #12]
	ldr r1, [r4, #16]
	mov r6, r0
	mov r7, #0
	str r1, [sp, #76] @ dp:value aParts.fraction[1]
	mov r5, #0
	str r5, [sp, #80]
	ldr r0, [sp, #32]
	ldr r1, [sp, #36]
	mov r4, r0
	str r1, [sp, #84] @ dp:value bParts.fraction[1]
	mov r0, #0
	str r0, [sp, #88]
	mov r1, r5
	mov r0, r4
	mov r3, r7
	mov r2, r6
	bl __muldi3 @ dp:call __muldi3 #1 @ dp:value r4=bParts.fraction[0] @ dp:value r6=aParts.fraction[0]
	str r0, [sp, #92] @ dp:value (unsigned int)least
	str r1, [sp, #96] @ dp:value (unsigned int)(least >> 32)
	ldr r0, [sp, #84]
	ldr r1, [sp, #88]
	mov r3, r7
	mov r2, r6
	bl __muldi3 @ dp:call __muldi3 #2 @ dp:value r4=bParts.fraction[0] @ dp:value r6=aParts.fraction[0]
	mov r7, r1
	mov r6, r0
	mov r1, r5
	mov r0, r4
	ldr r2, [sp, #76]
	ldr r3, [sp, #80]
	bl __muldi3 @ dp:call __muldi3 #3 @ dp:value r4=bParts.fraction[0] @ dp:value r6=(unsigned int)outer @ dp:value r7=(unsigned int)(outer >> 32)
	mov r5, r1
	mov r4, r0
	ldr r0, [sp, #84]
	ldr r1, [sp, #88]
	ldr r2, [sp, #76]
	ldr r3, [sp, #80]
	bl __muldi3 @ dp:call __muldi3 #4 @ dp:value r4=(unsigned int)inner @ dp:value r5=(unsigned int)(inner >> 32) @ dp:value r6=(unsigned int)outer @ dp:value r7=(unsigned int)(outer >> 32)
	str r0, [sp, #100] @ dp:value (unsigned int)most
	str r1, [sp, #104] @ dp:value (unsigned int)(most >> 32)
	mov r1, #0
	mov r2, #0
	str r1, [sp, #108]
	str r2, [sp, #112]
	mov r3, r7
	mov r2, r6
	add r2, r2, r4
	adc r3, r5
	cmp r7, r3
	bhi muldf3_144
	cmp r7, r3
	bne muldf3_14c
	cmp r6, r2
	bls muldf3_14c
muldf3_144:
	ldr r5, muldf3_29c
	ldr r4, muldf3_298
	str r4, [sp, #108]
	str r5, [sp, #112]
muldf3_14c:
	mov r1, r2
	mov r6, #0
	mov r7, r1
	ldr r0, [sp, #92]
	ldr r1, [sp, #96]
	add r6, r6, r0
	adc r7, r1
	cmp r1, r7
	bhi muldf3_168
	ldr r1, [sp, #96]
	cmp r1, r7
	bne muldf3_178
	cmp r0, r6
	bls muldf3_178
muldf3_168:
	mov r0, #1
	mov r1, #0
	ldr r4, [sp, #108]
	ldr r5, [sp, #112]
	add r4, r4, r0
	adc r5, r1
	str r4, [sp, #108]
	str r5, [sp, #112]
muldf3_178:
	mov r0, r3
	mov r2, r0
	mov r3, #0
	mov r5, r3
	mov r4, r2
	ldr r0, [sp, #100]
	ldr r1, [sp, #104]
	add r4, r4, r0
	adc r5, r1
	ldr r1, [sp, #108]
	ldr r2, [sp, #112]
	add r4, r4, r1
	adc r5, r2
	mov r0, r8
	ldr r2, [r0, #8]
	ldr r0, [sp, #28]
	add r2, r2, r0
	str r2, [sp, #48]
	mov r0, r8
	ldr r1, [r0, #4]
	ldr r0, [sp, #24]
	eor r1, r0
	neg r0, r1
	orr r0, r1
	lsr r0, r0, #31
	str r0, [sp, #44]
	add r2, #4
	str r2, [sp, #48]
	ldr r0, muldf3_2a0
	cmp r5, r0
	bls muldf3_1fa
	mov r1, #1
	mov r9, r1
	mov r8, r0
	mov r12, r2
muldf3_1be:
	mov r2, #1
	add r12, r2
	mov r0, r9
	and r0, r4
	cmp r0, #0
	beq muldf3_1e4
	lsl r3, r7, #31
	lsr r2, r6, #1
	mov r0, r3
	orr r0, r2
	lsr r1, r7, #1
	mov r7, r1
	mov r6, r0
	mov r0, r6
	mov r1, #128
	lsl r1, r1, #24
	orr r1, r7
	mov r7, r1
	mov r6, r0
muldf3_1e4:
	lsl r3, r5, #31
	lsr r2, r4, #1
	mov r0, r3
	orr r0, r2
	lsr r1, r5, #1
	mov r5, r1
	mov r4, r0
	cmp r5, r8
	bhi muldf3_1be
	mov r0, r12
	str r0, [sp, #48]
muldf3_1fa:
	ldr r0, muldf3_2a4
	cmp r5, r0
	bhi muldf3_24c
	mov r1, #128
	lsl r1, r1, #24
	mov r9, r1
	mov r8, r0
	ldr r2, [sp, #48]
	mov r12, r2
muldf3_20c:
	mov r0, #1
	neg r0, r0
	add r12, r0
	lsr r3, r4, #31
	lsl r2, r5, #1
	mov r1, r3
	orr r1, r2
	lsl r0, r4, #1
	mov r5, r1
	mov r4, r0
	mov r0, #0
	mov r1, r9
	and r1, r7
	orr r0, r1
	cmp r0, #0
	beq muldf3_236
	mov r0, #1
	orr r0, r4
	mov r1, r5
	mov r5, r1
	mov r4, r0
muldf3_236:
	lsr r3, r6, #31
	lsl r2, r7, #1
	mov r1, r3
	orr r1, r2
	lsl r0, r6, #1
	mov r7, r1
	mov r6, r0
	cmp r5, r8
	bls muldf3_20c
	mov r1, r12
	str r1, [sp, #48]
muldf3_24c:
	mov r0, #255
	mov r1, r4
	and r1, r0
	mov r2, #0
	cmp r1, #128
	bne muldf3_27a
	cmp r2, #0
	bne muldf3_27a
	add r0, #1
	mov r1, r4
	and r1, r0
	mov r0, r2
	orr r0, r1
	cmp r0, #0
	bne muldf3_272
	mov r0, r7
	orr r0, r6
	cmp r0, #0
	beq muldf3_27a
muldf3_272:
	mov r0, #128
	mov r1, #0
	add r4, r4, r0
	adc r5, r1
muldf3_27a:
	str r4, [sp, #52]
	str r5, [sp, #56]
	mov r0, #3
	mov r2, r10
	str r0, [r2, #0]
	add r0, sp, #40
muldf3_286:
	bl __pack_d @ dp:call __pack_d @ dp:value r4=(digits ? (unsigned int)(high) : (unsigned int)gba_stack_asm_sp(-128)) @ dp:value r5=(digits ? (unsigned int)(high >> 32) : (unsigned int)gba_stack_asm_caller(8)) @ dp:value r6=(digits ? (unsigned int)(low) : (unsigned int)gba_stack_asm_caller(9)) @ dp:value r7=(digits ? (unsigned int)(low >> 32) : (unsigned int)gba_stack_asm_caller(10))
	add sp, #116
	pop {r3-r5}
	mov r8, r3
	mov r9, r4
	mov r10, r5
	pop {r4-r7, pc} @ dp:return
	.hword 0x0000
muldf3_298:
	.word 0x00000000
muldf3_29c:
	.word 0x00000001
muldf3_2a0:
	.word 0x1FFFFFFF
muldf3_2a4:
	.word 0x0FFFFFFF
	.size __muldf3, .-__muldf3

	.align 2, 0
	.global __floatsidf
	.thumb
	.thumb_func
	.type __floatsidf, function
__floatsidf:
	push {r4-r5, lr}
	sub sp, #20
	mov r2, r0
	mov r0, #3
	str r0, [sp, #0] @ dp:value parts.kind
	lsr r1, r2, #31
	str r1, [sp, #4] @ dp:value parts.sign
	cmp r2, #0
	bne floatsidf_18
	mov r0, #2
	str r0, [sp, #0] @ dp:value parts.kind
	b floatsidf_6e
floatsidf_18:
	mov r0, #60
	str r0, [sp, #8]
	cmp r1, #0
	beq floatsidf_3e
	mov r0, #128
	lsl r0, r0, #24
	cmp r2, r0
	bne floatsidf_38
	ldr r1, floatsidf_34
	ldr r0, floatsidf_30
	b floatsidf_74
	.hword 0x0000
floatsidf_30:
	.word 0xC1E00000
floatsidf_34:
	.word 0x00000000
floatsidf_38:
	neg r0, r2
	asr r1, r0, #31
	b floatsidf_42
floatsidf_3e:
	mov r0, r2
	asr r1, r2, #31
floatsidf_42:
	str r0, [sp, #12]
	str r1, [sp, #16]
	ldr r0, [sp, #16]
	ldr r1, floatsidf_78
	cmp r0, r1
	bhi floatsidf_6e
	mov r5, r1
	ldr r4, [sp, #8]
floatsidf_52:
	ldr r0, [sp, #12]
	ldr r1, [sp, #16]
	lsr r3, r0, #31
	lsl r2, r1, #1
	mov r1, r3
	orr r1, r2
	lsl r0, r0, #1
	str r0, [sp, #12]
	str r1, [sp, #16]
	sub r4, #1
	ldr r0, [sp, #16]
	cmp r0, r5
	bls floatsidf_52
	str r4, [sp, #8]
floatsidf_6e:
	mov r0, sp
	bl __pack_d @ dp:call __pack_d @ dp:value r4=(value ? (unsigned int)parts.exp : (unsigned int)gba_stack_asm_caller(4)) @ dp:value r5=(value ? 0x0FFFFFFF : (unsigned int)gba_stack_asm_caller(5))
floatsidf_74:
	add sp, #20
	pop {r4-r5, pc} @ dp:return
floatsidf_78:
	.word 0x0FFFFFFF
	.size __floatsidf, .-__floatsidf

	.align 2, 0
	.global __fixdfsi
	.thumb
	.thumb_func
	.type __fixdfsi, function
__fixdfsi:
	push {lr}
	sub sp, #28
	str r0, [sp, #20] @ dp:value high
	str r1, [sp, #24] @ dp:value low
	add r0, sp, #20
	mov r1, sp
	bl __unpack_d @ dp:call __unpack_d
	mov r1, #0
	ldr r0, [sp, #0]
	cmp r0, #2
	bne fixdfsi_1a
	mov r1, #1
fixdfsi_1a:
	cmp r1, #0
	bne fixdfsi_4e
	mov r1, #0
	cmp r0, #1
	bhi fixdfsi_26
	mov r1, #1
fixdfsi_26:
	cmp r1, #0
	bne fixdfsi_4e
	mov r1, #0
	cmp r0, #4
	bne fixdfsi_32
	mov r1, #1
fixdfsi_32:
	cmp r1, #0
	beq fixdfsi_48
fixdfsi_36:
	ldr r0, [sp, #4]
	ldr r1, fixdfsi_44
	cmp r0, #0
	beq fixdfsi_6c
	add r1, #1
	b fixdfsi_6c
	.hword 0x0000
fixdfsi_44:
	.word 0x7FFFFFFF
fixdfsi_48:
	ldr r0, [sp, #8]
	cmp r0, #0
	bge fixdfsi_52
fixdfsi_4e:
	mov r0, #0
	b fixdfsi_6e
fixdfsi_52:
	cmp r0, #30
	bgt fixdfsi_36
	mov r2, #60
	sub r2, r2, r0
	ldr r0, [sp, #12]
	ldr r1, [sp, #16]
	bl __lshrdi3 @ dp:call __lshrdi3
	mov r1, r0
	ldr r0, [sp, #4]
	cmp r0, #0
	beq fixdfsi_6c
	neg r1, r1
fixdfsi_6c:
	mov r0, r1
fixdfsi_6e:
	add sp, #28
	pop {pc} @ dp:return
	.size __fixdfsi, .-__fixdfsi

	.align 2, 0
	.global __lshrdi3
	.thumb
	.thumb_func
	.type __lshrdi3, function
__lshrdi3:
	push {r4-r6, lr}
	mov r6, r1
	mov r5, r0
	cmp r2, #0
	beq lshrdi3_30
	mov r0, #32
	sub r0, r0, r2
	cmp r0, #0
	bgt lshrdi3_1c
	mov r4, #0
	neg r0, r0
	mov r3, r6
	lsr r3, r0
	b lshrdi3_2c
lshrdi3_1c:
	mov r1, r6
	lsl r1, r0
	mov r4, r6
	lsr r4, r2
	mov r0, r5
	lsr r0, r2
	mov r3, r0
	orr r3, r1
lshrdi3_2c:
	mov r1, r4
	mov r0, r3
lshrdi3_30:
	pop {r4-r6, pc} @ dp:return
	.size __lshrdi3, .-__lshrdi3

	.align 2, 0
	.global __muldi3
	.thumb
	.thumb_func
	.type __muldi3, function
__muldi3:
	push {r4-r7, lr}
	sub sp, #16
	str r0, [sp, #0] @ dp:value aLow
	str r1, [sp, #4] @ dp:value aHigh
	str r2, [sp, #8] @ dp:value bLow
	str r3, [sp, #12] @ dp:value bHigh
	ldr r3, [sp, #0]
	ldr r0, muldi3_6c
	mov r12, r0
	mov r2, r3
	and r2, r0
	lsr r3, r3, #16
	ldr r1, [sp, #8]
	mov r0, r1
	mov r4, r12
	and r0, r4
	lsr r1, r1, #16
	mov r5, r2
	mul r5, r0
	mov r4, r2
	mul r4, r1
	mov r2, r3
	mul r2, r0
	mul r3, r1
	lsr r0, r5, #16
	add r4, r4, r0
	add r4, r4, r2
	cmp r4, r2
	bcs muldi3_40
	mov r0, #128
	lsl r0, r0, #9
	add r3, r3, r0
muldi3_40:
	lsr r0, r4, #16
	add r7, r3, r0
	mov r1, r12
	and r4, r1
	lsl r0, r4, #16
	and r5, r1
	mov r6, r0
	orr r6, r5
	mov r1, r7
	mov r0, r6
	ldr r3, [sp, #0]
	ldr r4, [sp, #12]
	mov r2, r3
	mul r2, r4
	ldr r5, [sp, #4]
	ldr r4, [sp, #8]
	mov r3, r5
	mul r3, r4
	add r2, r2, r3
	add r1, r7, r2
	add sp, #16
	pop {r4-r7, pc} @ dp:return
muldi3_6c:
	.word 0x0000FFFF
	.size __muldi3, .-__muldi3
