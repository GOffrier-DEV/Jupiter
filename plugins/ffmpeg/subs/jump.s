# setjmp and longjmp: the registers a function must keep, except the vector registers, which the code that jumps never uses (libs.sh: -mno-altivec)
	.abiversion 2
	.section .text.jx_jump_set,"ax",@progbits
	.globl jx_jump_set
	.p2align 2
	.type jx_jump_set,@function
jx_jump_set:
	mflr 0
	std 0, 0(3)
	mfcr 0
	stw 0, 8(3)
	std 1, 16(3)
	std 2, 24(3)
	std 14, 32(3)
	std 15, 40(3)
	std 16, 48(3)
	std 17, 56(3)
	std 18, 64(3)
	std 19, 72(3)
	std 20, 80(3)
	std 21, 88(3)
	std 22, 96(3)
	std 23, 104(3)
	std 24, 112(3)
	std 25, 120(3)
	std 26, 128(3)
	std 27, 136(3)
	std 28, 144(3)
	std 29, 152(3)
	std 30, 160(3)
	std 31, 168(3)
	stfd 14, 176(3)
	stfd 15, 184(3)
	stfd 16, 192(3)
	stfd 17, 200(3)
	stfd 18, 208(3)
	stfd 19, 216(3)
	stfd 20, 224(3)
	stfd 21, 232(3)
	stfd 22, 240(3)
	stfd 23, 248(3)
	stfd 24, 256(3)
	stfd 25, 264(3)
	stfd 26, 272(3)
	stfd 27, 280(3)
	stfd 28, 288(3)
	stfd 29, 296(3)
	stfd 30, 304(3)
	stfd 31, 312(3)
	li 3, 0
	blr
	.size jx_jump_set, .-jx_jump_set
	.section .text.jx_jump,"ax",@progbits
	.globl jx_jump
	.p2align 2
	.type jx_jump,@function
jx_jump:
	ld 0, 0(3)
	mtlr 0
	lwz 0, 8(3)
	mtcrf 255, 0
	ld 1, 16(3)
	ld 2, 24(3)
	ld 14, 32(3)
	ld 15, 40(3)
	ld 16, 48(3)
	ld 17, 56(3)
	ld 18, 64(3)
	ld 19, 72(3)
	ld 20, 80(3)
	ld 21, 88(3)
	ld 22, 96(3)
	ld 23, 104(3)
	ld 24, 112(3)
	ld 25, 120(3)
	ld 26, 128(3)
	ld 27, 136(3)
	ld 28, 144(3)
	ld 29, 152(3)
	ld 30, 160(3)
	ld 31, 168(3)
	lfd 14, 176(3)
	lfd 15, 184(3)
	lfd 16, 192(3)
	lfd 17, 200(3)
	lfd 18, 208(3)
	lfd 19, 216(3)
	lfd 20, 224(3)
	lfd 21, 232(3)
	lfd 22, 240(3)
	lfd 23, 248(3)
	lfd 24, 256(3)
	lfd 25, 264(3)
	lfd 26, 272(3)
	lfd 27, 280(3)
	lfd 28, 288(3)
	lfd 29, 296(3)
	lfd 30, 304(3)
	lfd 31, 312(3)
	mr 3, 4
	cmpwi 3, 0
	bnelr
	li 3, 1
	blr
	.size jx_jump, .-jx_jump
