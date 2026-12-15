/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

#ifndef _FAT_T239_H_
#define _FAT_T239_H_

#include <soc/sdhci_t239.h>

/*
 * Stage 5 minimal FAT16 file read for BOARD=tegra239. Reads one
 * named file from the root directory of the FAKECARD partition,
 * GPT entry index 3 in the fake image, through the stage 2 SDHCI
 * sector reads. The file bytes land in a static buffer that this
 * call owns. The next call overwrites it. A NUL byte is stored
 * right after the file bytes in the buffer. The returned length
 * is the exact file size from the directory entry, so callers do
 * not need that sentinel. One extra byte is reserved for it.
 *
 * File name. The target is hekate_ipl.ini in 8.3 form. The exact
 * raw directory bytes are H E K A T E _ I I N I. The display form
 * is HEKATE_I.INI. The mapping is the base name uppercased and
 * cut to its first 8 bytes, HEKATE_I, the underscore counts as
 * one of the 8, then the extension ini uppercased to INI. Long
 * file name entries are skipped. A file whose long name maps to
 * a different short alias on its creating tool does not match
 * here. That is the deliberate scope of this minimal reader.
 *
 * BPB gates. The boot sector signature 0x55aa is checked first.
 * The boot sector must then pass, in this order, bytes per
 * sector 512, sectors per cluster 1, reserved sectors 1, number
 * of FATs 1, root entry count 512. The tuple is 512/1/1/1/512.
 * Total sectors must be nonzero and fit the partition. The FAT
 * size field must be nonzero and large enough for the data
 * cluster count. The computed boot, FAT, root and data regions
 * must fit inside the total. The reader treats FAT entries as
 * 16 bit values. It does not check the FAT type cluster count
 * range from the Microsoft FAT spec. The 2MiB FAKECARD volume
 * with 512 byte clusters cannot reach the FAT16 minimum count,
 * so that check would reject this image pair by construction.
 *
 * Bounds. The file size must fit FAT_T239_FILE_MAX_SIZE, 16KiB.
 * The cluster chain walk runs at most the number of clusters the
 * file size needs, and a repeated cluster fails. Every sector
 * number is checked against the partition and the volume total
 * before it is read.
 *
 * Return and prints. Zero is success, nonzero is failure. The
 * reader prints nothing on success. On failure it prints FAT
 * FAIL with one stage name and returns nonzero. The stage names
 * are storage-null, output-null, partition, partition-range,
 * read-boot, bpb-boot-sig, bpb-bytes-per-sector,
 * bpb-sectors-per-cluster, bpb-reserved-sectors, bpb-num-fats,
 * bpb-root-entries, bpb-total-sectors, bpb-fat-size, bpb-layout,
 * read-root, not-found, is-directory, file-too-large, read-fat,
 * read-data, bad-cluster, chain-truncated and chain-loop.
 */
#define FAT_T239_PARTITION_INDEX 3U
#define FAT_T239_FILE_MAX_SIZE   (16U * 1024U)

int fat_t239_read_hekate_ipl_ini(sdhci_t239_storage_t *storage,
				 const u8 **buf_out, u32 *len_out);

#endif
