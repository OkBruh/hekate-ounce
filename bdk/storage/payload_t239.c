/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

/*
 * Stage 6 payload load for BOARD=tegra239. Reads the FAT16 file
 * named by the selected ini entry filepath value from FAKECARD,
 * through fat_t239.c, and copies its exact file bytes to the
 * payload window at DRAM base. The stage 3 raw FAKEPAYLD
 * partition load is removed and no fallback to it remains. The
 * copy length is the file size from the FAT directory entry. It
 * is bounded by the stage 3 cap PAYLOAD_T239_MAX_SIZE, 2MiB, the
 * DRAM top and the IPL load address.
 *
 * Checks print PAYLOAD FAIL with a stage name and return nonzero
 * without jumping. The stages are storage-null, missing-filepath,
 * range and empty. Empty means the file size is zero or the
 * first bytes of the file, up to one 512 byte sector, are all
 * zero. FAT read failures print FAT FAIL lines from fat_t239.c
 * and return nonzero here without a second line. Only a loaded,
 * nonempty payload prints PAYLOAD LOADED size=<n> and jumps
 * through payload_t239_jump in bootloader/start_a64.S. The jump
 * never returns, so there is no line after it from this file.
 * See payload_t239.h for the entry contract.
 */

#include <storage/payload_t239.h>
#include <storage/fat_t239.h>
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

int payload_t239_load_and_jump_from_filepath(sdhci_t239_storage_t *storage,
					     const char *filepath)
{
	u32 loaded = 0;
	u32 check_len;
	u32 i;
	int first_bytes_nonempty = 0;
	u8 *dest = (u8 *)(uptr)PAYLOAD_T239_ENTRY_ADDR;

	if (storage == NULL)
		return fail("storage-null");
	if (filepath == NULL || filepath[0] == '\0')
		return fail("missing-filepath");

	/*
	 * Window check before any read. The FAT reader enforces the
	 * cap against the file size and never writes past dest_max
	 * bytes. The cap window must also fit inside DRAM and end
	 * at or before the IPL load address, as in stage 3.
	 */
	if ((u64)PAYLOAD_T239_ENTRY_ADDR < (u64)TEGRA239_DRAM_BASE ||
	    (u64)PAYLOAD_T239_ENTRY_ADDR + (u64)PAYLOAD_T239_MAX_SIZE > (u64)TEGRA239_DRAM_END ||
	    (u64)PAYLOAD_T239_ENTRY_ADDR + (u64)PAYLOAD_T239_MAX_SIZE > (u64)TEGRA239_IPL_LOAD_ADDR)
		return fail("range");

	if (fat_t239_read_file_by_path(storage, filepath, dest,
				       PAYLOAD_T239_MAX_SIZE, &loaded) != 0)
		return -1;

	if (loaded == 0)
		return fail("empty");

	check_len = loaded > (u32)SDHCI_T239_BLOCKSIZE ? (u32)SDHCI_T239_BLOCKSIZE : loaded;
	for (i = 0; i < check_len; i++)
	{
		if (dest[i] != 0)
		{
			first_bytes_nonempty = 1;
			break;
		}
	}
	if (!first_bytes_nonempty)
		return fail("empty");

	uart_t239_send("PAYLOAD LOADED size=");
	print_dec64(loaded);
	uart_t239_putc('\n');

	payload_t239_jump(PAYLOAD_T239_ENTRY_ADDR, loaded);

	/* Unreachable. payload_t239_jump is noreturn and parks. */
	while (true)
	{
		__asm__ volatile ("wfe");
	}
	return -1;
}
