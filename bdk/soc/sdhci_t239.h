/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

#ifndef _SDHCI_T239_H_
#define _SDHCI_T239_H_

#include <utils/types.h>

/*
 * Stage 2 storage backend for BOARD=tegra239. Polled PIO over the
 * generic-sdhci model at SDMMC4, base from board_t239.h. No DMA,
 * no tuning, no HS400 and no UHS modes.
 *
 * The names follow the upstream shape in bdk/storage/sdmmc.h,
 * trimmed to what stage 2 uses. Upstream sdmmc_storage_t carries
 * CID, CSD, SCR, SSR and EXT_CSD state for SD cards, eMMC and
 * Game Card. This struct keeps only the fields the init
 * sequence here needs, initialized, has_sector_access and rca.
 * has_sector_access is the upstream field name for CMD1 OCR
 * bit 30. It selects block addressing in CMD17 arguments.
 *
 * Upstream name       Here
 * sdmmc_storage_t     sdhci_t239_storage_t
 * init_mmc            sdhci_t239_storage_init_mmc
 * read                sdhci_t239_storage_read
 * set_mmc_partition   sdhci_t239_storage_set_mmc_partition
 * end                 sdhci_t239_storage_end
 *
 * Return values follow upstream. Zero is success, nonzero is
 * failure. Read and write take 512 byte sectors.
 */
typedef struct _sdhci_t239_storage_t
{
	int initialized;
	int has_sector_access;
	u32 rca;
} sdhci_t239_storage_t;

#define SDHCI_T239_BLOCKSIZE 512U

int sdhci_t239_storage_init_mmc(sdhci_t239_storage_t *storage);
int sdhci_t239_storage_read(sdhci_t239_storage_t *storage, u32 sector, u32 num_sectors, void *buf);
int sdhci_t239_storage_set_mmc_partition(sdhci_t239_storage_t *storage, u32 partition);
int sdhci_t239_storage_end(sdhci_t239_storage_t *storage);

#endif
