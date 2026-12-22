/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * AArch64 entry for the Nyx payload on BOARD=tegra239.
 *
 * hekate jumps here at EL1 with the MMU off. Core 0 is already the only
 * running CPU, so this only sets up a stack above Nyx BSS, enables
 * FP/SIMD in CPACR_EL1, clears SCTLR_EL1.A, clears BSS and calls Nyx's
 * own ipl_main(). With the MMU off QEMU treats memory as Device and
 * requires natural alignment regardless of SCTLR_EL1.A, so the Nyx
 * compile uses -mstrict-align to keep GCC from merging struct fields
 * into unaligned 64-bit stores.
 */

	.section .text._start, "ax"
	.global _start
	.type _start, %function

_start:
	ldr x9, =__stack_top
	mov sp, x9

	mov x9, #(3 << 20)
	msr CPACR_EL1, x9

	mrs x9, sctlr_el1
	bic x9, x9, #2
	msr sctlr_el1, x9
	isb

	ldr x9, =__bss_start
	ldr x10, =__bss_end
	mov x11, #0
.Lbss_clear:
	cmp x9, x10
	b.hs .Lbss_done
	str x11, [x9], #8
	b .Lbss_clear
.Lbss_done:
	bl ipl_main
.Lhalt:
	wfe
	b .Lhalt
