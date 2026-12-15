/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License,
 * for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

	.section .text._start, "ax"
	.global _start
	.type _start, %function

/*
 * Stage 1 entry. Assumes EL2 or EL1 at entry. EL3 and EL0 are not handled.
 * That limit stays open until the first smoke run proves the entry EL
 * the QEMU loader and boot CPU actually arrive at.
 *
 * x0 is left untouched here. Later stages may pass a boot argument in x0.
 * Scratch registers x9 to x11 carry the EL check and the drop below.
 *
 * EL encoding in CurrentEL. EL1 reads 4. EL2 reads 8. EL3 reads 12.
 *
 * EL2 drop pattern mirrors the proven slopemu kern2 shape named in the
 * stage 1 brief. Set HCR_EL2.RW so eret enters EL1 in AArch64 state.
 * Set ELR_EL1 to the exact resume label below. No offset is added to it.
 * Set SPSR_EL1 to 0x3c5. Bits 3 to 0 hold 0101 for EL1h. Bits 9 to 6
 * hold 1111, which masks debug, SError, IRQ and FIQ at entry.
 * Stage 1 polls the UART and installs no vector table yet.
 */
_start:
	mrs x9, CurrentEL
	cmp x9, #8
	b.lt .Lentry_el1
	b.gt .Lhalt

	/* EL2 path only. Read, set RW, write back. Other HCR bits stay as
	 * the loader left them. */
	mrs x10, HCR_EL2
	mov x11, #1
	lsl x11, x11, #31
	orr x10, x10, x11
	msr HCR_EL2, x10

	ldr x10, =__stack_top
	msr SP_EL1, x10

	adr x10, .Lentry_el1
	msr ELR_EL1, x10

	mov x10, #0x3c5
	msr SPSR_EL1, x10

	eret

.Lentry_el1:
	/* Reached at EL1 either directly or through the eret above. */
	msr DAIFSet, #0xf

	ldr x9, =__stack_top
	mov sp, x9

	/* Clear BSS. link_t239.ld aligns __bss_start and __bss_end to 8. */
	ldr x9, =__bss_start
	ldr x10, =__bss_end
	mov x11, #0

.Lclear_bss:
	cmp x9, x10
	b.hs .Lcall_main
	str x11, [x9], #8
	b .Lclear_bss

.Lcall_main:
	bl main_t239

	/* main_t239 halts itself. If it ever returns, spin here too. */
.Lhalt:
	b .Lhalt
