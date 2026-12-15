/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 */

#ifndef _MENU_T239_H_
#define _MENU_T239_H_

#include <soc/sdhci_t239.h>

/*
 * Stage 4 UART text menu for BOARD=tegra239, with the stage 5 ini
 * source. This is a UART text menu only. No display rendering
 * runs in this stage, and the TEGRA239_HAS_DISPLAY flag stays 0.
 *
 * Config source. Stage 5 reads hekate_ipl.ini as a FAT16 file
 * from the FAKECARD partition through fat_t239.c. The parser
 * works on the exact file bytes and length the FAT reader
 * returns. There is no raw window fallback. The stage 4 raw
 * window at host LBA 26624, 8 sectors after FAKEPAYLD, is
 * retired. Nothing in this build reads that window anymore.
 * FAT failures print FAT FAIL lines from fat_t239.c. A missing
 * ini file fails there with FAT FAIL not-found before parsing.
 *
 * Selection. The [config] section may carry autoboot and
 * autobootlist keys. If autobootlist has a first entry, that name
 * selects the payload entry. Otherwise the first payload section
 * selects. Payload entry index 0 maps to FAKEPAYLD through the
 * stage 3 loader. A selected index other than 0 fails with
 * MENU FAIL unsupported-index and parks. The filepath value in a
 * payload section is printed only in this stage. It is not opened.
 */
#define MENU_T239_MAX_ENTRIES 16U

int menu_t239_parse_and_launch(sdhci_t239_storage_t *storage);

#endif
