/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _MEMORY_MAP_T239_H_
#define _MEMORY_MAP_T239_H_

#include <board/tegra239/board_t239.h>

/*
 * Trimmed memory map for the slopemu tegra239 machine at the QEMU
 * -m 512 floor. Included by bdk/memory_map.h only when
 * BOARD_TEGRA239 is defined. The upstream map in bdk/memory_map.h is
 * retained unchanged for the default upstream build.
 *
 * Every window below sits inside DRAM_START plus
 * TEGRA239_DRAM_SIZE, which ends at 0xA0000000. If a later smoke run
 * passes a different -m value, this map and the stage 2 and stage 3
 * buffers move with it. Do not widen windows past DRAM_END.
 *
 * IRAM. Our machine has no IRAM window at 0x40000000. The upstream
 * IRAM defines for the loader, the IPL, stacks, secmon and the SDRAM
 * params buffer do not carry into this variant. For QEMU stages the
 * plan loads the IPL in DRAM at TEGRA239_DRAM_BASE plus 2M, at 0x80200000.
 * That address sits inside the upstream 16M reserved block, so this
 * variant drops HOS_RSVD. There is no HOS on this board. Stage 1
 * start_a64.S sets the stack in DRAM. The IPL_LOAD_ADDR Makefile
 * symbol keeps its upstream IRAM value in stage 0, and stage 1
 * points it at TEGRA239_IPL_LOAD_ADDR.
 */

#define TEGRA239_IPL_LOAD_ADDR 0x80200000U /* invented stage plan: TEGRA239_DRAM_BASE plus 0x200000, stage 1 linker target */

/* --- DRAM START --- */
#define DRAM_START     TEGRA239_DRAM_BASE /* upstream name kept, value comes from board_t239.h */
#define TEGRA239_DRAM_END (DRAM_START + TEGRA239_DRAM_SIZE) /* 0xA0000000 at the 512MiB floor */

/* Heap buffer. Start keeps the upstream value. Size is trimmed from
 * the upstream 256M to 128M so the window fits inside the 512MiB
 * floor with headroom above it. Heap end is 0x8A000000. */
#define IPL_HEAP_START 0x82000000 /* upstream Hekate value, kept */
#define IPL_HEAP_SZ    0x08000000U /* 128M, trimmed stage config, upstream was SZ_256M */

/*
 * Dropped windows. Upstream NYX_LOAD_ADDR 0x81000000 sits inside the
 * 512MiB window from 0x80000000 to 0xA0000000. Only the later NYX
 * storage and framebuffer windows sit past 0xA0000000. The BIS, SDMMC
 * DMA and USB windows also sit past the top and cannot exist at the
 * 512MiB floor. They stay out until their stages give this board a
 * real device and a proven RAM window. Stage 2 polls SDHCI with
 * PIO and needs no DMA buffer.
 *
 * Payload load address was an open decision for stage 3. Upstream
 * EXT_PAYLOAD_ADDR 0xC0000000 is impossible at 512MiB, since DRAM
 * ends at 0xA0000000. Stage 3 chooses DRAM_START, 0x80000000, with
 * a 2MiB cap below. The cap ends at 0x80200000, TEGRA239_IPL_LOAD_ADDR,
 * so the payload window touches the IPL window and does not overlap
 * it. The window sits below the IPL heap start as well.
 */

#define TEGRA239_PAYLOAD_LOAD_ADDR DRAM_START /* stage 3 choice: DRAM base, 0x80000000, invented for this machine */
#define TEGRA239_PAYLOAD_MAX_SIZE  0x200000U  /* stage 3 choice: 2MiB cap, ends where the IPL loads */

#endif
