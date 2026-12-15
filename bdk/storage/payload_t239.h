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
 * Stage 3 payload launch for BOARD=tegra239. Loads the FAKEPAYLD
 * partition, GPT entry index 5, to the stage 3 payload window and
 * jumps to its first byte. The window and cap come from
 * memory_map_t239.h. Entry is 0x80000000 and the cap is 0x200000
 * bytes, so the window ends at the IPL load address 0x80200000.
 *
 * Entry contract. This is a QEMU harness contract invented for this
 * machine, stated in full in the stage 3 section of
 * bdk/board/tegra239/README.md. The payload enters at EL3 with
 * DAIF masked and x0 to x30 zero. payload_t239_jump in
 * bootloader/start_a64.S makes that entry real from the EL1 code
 * the loader runs at. It maintains the instruction cache for the
 * loaded range, masks DAIF, then issues SMC to the EL3 vector the
 * EL3 entry path installed, whose handler zeroes the registers and
 * branches to the entry address. A successful launch never returns.
 */
#define PAYLOAD_T239_PARTITION_INDEX 5U
#define PAYLOAD_T239_ENTRY_ADDR TEGRA239_PAYLOAD_LOAD_ADDR
#define PAYLOAD_T239_MAX_SIZE TEGRA239_PAYLOAD_MAX_SIZE

int payload_t239_load_and_jump(sdhci_t239_storage_t *storage);
void payload_t239_jump(u32 entry, u32 size) __attribute__((noreturn));

#endif
