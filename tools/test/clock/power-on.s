@ The kit's clock's test (../clock.mjs): a made-up program's power-on, with nothing from any game in it, that keeps the
@ console busy across its first frames' ends as a game's power-on does: the cartridge's wait states and prefetch set,
@ the sound's FIFO fed by DMA 1 at timer 0's rate, a long DMA fill of video memory, a loop of multiplies and stores
@ to the slow work memory, each of the BIOS's four kinds of CpuSet and four of its divisions, each a different
@ number of the quotient's bits, one with nothing to find and one of a negative number, the division with its numbers
@ the other way round, three square roots, two arc tangents and eight of a point's angle, two on an axis and one in each
@ of the six ways the BIOS picks, each for as long as the emulator stalls for its numbers, its run-length unpacking into
@ the slow work memory and into video memory, which the emulator does at once, its LZ77 unpacking into the slow work
@ memory, into the fast and into video memory, from the cartridge, where the test says the data is, its CpuFastSet copying
@ and filling words that aren't a multiple of eight, and none at all either way, then a loop that waits for nothing, long
@ enough for the test to leave a frame of it untimed. After it come the interrupts: a handler of the program's own,
@ which the BIOS reaches through ARM instructions the test puts in the cartridge (../clock.mjs), as a dispatcher; the
@ V-blank's interrupt taken out of the BIOS's VBlankIntrWait; repeating H-blank DMA 0 and V-blank DMA 2 started;
@ timer 1's every 4,096 cycles, taken in the middle of a loop of multiplies and stores, out of another VBlankIntrWait
@ and out of an IntrWait for it; and both, with every line's H-blank's and line 100's, for as long as the last loop goes on.
	.text
	.code 16
	.thumb_func
	.type main, function
main:
	ldr r0, .Lwaitcnt
	ldr r1, .Lwaitcnt_value
	strh r1, [r0]
	ldr r0, .Lsoundcnt_x
	mov r1, #128
	strh r1, [r0]
	ldr r0, .Lsoundcnt_h
	ldr r1, .Lsoundcnt_h_value
	strh r1, [r0]
	ldr r0, .Ldma1
	ldr r1, .Lsamples
	str r1, [r0]
	ldr r1, .Lfifo_a
	str r1, [r0, #4]
	ldr r1, .Ldma1_control
	str r1, [r0, #8]
	ldr r0, .Ltimer0
	ldr r1, .Ltimer0_value
	str r1, [r0]
	ldr r0, .Ldma3
	ldr r1, .Lfilled
	str r1, [r0]
	ldr r1, .Lvram
	str r1, [r0, #4]
	ldr r1, .Ldma3_control
	str r1, [r0, #8]
	ldr r2, .Lsquares
	mov r3, #0
	ldr r4, .Lcount
.Lsquare:
	mov r0, r3
	mul r0, r3
	strh r0, [r2]
	add r2, #2
	add r3, #1
	cmp r3, r4
	blt .Lsquare
	ldr r0, .Lfilled
	ldr r1, .Lwords
	ldr r2, .Lfill_words
	swi 11
	ldr r0, .Lfilled
	ldr r1, .Lhalfwords
	ldr r2, .Lfill_halfwords
	swi 11
	ldr r0, .Lwords
	ldr r1, .Lwords_copy
	ldr r2, .Lcopy_words
	swi 11
	ldr r0, .Lwords_copy
	ldr r1, .Lhalfwords_copy
	ldr r2, .Lcopy_halfwords
	swi 11
	ldr r0, .Lnumerator
	mov r1, #7
	swi 6
	ldr r0, .Lnegative
	mov r1, #3
	swi 6
	mov r0, #5
	ldr r1, .Lnumerator
	swi 6
	ldr r0, .Lnumerator
	mov r1, #1
	swi 6
	ldr r0, .Lnumerator
	mov r1, #7
	swi 7
	mov r0, #0
	swi 8
	ldr r0, .Lnumerator
	swi 8
	ldr r0, .Lroot_big
	swi 8
	ldr r0, .Larctan_in
	swi 9
	ldr r0, .Larctan_negative
	swi 9
	mov r0, #0
	mov r1, #5
	swi 10
	mov r0, #100
	mov r1, #0
	swi 10
	mov r0, #100
	mov r1, #50
	swi 10
	mov r0, #50
	mov r1, #100
	swi 10
	mov r0, #100
	neg r0, r0
	mov r1, #50
	swi 10
	mov r0, #50
	neg r0, r0
	mov r1, #100
	neg r1, r1
	swi 10
	mov r0, #100
	neg r0, r0
	mov r1, #50
	neg r1, r1
	swi 10
	mov r0, #100
	mov r1, #50
	neg r1, r1
	swi 10
	ldr r0, .Lpacked_at
	ldr r1, .Lpacked_0
	str r1, [r0]
	ldr r1, .Lpacked_1
	str r1, [r0, #4]
	ldr r1, .Lpacked_2
	str r1, [r0, #8]
	ldr r1, .Lunpacked
	swi 20
	ldr r0, .Lpacked_at
	ldr r1, .Lunpacked_vram
	swi 21
	ldr r0, .Llz_at
	ldr r1, .Lunpacked
	swi 17
	ldr r0, .Llz_at
	ldr r1, .Lunpacked_fast
	swi 17
	ldr r0, .Llz_at
	ldr r1, .Lunpacked_vram
	swi 18
	ldr r0, .Lwords
	ldr r1, .Lunpacked_vram
	mov r2, #43
	swi 12
	ldr r0, .Llz_at
	ldr r1, .Lunpacked
	ldr r2, .Lfast_fill
	swi 12
	mov r2, #0
	swi 12
	mov r2, #1
	lsl r2, r2, #24
	swi 12
	ldr r0, .Lidle
.Lwait:
	sub r0, #1
	bne .Lwait
	ldr r0, .Lhandler_at
	ldr r1, .Lhandler
	str r1, [r0]
	ldr r0, .Ldispstat
	mov r1, #8
	strh r1, [r0]
	ldr r0, .Lie
	mov r1, #17
	strh r1, [r0]
	ldr r0, .Lime
	mov r1, #1
	strh r1, [r0]
	swi 5
	ldr r0, .Ldma0
	ldr r1, .Lsamples
	str r1, [r0]
	ldr r1, .Lbg0hofs
	str r1, [r0, #4]
	ldr r1, .Ldma0_control
	str r1, [r0, #8]
	ldr r0, .Ldma2
	ldr r1, .Lfilled
	str r1, [r0]
	ldr r1, .Ldma2_dest
	str r1, [r0, #4]
	ldr r1, .Ldma2_control
	str r1, [r0, #8]
	ldr r0, .Ltimer1
	ldr r1, .Ltimer1_value
	str r1, [r0]
	ldr r2, .Lsquares
	mov r3, #0
	ldr r4, .Lcount
.Lsquare_again:
	mov r0, r3
	mul r0, r3
	strh r0, [r2]
	add r2, #2
	add r3, #1
	cmp r3, r4
	blt .Lsquare_again
	swi 5
	mov r0, #1
	mov r1, #16
	swi 4
	ldr r0, .Ldispstat
	ldr r1, .Ldispstat_all
	strh r1, [r0]
	ldr r0, .Lie
	mov r1, #23
	strh r1, [r0]
.Lend:
	b .Lend
	.thumb_func
	.type interrupt, function
interrupt:
	ldr r0, .Lif
	ldrh r1, [r0]
	strh r1, [r0]
	ldr r0, .Lcheck
	ldrh r2, [r0]
	orr r2, r1
	strh r2, [r0]
	bx lr
	.align 2
.Lidle: .word 120000
.Lnumerator: .word 0x00123456
.Lnegative: .word 0xFFFFFC18
.Lroot_big: .word 0xFFFFFFFF
.Larctan_in: .word 0x00002000
.Larctan_negative: .word 0xFFFFD000
.Lhandler_at: .word 0x03007FFC
.Lhandler: .word 0x080000CC
.Ldispstat: .word 0x04000004
.Ldispstat_all: .word 0x6438
.Lie: .word 0x04000200
.Lime: .word 0x04000208
.Ltimer1: .word 0x04000104
.Ltimer1_value: .word 0x00C0F000
.Lif: .word 0x04000202
.Lcheck: .word 0x03007FF8
.Lwaitcnt: .word 0x04000204
.Lwaitcnt_value: .word 0x4014
.Lsoundcnt_x: .word 0x04000084
.Lsoundcnt_h: .word 0x04000082
.Lsoundcnt_h_value: .word 0x0B04
.Ldma1: .word 0x040000BC
.Lsamples: .word 0x02000000
.Lfifo_a: .word 0x040000A0
.Ldma1_control: .word 0xB6000004
.Ltimer0: .word 0x04000100
.Ltimer0_value: .word 0x0080FF00
.Ldma3: .word 0x040000D4
.Lfilled: .word 0x03000000
.Lvram: .word 0x06000000
.Ldma3_control: .word 0x85006000
.Lsquares: .word 0x02020000
.Lcount: .word 3000
.Lwords: .word 0x02010000
.Lfill_words: .word 0x05006000
.Lhalfwords: .word 0x02030000
.Lfill_halfwords: .word 0x01006000
.Lwords_copy: .word 0x02028000
.Lcopy_words: .word 0x04002000
.Lfast_fill: .word 0x01000048
.Lhalfwords_copy: .word 0x02038000
.Lcopy_halfwords: .word 0x00002000
.Ldma0: .word 0x040000B0
.Lbg0hofs: .word 0x04000010
.Ldma0_control: .word 0xA2600002
.Ldma2: .word 0x040000C8
.Ldma2_dest: .word 0x02030000
.Ldma2_control: .word 0x97600010
.Lunpacked: .word 0x02018000
.Lunpacked_vram: .word 0x06014000
.Lunpacked_fast: .word 0x03004000
@ eight bytes packed by runs, put in the fast work memory: five of 0xAA, then 0x11, 0x22 and 0x33 as they are
.Lpacked_at: .word 0x03001000
.Lpacked_0: .word 0x00000830
.Lpacked_1: .word 0x1102AA82
.Lpacked_2: .word 0x00003322
.Llz_at: .word 0
.Llz: .word 0x00001810
	.word 0x70424130
	.word 0x43002001
	.word 0x80464544
	.word 0x00000300
