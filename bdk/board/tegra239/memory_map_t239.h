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
 * Trimmed memory map for the slopemu tegra239 machine. The current
 * t239-memmap virt machine requires -m 4G, so TEGRA239_DRAM_SIZE is
 * 4GiB and DRAM_END is 0x180000000. Included by bdk/memory_map.h
 * only when BOARD_TEGRA239 is defined. The upstream map in
 * bdk/memory_map.h is retained unchanged for the default upstream
 * build.
 *
 * Every window below sits inside DRAM_START plus
 * TEGRA239_DRAM_SIZE. If a later smoke run passes a different -m
 * value, this map and the stage 2 and stage 3 buffers move with it.
 * Do not widen windows past DRAM_END.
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
#define TEGRA239_DRAM_END (DRAM_START + TEGRA239_DRAM_SIZE) /* 0x180000000 at the 4GiB floor */

/* Reserve the virt kernel load window below the Nyx heap. */
#define T239_KERNEL_BASE 0x84000000U
#define IPL_HEAP_START 0x86000000U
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

/*
 * Nyx windows from the upstream map in bdk/memory_map.h. Kept at the
 * upstream addresses so unmodified Nyx, LVGL and the font tables that
 * point at NYX_RES_ADDR work on the 4GiB tegra239 machine. The Nyx
 * payload loads at NYX_LOAD_ADDR and its own BSS ends well below
 * IPL_HEAP_START.
 */
#define RAM_DISK_ADDR    0x95000000
#define  RAM_DISK_SZ     0x50000000
#define PSTORE_ADDR      0xB0000000
#define  PSTORE_SZ       0x200000
#define NX_BIS_CACHE_ADDR 0xC7000000
#define  NX_BIS_CACHE_SZ 0x10020000
#define NX_BIS_LOOKUP_ADDR 0xD8000000
#define  NX_BIS_LOOKUP_SZ 0x8000000
#define SDMMC_ALT_DMA_BUFFER 0xE5000000
#define  SDMMC_ALT_DMA_BUF_SZ 0x8000000
#define SDXC_BUF_ALIGNED 0xEF000000
#define EMMC_BUF_ALIGNED 0xF0000000
#define MIXD_BUF_ALIGNED EMMC_BUF_ALIGNED
#define  SDMMC_DMA_BUF_SZ 0x1000000
#define SMMU_HEAP_ADDR   0x92000000
#define NYX_LOAD_ADDR  0x81000000
#define NYX_SZ_MAX     SZ_16M
#define NYX_STORAGE_ADDR 0xED000000
#define  NYX_STR_SZ        SZ_16M
#define NYX_RES_ADDR     0xEE000000
#define  NYX_RES_SZ        SZ_16M
#define NYX_LV_VDB_ADR   0xF1000000
#define NYX_NATIVE_WIDTH  1920
#define NYX_NATIVE_HEIGHT 1080
#define NYX_FB_SZ         (NYX_NATIVE_WIDTH * NYX_NATIVE_HEIGHT * 4)
#define NYX_LV_MEM_ADR   0xF1800000
#define  NYX_LV_MEM_SZ    0x4200000 /* Ends at IPL_FB_ADDRESS. */
#define IPL_FB_ADDRESS   0xF5A00000
#define  IPL_FB_SZ         0x384000 /* 720 x 1280 x 4. */
#define LOG_FB_ADDRESS   0xF5E00000
#define  LOG_FB_SZ         0x334000 /* 1280 x 656 x 4. */
#define NYX_FB_ADDRESS   0xF6200000
#define NYX_FB2_ADDRESS  0xF6A00000

#endif
