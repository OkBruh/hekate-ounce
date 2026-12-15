/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

/*
 * Stage 5 minimal FAT16 reader for BOARD=tegra239, extended in
 * stage 6 to read a payload file named by an ini filepath value.
 * Reads hekate_ipl.ini, raw 8.3 form HEKATE_I.INI, and a stage 6
 * payload file such as FIRST.BIN, both from the root directory of
 * FAKECARD, GPT entry index 3, through the stage 2 SDHCI CMD17
 * sector reads. Long name entries are skipped, so a file stored
 * under a different short alias does not match. See fat_t239.h
 * for the name mapping, the FAKE filepath rule, the BPB gates,
 * the bounds and the FAT FAIL stage names.
 *
 * BPB offsets follow the Microsoft FAT specification, the same
 * offsets the slopemu fatgen writer uses. The gate tuple is
 * bytes per sector 512, sectors per cluster 1, reserved sectors
 * 1, number of FATs 1, root entry count 512. The boot signature
 * check runs first, then those five gates in that order. Layout,
 * root scan and chain checks run after them. Buffers are static
 * aligned BSS. One 512 byte sector buffer holds the boot sector,
 * one root sector at a time, one FAT sector at a time and one
 * data sector at a time. The ini bytes go to the static ini
 * buffer. The stage 6 payload bytes go to the caller buffer.
 * The chain walk runs at most the cluster count the file size
 * needs, and a repeated cluster fails, so a bad chain cannot loop
 * forever. The seen cluster list is static BSS sized for the
 * largest caller cap, 4096 clusters.
 */

#include <storage/fat_t239.h>
#include <storage/gpt_t239.h>
#include <soc/hw_init_t239.h>

#define FAT_T239_BYTES_PER_SECTOR_EXPECT 512U
#define FAT_T239_SECTORS_PER_CLUSTER_EXPECT 1U
#define FAT_T239_RESERVED_SECTORS_EXPECT 1U
#define FAT_T239_NUM_FATS_EXPECT 1U
#define FAT_T239_ROOT_ENTRY_COUNT_EXPECT 512U

/* Raw 8.3 directory bytes for hekate_ipl.ini. Display form HEKATE_I.INI. */
static const u8 fat_t239_ini_name[11] = {
	'H', 'E', 'K', 'A', 'T', 'E', '_', 'I', 'I', 'N', 'I'
};

static __attribute__((aligned(8))) u8 fat_t239_file_buf[FAT_T239_FILE_MAX_SIZE + 1U];
static __attribute__((aligned(8))) u8 fat_t239_sector_buf[SDHCI_T239_BLOCKSIZE];
static __attribute__((aligned(8))) u8 fat_t239_fat_sector_buf[SDHCI_T239_BLOCKSIZE];
static __attribute__((aligned(8))) u32 fat_t239_seen[FAT_T239_MAX_CHAIN_CLUSTERS];

struct fat_t239_layout
{
	u32 total_sectors;
	u32 fat_size_sectors;
	u32 root_sectors;
	u32 fat_start;
	u32 root_start;
	u32 data_start;
	u32 data_clusters;
};

static int fail(const char *stage)
{
	uart_t239_send("FAT FAIL ");
	uart_t239_send(stage);
	uart_t239_putc('\n');
	return -1;
}

static u16 rd16le(const u8 *buf, u32 off)
{
	return (u16)((u16)buf[off] | ((u16)buf[off + 1U] << 8));
}

static u32 rd32le(const u8 *buf, u32 off)
{
	return (u32)buf[off] | ((u32)buf[off + 1U] << 8) |
	       ((u32)buf[off + 2U] << 16) | ((u32)buf[off + 3U] << 24);
}

static int read_sector(sdhci_t239_storage_t *storage, u32 part_first_lba,
		       u32 volume_offset, u8 *buf)
{
	return sdhci_t239_storage_read(storage, part_first_lba + volume_offset, 1, buf);
}

static int name_byte_ok(char c)
{
	if (c >= 'A' && c <= 'Z')
		return 1;
	if (c >= 'a' && c <= 'z')
		return 1;
	if (c >= '0' && c <= '9')
		return 1;
	return (c == '_' || c == '-');
}

static u8 name_byte_upper(char c)
{
	if (c >= 'a' && c <= 'z')
		return (u8)(c - 'a' + 'A');
	return (u8)c;
}

/*
 * FAKE stage 6 filepath rule. The path part before the last slash
 * is ignored. The base name after it must be one name with at most
 * one dot. It maps to raw 8.3 bytes by uppercasing, cutting the
 * base name to 8 bytes and the extension to 3 bytes, and padding
 * both with spaces. Returns nonzero on a bad name.
 */
static int name_from_filepath(const char *filepath, u8 raw_name[11])
{
	const char *base = filepath;
	const char *p;
	u32 base_len = 0;
	u32 ext_len = 0;
	u32 i;
	int seen_dot = 0;

	if (filepath == NULL)
		return -1;
	for (p = filepath; *p != '\0'; p++)
	{
		if (*p == '/')
			base = p + 1;
	}
	if (*base == '\0')
		return -1;

	for (i = 0; i < 11U; i++)
		raw_name[i] = (u8)' ';

	for (p = base; *p != '\0'; p++)
	{
		char c = *p;

		if (c == '.')
		{
			if (seen_dot)
				return -1;
			seen_dot = 1;
			continue;
		}
		if (!name_byte_ok(c))
			return -1;
		if (!seen_dot)
		{
			if (base_len < 8U)
				raw_name[base_len] = name_byte_upper(c);
			base_len++;
		}
		else
		{
			if (ext_len < 3U)
				raw_name[8U + ext_len] = name_byte_upper(c);
			ext_len++;
		}
	}
	if (base_len == 0)
		return -1;
	if (seen_dot && ext_len == 0)
		return -1;
	return 0;
}

static int read_file_83(sdhci_t239_storage_t *storage, const u8 raw_name[11],
			u8 *dest, u32 dest_max, u32 *len_out, int want_sentinel)
{
	struct fat_t239_layout layout;
	u64 part_first = 0;
	u64 part_last = 0;
	u32 part_first32;
	u32 part_sectors;
	u32 bytes_per_sector;
	u32 sectors_per_cluster;
	u32 reserved_sectors;
	u32 num_fats;
	u32 root_entry_count;
	u32 total16;
	u32 total32;
	u32 fat_size16;
	u32 root_sector;
	u32 entry_index;
	u32 found_first_cluster = 0;
	u32 found_file_size = 0;
	int found = 0;
	int scan_done = 0;

	if (gpt_t239_get_partition(storage, FAT_T239_PARTITION_INDEX,
				   &part_first, &part_last) != 0)
		return fail("partition");
	if (part_first == 0 || part_last < part_first || part_last > 0xFFFFFFFFULL)
		return fail("partition-range");
	part_first32 = (u32)part_first;
	part_sectors = (u32)(part_last - part_first + 1ULL);

	/* Boot sector at volume offset 0. */
	if (read_sector(storage, part_first32, 0, fat_t239_sector_buf) != 0)
		return fail("read-boot");
	if (fat_t239_sector_buf[510] != 0x55U || fat_t239_sector_buf[511] != 0xAAU)
		return fail("bpb-boot-sig");

	bytes_per_sector = rd16le(fat_t239_sector_buf, 11);
	sectors_per_cluster = fat_t239_sector_buf[13];
	reserved_sectors = rd16le(fat_t239_sector_buf, 14);
	num_fats = fat_t239_sector_buf[16];
	root_entry_count = rd16le(fat_t239_sector_buf, 17);
	total16 = rd16le(fat_t239_sector_buf, 19);
	fat_size16 = rd16le(fat_t239_sector_buf, 22);
	total32 = rd32le(fat_t239_sector_buf, 32);

	/* BPB sanity gates, tuple 512/1/1/1/512, in order. */
	if (bytes_per_sector != FAT_T239_BYTES_PER_SECTOR_EXPECT)
		return fail("bpb-bytes-per-sector");
	if (sectors_per_cluster != FAT_T239_SECTORS_PER_CLUSTER_EXPECT)
		return fail("bpb-sectors-per-cluster");
	if (reserved_sectors != FAT_T239_RESERVED_SECTORS_EXPECT)
		return fail("bpb-reserved-sectors");
	if (num_fats != FAT_T239_NUM_FATS_EXPECT)
		return fail("bpb-num-fats");
	if (root_entry_count != FAT_T239_ROOT_ENTRY_COUNT_EXPECT)
		return fail("bpb-root-entries");

	layout.total_sectors = total16 != 0 ? total16 : total32;
	if (layout.total_sectors == 0 || layout.total_sectors > part_sectors)
		return fail("bpb-total-sectors");
	if (fat_size16 == 0)
		return fail("bpb-fat-size");

	layout.fat_size_sectors = fat_size16;
	layout.root_sectors = (root_entry_count * 32U) / bytes_per_sector;
	layout.fat_start = reserved_sectors;
	layout.root_start = layout.fat_start + num_fats * layout.fat_size_sectors;
	layout.data_start = layout.root_start + layout.root_sectors;
	if (layout.data_start >= layout.total_sectors)
		return fail("bpb-layout");
	layout.data_clusters = (layout.total_sectors - layout.data_start) / sectors_per_cluster;
	if (layout.data_clusters == 0)
		return fail("bpb-layout");
	if (layout.fat_size_sectors * bytes_per_sector < (layout.data_clusters + 2U) * 2U)
		return fail("bpb-fat-size");

	/* Root directory scan, one sector at a time. */
	for (root_sector = 0; root_sector < layout.root_sectors && !found && !scan_done; root_sector++)
	{
		if (read_sector(storage, part_first32, layout.root_start + root_sector,
				fat_t239_sector_buf) != 0)
			return fail("read-root");

		for (entry_index = 0; entry_index < SDHCI_T239_BLOCKSIZE / 32U; entry_index++)
		{
			u32 off = entry_index * 32U;
			u8 first = fat_t239_sector_buf[off];
			u8 attr;
			u32 j;
			int name_match = 1;

			if (first == 0x00U)
			{
				/* End marker. No later entry counts. */
				scan_done = 1;
				break;
			}
			if (first == 0xE5U)
				continue;
			attr = fat_t239_sector_buf[off + 11U];
			if (attr == 0x0FU || attr == 0x08U)
				continue;

			for (j = 0; j < 11U; j++)
			{
				if (fat_t239_sector_buf[off + j] != raw_name[j])
				{
					name_match = 0;
					break;
				}
			}
			if (!name_match)
				continue;

			if ((attr & 0x10U) != 0)
				return fail("is-directory");

			/* First cluster low word at offset 26, size at 28. */
			found_first_cluster = rd16le(fat_t239_sector_buf, off + 26U);
			found_file_size = rd32le(fat_t239_sector_buf, off + 28U);
			found = 1;
			break;
		}
	}
	if (!found)
		return fail("not-found");

	if (found_file_size > dest_max)
		return fail("file-too-large");
	if (found_file_size == 0)
	{
		if (want_sentinel)
			dest[0] = 0;
		*len_out = 0;
		return 0;
	}

	/*
	 * Cluster chain walk. The loop runs at most the cluster count
	 * the file size needs at 512 byte clusters. Each cluster is
	 * checked against the seen list before use.
	 */
	{
		u32 cluster_bytes = sectors_per_cluster * bytes_per_sector;
		u32 needed_clusters = (found_file_size + cluster_bytes - 1U) / cluster_bytes;
		u32 seen_count = 0;
		u32 cluster = found_first_cluster;
		u32 produced = 0;
		u32 step;

		if (needed_clusters > FAT_T239_MAX_CHAIN_CLUSTERS)
			return fail("file-too-large");

		for (step = 0; step < needed_clusters; step++)
		{
			u32 chunk;
			u32 data_offset;
			u32 j;

			if (cluster < 2U || cluster >= layout.data_clusters + 2U)
				return fail("bad-cluster");
			for (j = 0; j < seen_count; j++)
			{
				if (fat_t239_seen[j] == cluster)
					return fail("chain-loop");
			}
			fat_t239_seen[seen_count] = cluster;
			seen_count++;

			data_offset = layout.data_start + (cluster - 2U) * sectors_per_cluster;
			if (read_sector(storage, part_first32, data_offset,
					fat_t239_sector_buf) != 0)
				return fail("read-data");

			chunk = cluster_bytes;
			if (chunk > found_file_size - produced)
				chunk = found_file_size - produced;
			for (j = 0; j < chunk; j++)
				dest[produced + j] = fat_t239_sector_buf[j];
			produced += chunk;
			if (produced >= found_file_size)
				break;

			/* Next cluster through the first FAT. */
			{
				u32 fat_offset = cluster * 2U;
				u32 fat_sector = layout.fat_start + fat_offset / bytes_per_sector;
				u32 fat_entry_off = fat_offset % bytes_per_sector;
				u32 next_cluster;

				if (read_sector(storage, part_first32, fat_sector,
						fat_t239_fat_sector_buf) != 0)
					return fail("read-fat");
				next_cluster = rd16le(fat_t239_fat_sector_buf, fat_entry_off);
				if (next_cluster >= 0xFFF8U)
					return fail("chain-truncated");
				if (next_cluster < 2U || next_cluster == 0xFFF7U ||
				    next_cluster >= layout.data_clusters + 2U)
					return fail("bad-cluster");
				cluster = next_cluster;
			}
		}

		if (produced < found_file_size)
			return fail("chain-truncated");

		if (want_sentinel)
			dest[found_file_size] = 0;
		*len_out = found_file_size;
		return 0;
	}
}

int fat_t239_read_hekate_ipl_ini(sdhci_t239_storage_t *storage,
				 const u8 **buf_out, u32 *len_out)
{
	if (storage == NULL)
		return fail("storage-null");
	if (buf_out == NULL || len_out == NULL)
		return fail("output-null");

	if (read_file_83(storage, fat_t239_ini_name, fat_t239_file_buf,
			 FAT_T239_FILE_MAX_SIZE, len_out, 1) != 0)
		return -1;
	*buf_out = fat_t239_file_buf;
	return 0;
}

int fat_t239_read_file_by_path(sdhci_t239_storage_t *storage,
			       const char *filepath, u8 *dest,
			       u32 dest_max, u32 *len_out)
{
	u8 raw_name[11];

	if (storage == NULL)
		return fail("storage-null");
	if (dest == NULL || dest_max == 0 || len_out == NULL)
		return fail("output-null");
	if (name_from_filepath(filepath, raw_name) != 0)
		return fail("bad-name");

	return read_file_83(storage, raw_name, dest, dest_max, len_out, 0);
}
