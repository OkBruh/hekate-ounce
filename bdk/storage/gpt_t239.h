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

#endif
