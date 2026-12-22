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
 * source and the stage 6 FAT payload source. This is a UART text
 * menu only. No display rendering runs in the menu: it never
 * writes the framebuffer. The DC driver in hw_init_t239.c owns
 * display init and sets TEGRA239_HAS_DISPLAY to 1.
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
 * Selection and payload. The [config] section may carry autoboot
 * and autobootlist keys. If autobootlist has a first entry, that
 * name selects the payload entry. Otherwise the first payload
 * section selects. Stage 7 then polls the board UART with an
 * invented FAKE key protocol. Digit keys 1 to 9 highlight entry
 * index digit minus 1. Enter launches the highlighted entry.
 * An out of range digit prints MENU ignore key=<digit> and
 * polling continues. With no Enter in the poll window the
 * highlighted entry launches, so a run with no keypress keeps
 * the stage 6 autobootlist selection. The protocol is spelled
 * out in menu_t239.c and is not a retail claim. Stage 6 opens
 * the filepath value of the selected entry as a FAT16 file on
 * FAKECARD through fat_t239.c
 * and launches its bytes through payload_t239.c. Any entry index
 * can launch its own file. The stage 5 unsupported-index stop and
 * the stage 3 raw FAKEPAYLD partition load are removed, with no
 * fallback. A selected entry with no filepath fails with MENU
 * FAIL missing-filepath and parks.
 */
#define MENU_T239_MAX_ENTRIES 16U

int menu_t239_parse_and_launch(sdhci_t239_storage_t *storage);

#endif
