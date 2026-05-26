	.text
	.attribute	4, 16
	.attribute	5, "rv64i2p0_m2p0_a2p0_f2p0_d2p0_c2p0"
	.file	"a.c"
	.globl	main                            # -- Begin function main
	.p2align	1
	.type	main,@function
main:                                   # @main
# %bb.0:
	addi	sp, sp, -16
	sd	ra, 8(sp)                       # 8-byte Folded Spill
.LBB0_1:                                # Label of block must be emitted
	auipc	a0, %pcrel_hi(.Lstr)
	addi	a0, a0, %pcrel_lo(.LBB0_1)
	call	puts@plt
.LBB0_2:                                # Label of block must be emitted
	auipc	a0, %pcrel_hi(.Lstr.3)
	addi	a0, a0, %pcrel_lo(.LBB0_2)
	call	puts@plt
.LBB0_3:                                # Label of block must be emitted
	auipc	a0, %pcrel_hi(.L.str.2)
	addi	a0, a0, %pcrel_lo(.LBB0_3)
	call	printf@plt
	li	a0, 0
	ld	ra, 8(sp)                       # 8-byte Folded Reload
	addi	sp, sp, 16
	ret
.Lfunc_end0:
	.size	main, .Lfunc_end0-main
                                        # -- End function
	.type	.L.str.2,@object                # @.str.2
	.section	.rodata.str1.1,"aMS",@progbits,1
.L.str.2:
	.asciz	"RISC-V"
	.size	.L.str.2, 7

	.type	.Lstr,@object                   # @str
.Lstr:
	.asciz	"Hello World!"
	.size	.Lstr, 13

	.type	.Lstr.3,@object                 # @str.3
.Lstr.3:
	.asciz	"Hello RISC-V!"
	.size	.Lstr.3, 14

	.ident	"Ubuntu clang version 14.0.0-1ubuntu1.1"
	.section	".note.GNU-stack","",@progbits
	.addrsig
