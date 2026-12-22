/*
 * Nyx payload linker script for BOARD=tegra239.
 *
 * Nyx loads at the upstream NYX_LOAD_ADDR 0x81000000. Sections are
 * flat and contiguous so objcopy -O binary produces an image hekate
 * can copy straight to that address. BSS follows in DRAM and is
 * cleared by start_a64_nyx.S. A 1MiB stack sits above BSS; the heap
 * starts at 0x86000000 and LVGL's pool lives at NYX_LV_MEM_ADR.
 */

ENTRY(_start)

SECTIONS {
	PROVIDE(__ipl_start = 0x81000000);
	. = __ipl_start;

	.text : {
		*(.text._start)
		KEEP(*(._ipl_version))
		*(.text*)
	}

	.rodata : {
		*(.rodata*)
	}

	. = ALIGN(16);
	.data : {
		*(.data*)
	}

	. = ALIGN(16);
	__bss_start = .;
	.bss : {
		*(COMMON)
		*(.bss*)
	}
	. = ALIGN(16);
	__bss_end = .;

	__stack_top = __bss_end + 0x100000;
}
