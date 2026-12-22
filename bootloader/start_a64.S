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
 * Stage 1 entry. The QEMU machine loader sets the PC to the ELF entry
 * point on every CPU, and cpu_reset leaves each CPU at EL3h. The first
 * smoke run proved that entry EL with a cpu_reset log. Non-primary
 * cores park below before any EL drop, so only core 0 runs the payload.
 *
 * x0 is left untouched here. Later stages may pass a boot argument in x0.
 * Scratch registers x9 to x11 carry the park check, the EL check and
 * the drops below.
 *
 * EL encoding in CurrentEL. EL1 reads 4. EL2 reads 8. EL3 reads 12.
 *
 * EL3 drops directly to EL1, skipping EL2. This mirrors the proven
 * slopemu kern2 shape. SCR_EL3 is written as 0x401, RW and NS set,
 * so the EL below EL3 runs in AArch64 state. HCR_EL2 is written from
 * EL3 with RW set and every other bit clear, so EL1 runs in AArch64
 * state. SPSR_EL3 is 0x3c5. Bits 3 to 0 hold 0101 for EL1h. Bits 9 to 6
 * hold 1111, which masks debug, SError, IRQ and FIQ at entry.
 * ELR_EL3 holds the exact EL1 entry label below. No offset is added.
 *
 * EL2 entry uses the same drop shape one level down. An eret at EL2
 * returns through SPSR_EL2 and ELR_EL2, not the EL1 pair. The first
 * smoke log proved that point. It showed EL3 returning to EL2, then
 * EL2 returning to EL0 at PC 0, because the EL2 block had written
 * SPSR_EL1 and ELR_EL1. The EL2 block now writes SPSR_EL2 and
 * ELR_EL2, sets SP_EL1, and sets HCR_EL2.RW by read, modify, write.
 * Stage 1 polls the UART and installs no vector table yet.
 *
 * Stage 3 adds one EL3 vector table. The EL3 entry path below
 * installs VBAR_EL3 before the drop to EL1. Every vector slot
 * branches to the payload entry handler at the end of this file.
 * No code reaches those slots except payload_t239_jump, which is
 * stage 3 loader code running at EL1. It issues SMC, the exception
 * is taken to EL3, and the handler zeroes x0 to x30, masks DAIF
 * and branches to the stage 3 payload entry address. Stepping up
 * an EL that way by SMC is the stage 3 QEMU harness contract. It
 * is invented for this machine and does not describe upstream
 * Hekate payload launch. The EL3 vector install assumes the proven
 * harness entry at EL3. The EL2 and EL1 entry paths above set no
 * VBAR_EL3, and the QEMU harness for this machine enters at EL3.
 */
_start:
	/* Park non-primary cores first, at whichever EL entry arrived.
	 * arm_load_kernel sets the PC on every CPU for a non-Linux ELF
	 * image. Only a core with Aff2:Aff1:Aff0 all zero runs on. The
	 * full 0xffffff mask admits only core 0 at 12 cores, where Aff0
	 * alone wraps modulo cluster size 8 and would also admit core 8. */
	mrs x9, MPIDR_EL1
	and x9, x9, #0xffffff
	cbnz x9, .Lpark

	mrs x9, CurrentEL
	cmp x9, #8
	b.lt .Lentry_el1
	b.eq .Lentry_el2
	cmp x9, #12
	b.eq .Lentry_el3
	b .Lhalt

.Lentry_el3:
	/* EL3 path only. This is the entry the QEMU harness actually
	 * reaches. Full writes follow the proven kern2 shape. SCR_EL3
	 * 0x401 sets RW and NS. HCR_EL2 written from EL3 sets RW with
	 * every other bit clear. Then eret skips EL2 and lands at EL1h.
	 * No stack is used on this path, so the reset SP of zero is
	 * never dereferenced here. The EL1 entry sets SP_EL1 itself
	 * before any stack use. */
	msr DAIFSet, #0xf

	/* Stage 3. Install the EL3 vector table the payload jump
	 * uses. The address comes from adr in this section, so no
	 * stack is used on this path, same as the drops below. */
	adr x10, .Lel3_vectors
	msr VBAR_EL3, x10

	mov x10, #0x401
	msr SCR_EL3, x10

	mov x10, #1
	lsl x10, x10, #31
	msr HCR_EL2, x10

	adr x10, .Lentry_el1
	msr ELR_EL3, x10

	mov x10, #0x3c5
	msr SPSR_EL3, x10

	eret

.Lentry_el2:
	/* EL2 path only. Read HCR_EL2, set RW, write back. Other HCR
	 * bits stay as the loader left them. An eret at EL2 returns
	 * through SPSR_EL2 and ELR_EL2, so those are the registers
	 * written here, both holding the EL1h target below. */
	mrs x10, HCR_EL2
	mov x11, #1
	lsl x11, x11, #31
	/* Allow Ozone pointer authentication at EL1 and EL0. */
	movk x11, #0x300, lsl #32
	orr x10, x10, x11
	msr HCR_EL2, x10

	ldr x10, =__stack_top
	msr SP_EL1, x10

	adr x10, .Lentry_el1
	msr ELR_EL2, x10

	mov x10, #0x3c5
	msr SPSR_EL2, x10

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
	b .Lpark

/*
 * Stage 3 payload jump. Called from EL1 loader code with the
 * payload entry address in x0 and the loaded size in x1.
 * Cleans the data cache to the point of coherency and invalidates
 * the instruction cache for each 64 byte line of the loaded range,
 * then barriers and masks DAIF. The SMC is taken to EL3 at the
 * vector installed above. The handler there zeroes x0 to x30 and
 * branches to the payload, so the payload never sees the loader
 * register values below. If this function ever returns here, it
 * parks. This function never returns to its caller.
 */
	.global payload_t239_jump
	.type payload_t239_jump, %function
payload_t239_jump:
	mov x9, x0
	add x10, x0, x1

.Lpayload_cache_loop:
	cmp x9, x10
	b.hs .Lpayload_jump_smc
	dc cvac, x9
	ic ivau, x9
	add x9, x9, #64
	b .Lpayload_cache_loop

.Lpayload_jump_smc:
	dsb sy
	msr daifset, #0xf
	smc #0

.Lpayload_jump_park:
	wfe
	b .Lpayload_jump_park

.Lpark:
	wfe
	b .Lpark

	/* main_t239 halts itself. If it ever returns, spin here too. */
.Lhalt:
	b .Lhalt

/*
 * Stage 3 EL3 vector table and payload entry handler. The table
 * needs 0x800 byte alignment and 16 slots of 0x80 bytes. Every
 * slot reaches the handler. DAIF is masked on entry to the jump,
 * so only the synchronous SMC slot is expected to run. The handler
 * zeroes x0 to x30, masks DAIF again at EL3 and branches to the
 * payload entry address the linker defines as
 * payload_t239_entry_abs. The Makefile sets that symbol to
 * 0x80000000, the TEGRA239_PAYLOAD_LOAD_ADDR value in
 * memory_map_t239.h. No stack is touched here. The payload stack
 * pointer is whatever EL3 entry left, and a payload that needs a
 * stack installs its own. The stage 3 dummy payload uses none.
 */
	.balign 0x800
.Lel3_vectors:
	.rept 16
	b .Lel3_payload_entry
	.balign 0x80
	.endr

.Lel3_payload_entry:
	msr daifset, #0xf
	mov x0, #0
	mov x1, #0
	mov x2, #0
	mov x3, #0
	mov x4, #0
	mov x5, #0
	mov x6, #0
	mov x7, #0
	mov x8, #0
	mov x9, #0
	mov x10, #0
	mov x11, #0
	mov x12, #0
	mov x13, #0
	mov x14, #0
	mov x15, #0
	mov x16, #0
	mov x17, #0
	mov x18, #0
	mov x19, #0
	mov x20, #0
	mov x21, #0
	mov x22, #0
	mov x23, #0
	mov x24, #0
	mov x25, #0
	mov x26, #0
	mov x27, #0
	mov x28, #0
	mov x29, #0
	mov x30, #0
	isb
	b payload_t239_entry_abs
