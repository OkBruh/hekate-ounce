/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

#ifndef _PAYLOAD_T239_H_
#define _PAYLOAD_T239_H_

#include <soc/sdhci_t239.h>
#include <board/tegra239/memory_map_t239.h>

/*
 * Stage 3 payload jump for BOARD=tegra239, with the stage 6 FAT
 * file source. Loads the file named by the selected ini entry
 * filepath value to the payload window and jumps to its first
 * byte. The window and cap come from memory_map_t239.h. Entry is
 * 0x80000000 and the cap is 0x200000 bytes, so the window ends
 * at the IPL load address 0x80200000.
 *
 * Stage 6 replaces the stage 3 raw FAKEPAYLD partition load. The
 * FAKEPAYLD GPT entry index 5 load and its PAYLOAD_T239_PARTITION_INDEX
 * define are removed. There is no raw partition fallback. The
 * stage 4 raw config window at host LBA 26624 was retired in
 * stage 5 and stays retired. A missing or bad payload file fails
 * in fat_t239.c and this loader does not jump.
 *
 * Entry contract. This is a QEMU harness contract invented for
 * this machine, stated in full in the stage 3 section of
 * bdk/board/tegra239/README.md. The payload enters at EL3 with
 * DAIF masked and x0 to x30 zero. payload_t239_jump in
 * bootloader/start_a64.S makes that entry real from the EL1 code
 * the loader runs at. It maintains the instruction cache for the
 * loaded range, masks DAIF, then issues SMC to the EL3 vector the
 * EL3 entry path installed, whose handler zeroes the registers
 * and branches to the entry address. A successful launch never
 * returns.
 */
#define PAYLOAD_T239_ENTRY_ADDR TEGRA239_PAYLOAD_LOAD_ADDR
#define PAYLOAD_T239_MAX_SIZE TEGRA239_PAYLOAD_MAX_SIZE

int payload_t239_load_and_jump_from_filepath(sdhci_t239_storage_t *storage,
					     const char *filepath);
void payload_t239_jump(u32 entry, u32 size) __attribute__((noreturn));

#endif
