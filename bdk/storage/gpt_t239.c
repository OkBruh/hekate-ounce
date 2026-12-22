/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

/*
 * Stage 2 GPT parse for BOARD=tegra239. This is the trimmed path
 * from upstream emmc_gpt_parse() in bdk/storage/emmc.c, with the
 * upstream mbr_gpt.h structs kept. Upstream emmc.c also links
 * sdmmc_storage, heap, list and fuse code. Stage 2 links none of
 * that. Buffers are static aligned BSS here.
 *
 * Checks, in order. Protective MBR signature 0x55aa at block 0
 * byte 510. GPT header signature EFI PART, header size in range
 * and my LBA equal to 1. Header CRC32 recomputed with the CRC
 * field fed as zero. Entry count and entry size in range. Entry
 * array read from the header entry LBA. Entries CRC32 over the
 * whole array. Each check prints GPT FAIL with a stage name on
 * failure. CRC32 is an own bitwise reflected IEEE implementation,
 * polynomial 0xEDB88320. Upstream crc32_calc() in util.c builds
 * its table with zalloc on first call, which stage 2 avoids.
 *
 * Used entry rule. Upstream emmc_gpt_parse() in emmc.c skips
 * only entries with lba_start below first_use_lba. This file
 * also skips entries whose type GUID is all zero. That GUID
 * check is ours, not upstream. The FAKE image has no entry
 * that the two rules treat differently. Its unused slots are
 * all zero, so lba_start is 0 there, and its 6 used entries
 * have nonzero GUIDs with lba_start at or past first_use_lba.
 */

#include <storage/gpt_t239.h>
#include <storage/mbr_gpt.h>
#include <soc/hw_init_t239.h>

#define GPT_BLOCKSIZE 512U
#define GPT_MAX_ENTRIES 128U
#define GPT_ENTRY_SIZE_EXPECT 128U
#define GPT_MIN_HEADER_SIZE 92U

static __attribute__((aligned(8))) u8 mbr_block[GPT_BLOCKSIZE];
static __attribute__((aligned(8))) gpt_t gpt_buf;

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

static void print_dec32(u32 value)
{
	print_dec64(value);
}

static int fail(const char *stage)
{
	uart_t239_send("GPT FAIL ");
	uart_t239_send(stage);
	uart_t239_putc('\n');
	return -1;
}

/* One bitwise CRC32 step, state kept before the final xor. */
static u32 crc32_step(u32 crc, u8 byte)
{
	u32 bit;

	crc ^= (u32)byte;
	for (bit = 0; bit < 8U; bit++)
	{
		if ((crc & 1U) != 0)
			crc = (crc >> 1) ^ 0xEDB88320U;
		else
			crc >>= 1;
	}
	return crc;
}

static u32 crc32_of(const u8 *buf, u32 len)
{
	u32 crc = 0xFFFFFFFFU;
	u32 i;

	for (i = 0; i < len; i++)
		crc = crc32_step(crc, buf[i]);
	return crc ^ 0xFFFFFFFFU;
}

static int entry_used(const gpt_entry_t *entry, const gpt_header_t *header)
{
	u32 i;
	int guid_zero = 1;

	for (i = 0; i < 16U; i++)
	{
		if (entry->type_guid[i] != 0)
			guid_zero = 0;
	}
	if (guid_zero)
		return 0;
	if (entry->lba_start < header->first_use_lba)
		return 0;
	return 1;
}

/*
 * Shared parse for the stage 2 print path and the stage 3 accessor.
 * Reads and checks the protective MBR, the GPT header and the entry
 * array into the static buffers above. Prints GPT FAIL with the
 * stage name on failure and returns nonzero. Prints nothing on
 * success.
 */
static int gpt_t239_parse(sdhci_t239_storage_t *storage)
{
	const u8 *header_bytes;
	u32 header_size;
	u32 entries_bytes;
	u32 i;

	if (storage == NULL)
		return fail("storage-null");

	/* Block 0, protective MBR signature at byte 510. */
	if (sdhci_t239_storage_read(storage, 0, 1, mbr_block) != 0)
		return fail("read-mbr");
	if (mbr_block[510] != 0x55U || mbr_block[511] != 0xaaU)
		return fail("mbr-sig");

	/* Block 1, GPT header, GPT_FIRST_LBA in upstream emmc.h. */
	if (sdhci_t239_storage_read(storage, 1, 1, &gpt_buf.header) != 0)
		return fail("read-header");

	header_bytes = (const u8 *)&gpt_buf.header;
	{
		static const char sig[8] = { 'E', 'F', 'I', ' ', 'P', 'A', 'R', 'T' };
		int sig_ok = 1;

		for (i = 0; i < 8U; i++)
		{
			if (header_bytes[i] != (u8)sig[i])
				sig_ok = 0;
		}
		if (!sig_ok)
			return fail("gpt-sig");
	}

	header_size = gpt_buf.header.size;
	if (header_size < GPT_MIN_HEADER_SIZE || header_size > GPT_BLOCKSIZE)
		return fail("header-size");
	if (gpt_buf.header.my_lba != 1ULL)
		return fail("header-mylba");

	/* Header CRC32 with the CRC field at offset 16 fed as zero. */
	{
		u32 crc = 0xFFFFFFFFU;

		for (i = 0; i < header_size; i++)
		{
			u8 byte = header_bytes[i];

			if (i >= 16U && i < 20U)
				byte = 0;
			crc = crc32_step(crc, byte);
		}
		if ((crc ^ 0xFFFFFFFFU) != gpt_buf.header.crc32)
			return fail("header-crc");
	}

	if (gpt_buf.header.num_part_ents == 0 || gpt_buf.header.num_part_ents > GPT_MAX_ENTRIES)
		return fail("entries-count");
	if (gpt_buf.header.part_ent_size != GPT_ENTRY_SIZE_EXPECT)
		return fail("entries-size");
	if (gpt_buf.header.part_ent_lba < 2ULL || gpt_buf.header.part_ent_lba > 0xFFFFFFFFULL)
		return fail("entries-range");

	entries_bytes = gpt_buf.header.num_part_ents * gpt_buf.header.part_ent_size;
	/* Scope limit. The read below moves whole 512 byte blocks
	 * only, so entries_bytes must fill whole blocks. */
	if ((entries_bytes % GPT_BLOCKSIZE) != 0)
		return fail("entries-range");

	if (sdhci_t239_storage_read(storage, (u32)gpt_buf.header.part_ent_lba,
				    entries_bytes / GPT_BLOCKSIZE, gpt_buf.entries) != 0)
		return fail("read-entries");

	if (crc32_of((const u8 *)gpt_buf.entries, entries_bytes) != gpt_buf.header.part_ents_crc32)
		return fail("entries-crc");

	return 0;
}

int gpt_t239_get_partition(sdhci_t239_storage_t *storage, u32 index, u64 *first_lba, u64 *last_lba)
{
	const gpt_entry_t *entry;

	if (first_lba == NULL || last_lba == NULL)
		return fail("partition-null");
	if (gpt_t239_parse(storage) != 0)
		return -1;
	if (index >= gpt_buf.header.num_part_ents)
		return fail("partition-index");

	entry = &gpt_buf.entries[index];
	if (!entry_used(entry, &gpt_buf.header))
		return fail("partition-unused");

	*first_lba = entry->lba_start;
	*last_lba = entry->lba_end;
	return 0;
}

int gpt_t239_print(sdhci_t239_storage_t *storage)
{
	u32 i;
	u32 used = 0;

	if (gpt_t239_parse(storage) != 0)
		return -1;

	for (i = 0; i < gpt_buf.header.num_part_ents; i++)
	{
		if (entry_used(&gpt_buf.entries[i], &gpt_buf.header))
			used++;
	}

	uart_t239_send("GPT partitions=");
	print_dec32(used);
	uart_t239_putc('\n');

	for (i = 0; i < gpt_buf.header.num_part_ents; i++)
	{
		const gpt_entry_t *entry = &gpt_buf.entries[i];
		u32 j;

		if (!entry_used(entry, &gpt_buf.header))
			continue;

		uart_t239_send("PART ");
		for (j = 0; j < 36U; j++)
		{
			u16 ch = entry->name[j];

			if (ch == 0)
				break;
			if (ch >= 0x20U && ch < 0x7fU)
				uart_t239_putc((char)ch);
			else
				uart_t239_putc('?');
		}
		uart_t239_send(" first=");
		print_dec64(entry->lba_start);
		uart_t239_send(" last=");
		print_dec64(entry->lba_end);
		uart_t239_putc('\n');
	}

	uart_t239_send("GPT OK\n");
	return 0;
}
