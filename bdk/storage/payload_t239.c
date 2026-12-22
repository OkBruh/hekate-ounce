/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

/*
 * Stage 3 payload load for BOARD=tegra239. Reads GPT entry index 5,
 * FAKEPAYLD in the stage 2 fake image, through the stage 2 GPT and
 * SDHCI code, and copies its first bytes to the payload window at
 * DRAM base. The copy length is the smaller of the partition size
 * and the stage 3 cap PAYLOAD_T239_MAX_SIZE. A partition has no
 * payload size field, so the partition size is the loaded size.
 * The load is bounded in both directions. It never reads past the
 * partition end and never writes past the cap, the DRAM top or the
 * IPL load address.
 *
 * Checks print PAYLOAD FAIL with a stage name and return nonzero
 * without jumping. The stages in order are storage-null, partition,
 * range, read and empty. Empty means the first loaded sector is all
 * zero bytes. A valid AArch64 payload cannot start with a zero
 * sector, and a zeroed FAKEPAYLD is the stage 3 negative smoke.
 * Only a loaded, nonempty payload prints PAYLOAD LOADED size=<n>
 * and jumps through payload_t239_jump in bootloader/start_a64.S.
 * See payload_t239.h for the entry contract.
 */

#include <storage/payload_t239.h>
#include <storage/gpt_t239.h>
#include <soc/hw_init_t239.h>

static void print_dec64(u64 value)
{
	char digits[20];
	u32 count = 0;

	if (value == 0)
	{
		uart_t239_putc('0');
		return;
	}
	while (value != 0)
	{
		digits[count] = (char)('0' + (value % 10U));
		count++;
		value /= 10U;
	}
	while (count != 0)
	{
		count--;
		uart_t239_putc(digits[count]);
	}
}

static int fail(const char *stage)
{
	uart_t239_send("PAYLOAD FAIL ");
	uart_t239_send(stage);
	uart_t239_putc('\n');
	return -1;
}

int payload_t239_load_and_jump(sdhci_t239_storage_t *storage)
{
	u64 first_lba = 0;
	u64 last_lba = 0;
	u64 partition_bytes;
	u64 loaded;
	u32 loaded_sectors;
	u8 *dest = (u8 *)(uptr)PAYLOAD_T239_ENTRY_ADDR;
	u32 i;
	int first_sector_nonempty = 0;

	if (storage == NULL)
		return fail("storage-null");

	if (gpt_t239_get_partition(storage, PAYLOAD_T239_PARTITION_INDEX, &first_lba, &last_lba) != 0)
		return fail("partition");

	/*
	 * Range checks before any read. The SDHCI read API takes a
	 * u32 sector, so the whole partition must fit that type.
	 * The payload window must fit inside DRAM. With the stage 3
	 * cap the window ends at TEGRA239_IPL_LOAD_ADDR, which the
	 * DRAM check and the cap together already bound.
	 */
	if (first_lba == 0 || last_lba < first_lba || last_lba > 0xFFFFFFFFULL)
		return fail("range");

	partition_bytes = (last_lba - first_lba + 1ULL) * (u64)SDHCI_T239_BLOCKSIZE;
	loaded = partition_bytes > (u64)PAYLOAD_T239_MAX_SIZE ? (u64)PAYLOAD_T239_MAX_SIZE : partition_bytes;
	if (loaded == 0)
		return fail("range");
	if ((u64)PAYLOAD_T239_ENTRY_ADDR < (u64)TEGRA239_DRAM_BASE ||
	    (u64)PAYLOAD_T239_ENTRY_ADDR + loaded > (u64)TEGRA239_DRAM_END)
		return fail("range");

	/* Both sizes are whole sectors. The partition size is a
	 * sector multiple by construction and the cap is one too. */
	loaded_sectors = (u32)(loaded / SDHCI_T239_BLOCKSIZE);

	if (sdhci_t239_storage_read(storage, (u32)first_lba, loaded_sectors, dest) != 0)
		return fail("read");

	for (i = 0; i < SDHCI_T239_BLOCKSIZE; i++)
	{
		if (dest[i] != 0)
		{
			first_sector_nonempty = 1;
			break;
		}
	}
	if (!first_sector_nonempty)
		return fail("empty");

	uart_t239_send("PAYLOAD LOADED size=");
	print_dec64(loaded);
	uart_t239_putc('\n');

	payload_t239_jump(PAYLOAD_T239_ENTRY_ADDR, (u32)loaded);

	/* Unreachable. payload_t239_jump is noreturn and parks. */
	while (true)
	{
		__asm__ volatile ("wfe");
	}
	return -1;
}
