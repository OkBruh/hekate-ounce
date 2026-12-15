/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 */

#ifndef _MENU_T239_H_
#define _MENU_T239_H_

#include <soc/sdhci_t239.h>

/*
 * Stage 4 UART text menu for BOARD=tegra239. This is a UART text
 * menu only. No display rendering runs in this stage, and the
 * TEGRA239_HAS_DISPLAY flag stays 0.
 *
 * Config source. There is no FAT driver in the t239 build yet, so
 * this stage does not read bootloader/hekate_ipl.ini from a
 * filesystem. It reads a raw config window through the stage 2
 * SDHCI sector reads. The window is FAKE layout, invented for this
 * machine. It starts at host LBA 26624, the sector right after
 * FAKEPAYLD last LBA 26623 in the 1MiB FAKEPAYLD fake image from
 * stage 2 and stage 3. The window is 8 sectors, 4096 bytes. The
 * text in the window must contain a NUL terminator byte. Text
 * after the first NUL is ignored.
 *
 * Selection. The [config] section may carry autoboot and
 * autobootlist keys. If autobootlist has a first entry, that name
 * selects the payload entry. Otherwise the first payload section
 * selects. Payload entry index 0 maps to FAKEPAYLD through the
 * stage 3 loader. A selected index other than 0 fails with
 * MENU FAIL unsupported-index and parks. The filepath value in a
 * payload section is printed only in this stage. It is not opened.
 */
#define MENU_T239_CONFIG_FIRST_LBA 26624U
#define MENU_T239_CONFIG_SECTORS   8U
#define MENU_T239_CONFIG_BYTES     (MENU_T239_CONFIG_SECTORS * SDHCI_T239_BLOCKSIZE)
#define MENU_T239_MAX_ENTRIES      16U

int menu_t239_parse_and_launch(sdhci_t239_storage_t *storage);

#endif
