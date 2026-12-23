/* File generated automatically from work/build/d3d12.spec; do not edit! */
/* This file can be copied, modified and distributed without restriction. */


	.section ".init","ax"
	jmp 1f
__wine_spec_pe_header:
	.skip 69632
1:

	.data
	.balign 8
	.globl __wine_spec_nt_header
__wine_spec_nt_header:
.L__wine_spec_rva_base:
	.long 0x4550
	.short 0x8664
	.short 0
	.long 4229226150
	.long 0
	.long 0
	.short 240
	.short 0x2022
	.short 0x020b
	.byte 7
	.byte 10
	.long 0
	.long 0
	.long 0
	.globl DllMain
	.quad __wine_spec_dll_entry
	.quad __wine_spec_pe_header
	.long 4096
	.long 4096
	.short 1,0
	.short 0,0
	.short 4,0
	.long 0
	.long _end - .L__wine_spec_rva_base
	.long 4096
	.long 0
	.short 0x0003
	.short 0x0160
	.quad 1048576,4096
	.quad 1048576,4096
	.long 0
	.long 16
	.long .L__wine_spec_exports - .L__wine_spec_rva_base
	.long .L__wine_spec_exports_end - .L__wine_spec_exports
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0
	.long 0,0

/* export table */

	.section .data
	.balign 4
.L__wine_spec_exports:
	.long 0
	.long 4229226150
	.long 0
	.long .L__wine_spec_exp_names - .L__wine_spec_rva_base
	.long 1
	.long 1
	.long 1
	.long .L__wine_spec_exports_funcs  - .L__wine_spec_rva_base
	.long .L__wine_spec_exp_name_ptrs - .L__wine_spec_rva_base
	.long .L__wine_spec_exp_ordinals - .L__wine_spec_rva_base

.L__wine_spec_exports_funcs:
	.quad D3D12CreateDevice

.L__wine_spec_exp_name_ptrs:
	.long .L__wine_spec_exp_names + 10 - .L__wine_spec_rva_base

.L__wine_spec_exp_ordinals:
	.short 0
	.short 0
	.long 0xdeb90002
	.long 0

.L__wine_spec_exp_names:
	.string "d3d12.dll"
	.string "D3D12CreateDevice"
	.balign 8
.L__wine_spec_exports_end:
.L__wine_spec_relay_descr:
	.quad 0xdeb90002
	.quad 0
	.quad 0
	.quad __wine_spec_relay_entry_points
	.quad .L__wine_spec_relay_entry_point_offsets
	.quad .L__wine_spec_relay_args_string
	.section .rodata
	.balign 4
.L__wine_spec_relay_entry_point_offsets:
	.long __wine_spec_relay_entry_point_1-__wine_spec_relay_entry_points
.L__wine_spec_relay_args_string:
	.string "iiiiI"
	.text
__wine_spec_relay_entry_points:
	nop
	.balign 4
	.long 0x90909090,0x90909090
__wine_spec_relay_entry_point_1:
	movq %r9,32(%rsp)
	movq %r8,24(%rsp)
	movq %rdx,16(%rsp)
	movq %rcx,8(%rsp)
	movl $0,%edx
	leaq .L__wine_spec_relay_descr(%rip),%rcx
	callq *8(%rcx)
	ret
	.section .note.GNU-stack,"",@progbits
