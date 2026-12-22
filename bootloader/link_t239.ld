/*
 * Stage 1 AArch64 linker script for BOARD=tegra239.
 *
 * Load address comes from TEGRA239_IPL_LOAD_ADDR in
 * bdk/board/tegra239/memory_map_t239.h line 44, value 0x80200000.
 * The top Makefile passes that value with a linker defsym. This script
 * consumes the symbol. Keep the Makefile default and the header in step.
 *
 * All sections load flat at the IPL address. QEMU loads the raw bin there.
 * BSS symbols are aligned to 8 bytes at both ends, per payload rules.
 */

ENTRY(_start)

SECTIONS {
	PROVIDE(__ipl_start = TEGRA239_IPL_LOAD_ADDR);
	. = __ipl_start;

	.text : {
		*(.text._start)
		*(.text*)
	}

	.rodata : {
		*(.rodata*)
	}

	.data : {
		*(.data*)
	}

	. = ALIGN(8);
	__bss_start = .;
	.bss : {
		*(COMMON)
		*(.bss*)
	}
	. = ALIGN(8);
	__bss_end = .;

	/* Stack reservation above BSS. Invented FAKE stage 1 size, 64KiB.
	 * start_a64.S loads __stack_top into SP. The stack grows down
	 * from there into the reserved gap above __bss_end. */
	__stack_top = __bss_end + 0x10000;
}
