/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _MENU_T239_H_
#define _MENU_T239_H_

#include <soc/sdhci_t239.h>

/*
 * Menu source and menu loop for BOARD=tegra239, drawn with the
 * upstream hekate TUI.
 *
 * menu_t239_run builds the entry list, prints it on the UART, then
 * configures the fw_cfg ramfb display at 720x1280 portrait and hands a
 * real hekate menu_t to bootloader/gfx/tui.c tui_do_menu. The menu
 * shape follows _launch_config in bootloader/main.c: a Back entry, a
 * separator, Payloads... and More configs... handlers, another
 * separator, then one entry per config, with the yellow
 * "No main configs found..." caption when none exist. The caption is
 * "Launch configurations". Rendering, colors, selection inversion,
 * the status bar, the warning line and the help line all come from
 * the unmodified upstream gfx.c, tui.c and logos.c.
 *
 * With storage present, stage 5 reads hekate_ipl.ini as a FAT16 file
 * from the FAKECARD partition through fat_t239.c and parses it with
 * the stage 5 parser. The [config] section may carry autoboot and
 * autobootlist keys. If autobootlist has a first entry, that name
 * selects the logged entry, otherwise entry 0. Parse failures print
 * MENU FAIL lines and return nonzero. FAT read failures print FAT
 * FAIL lines from fat_t239.c. Activating an entry with a filepath
 * opens it as a FAT16 file on FAKECARD and launches its bytes through
 * payload_t239.c.
 *
 * With no storage, the stage 2 probe failed and the menu uses a
 * built-in default entry list with no filepaths. It prints
 * "MENU builtin entries=N" and one MENU line per entry, and every
 * activation reports MENU no-payload instead of launching.
 *
 * Input is the upstream button model (VOL_UP/VOL_DOWN move, POWER
 * selects), fed by bdk/board/tegra239/compat_t239.c from the virtual
 * input window and the PL011 UART. The old ramfb card GUI in
 * bdk/display/gui_t239.c is retired.
 */
#define MENU_T239_MAX_ENTRIES 16U

int menu_t239_run(sdhci_t239_storage_t *storage);

#endif
