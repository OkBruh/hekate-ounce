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

#ifndef _BOARD_T239_H_
#define _BOARD_T239_H_

/*
 * Tegra239 board config for the slopemu tegra239 machine. Defines only.
 *
 * Selection follows the existing Hekate CUSTOMDEFINES mechanism in the
 * top Makefile. BOARD=tegra239 adds -DBOARD_TEGRA239 there. There is no
 * upstream board list in this tree, and empty BOARD is the upstream
 * T210 build, unchanged. This directory is a single level vendor dir,
 * following the ounceosphere tegra239 board shape. It makes no
 * nintendo/ claim.
 *
 * Nothing in this header is a proven Tegra239 hardware value. Each
 * define is labelled with its source in the comment beside it, and
 * README.md in this directory gives the full provenance table.
 *
 * Address 0x50040000 note. Upstream Hekate defines BPMP_CACHE_BASE as
 * 0x50040000 in bdk/soc/t210.h. The old slopemu machine derived its GIC
 * bases from the X1 PERIF base at that same address, 0x50040000. Enabling
 * upstream bpmp.c cache or MMU code on this board would have written to
 * the old GIC window. That collision is historical now. The current
 * machine moved the GIC to the T234 crosscheck bases in this header,
 * GICD at 0x0f400000 and GICR at 0x0f440000. Our machine has no BPMP, so
 * bpmp.c stays out of stage 1 and its entry points get stubs.
 */

/* DRAM. Base is our machine provisional value. Size is the QEMU
 * -m floor for the current t239-memmap machine, 4GiB, not a hardware
 * DRAM size claim. */
#define TEGRA239_DRAM_BASE       0x80000000U /* PROVISIONAL our machine: DRAM base in the slopemu tegra239 machine, same value as upstream DRAM_START */
#define TEGRA239_DRAM_SIZE       0x100000000ULL /* 4GiB QEMU -m 4G floor for the t239-memmap machine, invented stage config, not a hardware claim */

/* UART. The t239-memmap virt machine wires a PL011 at VIRT_UART0
 * 0x09000000 to -serial. The old T234 UARTA window at 0x03100000 is
 * not mapped there: writes land in t239-mmio and read back zero, so
 * serial stayed silent. PL011 register offsets live in
 * hw_init_t239.c. */
#define TEGRA239_UART_BASE       0x09000000U /* our machine: virt PL011 UART0 base, VIRT_UART0 */
#define TEGRA239_UART_SIZE       0x00001000U /* our machine: virt PL011 UART0 window size */

/* fw_cfg DMA window. VIRT_FW_CFG at 0x09020000: control at +0,
 * 8-byte data at +8, 8-byte DMA address at +0x10. ramfb_t239.c reads
 * the file directory and writes the etc/ramfb config through it. */
#define TEGRA239_FW_CFG_BASE     0x09020000U /* our machine: virt VIRT_FW_CFG base */

/* Virtual input (read only). t239_virtual_input reports host keys as
 * HidNpadButton words and stick axes. compat_t239.c for the hekate TUI
 * and compat_nyx.c for Nyx poll it. */
#define TEGRA239_VIRTUAL_INPUT_BASE 0x1fff0000U /* our machine: t239_virtual_input window */

/* GICv3. Bases and sizes are PROVISIONAL T234-CROSSCHECK. L4T
 * tegra234.dtsi spells GICD at 0x0f400000 size 0x10000 and GICR at
 * 0x0f440000 size 0x200000. The machine maps the distributor as
 * 0x10000 and one 0x20000 redistributor frame per CPU inside that
 * L4T GICR window. These replace the old X1 PERIF derived bases. */
#define TEGRA239_GIC_DIST_BASE   0x0f400000U /* PROVISIONAL T234-CROSSCHECK: GICD base */
#define TEGRA239_GIC_DIST_SIZE   0x00010000U /* PROVISIONAL T234-CROSSCHECK: GICD size */
#define TEGRA239_GIC_REDIST_BASE 0x0f440000U /* PROVISIONAL T234-CROSSCHECK: GICR base */
#define TEGRA239_GIC_REDIST_SIZE 0x00200000U /* PROVISIONAL T234-CROSSCHECK: L4T GICR window size, machine frames sit inside it */

/* SDMMC4. Base is a proven window in our machine. Size is
 * PROVISIONAL T234-CROSSCHECK from L4T mmc reg size 0x20000. The
 * current machine instantiates a generic SDHCI device at this base
 * with its IRQ left unconnected. Stage 2 uses polled PIO only. */
#define TEGRA239_SDMMC4_BASE     0x03460000U /* our machine: SDMMC4 window in the slopemu tegra239 machine */
#define TEGRA239_SDMMC4_SIZE     0x00020000U /* PROVISIONAL T234-CROSSCHECK: L4T mmc reg size */

/* DC window. Base 0x13800000 and descriptor size 0xEFFFF are
 * PROVEN for Tegra239 from vi2.autogen (title 0400000000000063):
 * writer function 0x268c20 stores the pair at 0x269ba4 to 0x269bb4
 * through cell 0x2f95090, consumer 0x265bc0 maps it through wrapper
 * 0x1ed50 and svc 85 at 0x554. Full hunt report on this box:
 * /mnt/data/dc-hunt/report.md lines 167 to 195. The atlas proven
 * page at 0x1381e000 (nvservices @0x10cb00) sits inside this window
 * at offset 0x1e000. Register offsets inside the window are
 * PROVISIONAL T234-crosscheck mainline dc.h values, listed in
 * bdk/soc/hw_init_t239.c. The dcmodel1 machine in the slopemu tree
 * maps this window as a DC register model; the topology1 machine
 * maps only the 0x1381e000 storage page inside it. */
#define TEGRA239_DC_BASE         0x13800000U /* PROVEN: vi2.autogen DC descriptor pair, see comment above */
#define TEGRA239_DC_SIZE         0x000EFFFFU /* PROVEN: vi2.autogen descriptor size 0xeffff */

/* PMC. Base 0x0c360000 is a proven window in our machine (sdcard
 * @0x29e20), instantiated as the tegra.pmc model in the slopemu
 * tegra239 machine. Register offsets past the one proven register
 * at offset 0x40 are provisional X1-model offsets. See the PMC
 * step in bdk/soc/hw_init_t239.c. */
#define TEGRA239_PMC_BASE        0x0c360000U /* PROVEN machine window: PMC base in the slopemu tegra239 machine */

/* Generic timer tick. Fallback value only. Stage 1 reads
 * CNTFRQ_EL0 from the CPU instead of assuming a hardcoded tick.
 * 19200000 is the upstream X1 carry from hw_init.c, where
 * SYSCTR0_CNTFID0 is set to 19200000. */
#define TEGRA239_TICK_FREQ_HZ    19200000U   /* fallback only, stage 1 reads CNTFRQ_EL0 instead of hardcoded 19.2MHz */

/* Absent block flags for stages 0 to 3. Zero means the slopemu
 * tegra239 machine offers no usable model for upstream code today.
 * These are machine statements, not claims about the Tegra239 chip. */
#define TEGRA239_HAS_IRAM        0 /* our machine: no IRAM window at 0x40000000 */
#define TEGRA239_HAS_BPMP        0 /* our machine: no BPMP model */
#define TEGRA239_HAS_DISPLAY     1 /* NVDisplay via display/nvdisplay_t239.c */
#define TEGRA239_HAS_GPIO        0 /* our machine: no GPIO model */
#define TEGRA239_HAS_I2C         0 /* our machine: no I2C model */
#define TEGRA239_HAS_SE          0 /* our machine: no SE model usable for HOS key derivation in stages 0 to 3 */

#endif
