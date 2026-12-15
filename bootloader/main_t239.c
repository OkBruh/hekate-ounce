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

/*
 * Stage 1 main for BOARD=tegra239, with the stage 2 storage probe,
 * the stage 4 UART text menu, and the stage 6 FAT payload launch
 * added after the banner. Trimmed descendant of ipl_main() in
 * bootloader/main.c. The sequence keeps the upstream shape in short
 * form. Hardware init, heap init, one banner print, storage probe,
 * menu parse and payload launch when the probe passes and the GPT
 * is good, then halt.
 *
 * Display, battery, LP0, Minerva and Nyx steps from ipl_main do
 * not run. Their objects stay out of the build. The stage 4 menu
 * is a UART text menu with no display. This file includes only
 * headers retained stage 1 code needs. It does not include bdk.h,
 * which pulls in the upstream T210 header set.
 */

#include <utils/types.h>
#include <soc/hw_init_t239.h>
#include <soc/sdhci_t239.h>
#include <storage/gpt_t239.h>
#include <storage/menu_t239.h>

/*
 * Minimal stage 1 heap. Static arena in BSS, bump allocation only.
 * No free path exists yet because no retained caller can free.
 *
 * Invented FAKE stage 1 size, 64KiB. Upstream heap.c stays out of this
 * stage because heap_monitor() there calls gfx_printf(). A later stage
 * can link heap.c once a gfx or UART print path replaces that call.
 */
#define T239_HEAP_ARENA_SIZE 0x10000U

static __attribute__((aligned(8))) u8 t239_heap_arena[T239_HEAP_ARENA_SIZE];
static uptr t239_heap_offset;

static void *t239_heap_init(void)
{
	t239_heap_offset = 0;
	return t239_heap_arena;
}

static void *t239_bump_alloc(u32 size)
{
	uptr offset = ALIGN(t239_heap_offset, 8);

	if (offset + size > T239_HEAP_ARENA_SIZE)
		return NULL;

	t239_heap_offset = offset + size;
	return t239_heap_arena + offset;
}

void main_t239(void)
{
	void *probe = NULL;

	/* Stub calls inside hw_init_t239 cover sdram, minerva, bpmp and
	 * display. UART init runs there too, with its divisor stubbed. */
	hw_init_t239();

	(void)t239_heap_init();
	probe = t239_bump_alloc(16);
	(void)probe;

	/*
	 * Upstream banner string. bootloader/main.c line 1449 sends
	 * "hekate: Hello!\n" with length 15 under DEBUG_UART_PORT.
	 * Expected stage 1 serial output is exactly that string.
	 * One LF byte. No CR added. No version text in stage 1.
	 */
	uart_t239_send("hekate: Hello!\n");

	/*
	 * Stage 2 storage probe. Init SDMMC4 through the polled PIO
	 * backend, read the GPT head and print the used partitions.
	 * Stage 4 runs next, only after the GPT check passes. Stage 5
	 * reads hekate_ipl.ini from the FAKECARD FAT16 volume, the
	 * menu parses it, prints MENU lines, picks the autoboot
	 * entry, and stage 6 launches the FAT16 file named by that
	 * entry filepath through the stage 3 jump. Any failure prints
	 * its stage name here, in gpt_t239.c, in fat_t239.c, in
	 * menu_t239.c or in payload_t239.c and still falls into the
	 * halt loop below without jumping.
	 */
	{
		static sdhci_t239_storage_t storage;

		if (sdhci_t239_storage_init_mmc(&storage) != 0)
		{
			uart_t239_send("SDHCI FAIL init\n");
		}
		else
		{
			uart_t239_send("SDHCI OK\n");
			if (gpt_t239_print(&storage) == 0)
				(void)menu_t239_parse_and_launch(&storage);
		}
	}

	/*
	 * Halt loop. Stage 1 has no power driver and no wake source.
	 * wfe parks the boot CPU until the QEMU timeout ends the run.
	 */
	while (true)
	{
		__asm__ volatile ("wfe");
	}
}
