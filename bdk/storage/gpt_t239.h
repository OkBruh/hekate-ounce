/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

#ifndef _GPT_T239_H_
#define _GPT_T239_H_

#include <soc/sdhci_t239.h>

/*
 * Stage 2 GPT probe. Reads block 0 for the protective MBR, block 1
 * for the GPT header and the entry array blocks that follow.
 * Verifies the MBR signature, the header CRC32 and the entries
 * CRC32, then prints the used partition count and one line per
 * used partition over UART. Returns 0 on success. On failure it
 * prints GPT FAIL with the stage name and returns nonzero.
 */
int gpt_t239_print(sdhci_t239_storage_t *storage);

/*
 * Stage 3 accessor. Parses the same GPT with the same checks and
 * failure prints as gpt_t239_print, without the partition lines.
 * index is a 0-based GPT entry array index. On success it stores
 * that entry first and last LBA and returns 0. It returns nonzero
 * when the index is out of range or the entry is not a used entry
 * under the entry_used rule in gpt_t239.c.
 */
int gpt_t239_get_partition(sdhci_t239_storage_t *storage, u32 index, u64 *first_lba, u64 *last_lba);

#endif
