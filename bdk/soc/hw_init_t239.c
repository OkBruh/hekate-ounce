/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License,
 * for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <soc/hw_init_t239.h>
#include <board/tegra239/board_t239.h>

/*
 * Stage 1 hardware init for BOARD=tegra239. Trimmed replacement for
 * upstream hw_init() in bdk/soc/hw_init.c. Upstream hw_init programs
 * T210 CAR clocks, PMIC rails, pinmux, I2C, DRAM training and BPMP MMU
 * state. None of that runs in stage 1. This file only calls the stub
 * entry points that retained stage 1 code references, plus UART init.
 */

void hw_init_t239(void)
{
	sdram_init_t239();
	minerva_init_t239();
	bpmp_init_t239();
	display_init_t239();
	uart_t239_init(115200);
}

/*
 * TODO stage 2 or later. Stand-in for upstream sdram_init() in
 * bdk/mem/sdram.c, which trains X1 DRAM from fuse tables. The QEMU
 * machine maps DRAM directly at TEGRA239_DRAM_BASE. No training to do.
 */
void sdram_init_t239(void)
{
}

/*
 * TODO stage 2 or later. Stand-in for upstream minerva_init() in
 * bdk/mem/minerva.c, which trains DRAM rates with X1 EMC tables.
 * No training runs in stage 1.
 */
void minerva_init_t239(void)
{
}

/*
 * TODO later stage. Stand-in for upstream bpmp_mmu_enable() called from
 * hw_init(). The board header sets TEGRA239_HAS_BPMP to 0 for our machine.
 * There is no BPMP model and no MMU enable in stage 1. Entry runs with
 * address translation as the loader left it.
 */
void bpmp_init_t239(void)
{
}

/*
 * Tegra239 DC display init. Stand-in for upstream display_init() in
 * bdk/display/di.c plus the window A pitch call its callers run next
 * (upstream bootloader/main.c display_init_window_a_pitch).
 *
 * This driver follows the NX sequence shape only. Register write
 * order per phase is from the diseq tables on this box
 * (/mnt/data/diseq/report.md): init latch pairs and window-disable
 * shape, timing register set, window A pitch register set, latch
 * pairs. NX-specific values in those tables stay out: syncpoint 9
 * and 1, WINC CSC coefficients, pin polarity and pin output enable,
 * panel format words, the 720 by 1280 geometry, NX porch and sync
 * values, the pixel divider at di.c:559, DSI_ENABLE, IPL_FB_ADDRESS,
 * the 2880 byte stride, blend constants and the window D slide.
 * No Window D plane registers are programmed by this driver.
 * Window D latch and select bits appear only in the init phase
 * all-window latch and header-select shape.
 *
 * Base is PROVEN: TEGRA239_DC_BASE 0x13800000 from board_t239.h
 * (vi2.autogen descriptor pair). Every register offset below is
 * PROVISIONAL T234-crosscheck: a mainline tegra186/tegra194 dc.h
 * word index (copy on this box: /mnt/data/dc-hunt/work/dc.h) times
 * 4, with window A plane registers remapped per mainline dc.c:
 * logical words 0x700 to 0x719 become plane words 0xb80 onward and
 * logical words 0x800 to 0x839 become plane words 0xbc0 onward
 * (plane base word 0xa00). No Tegra239 register offset is proven.
 *
 * Clocks, PLLD, DSI, panel, PMIC and GPIO steps from NX
 * display_init do not run as NX code here. Each one is a labelled
 * no-op below with the absent device named, except the PMC IO
 * deep-power-down writes, because the slopemu machine present-
 * models PMC at its proven base. No panel sequence is faked: this
 * driver writes no DSI or DCS words at all. No NX usleep() and no
 * PLLD lock poll run either, because timer_us and CAR are absent
 * on this machine and both would hang (see /mnt/data/dcclk/
 * report.md). The one wait in this driver, the frame-end poll, is
 * bounded by the architectural counter and an iteration cap.
 *
 * The framebuffer is driver-owned BSS in DRAM (the IPL image loads
 * in DRAM on this board). It reaches the display only through
 * DC_WINBUF_START_ADDR below. No menu or other caller pokes it as
 * a raw scanout window.
 */

/* Command and disp registers: direct dc.h word index times 4. */
#define T239_DC_CMD_INT_STATUS_OFF        0x0dcU /* word 0x037 */
#define T239_DC_CMD_STATE_ACCESS_OFF      0x100U /* word 0x040 */
#define T239_DC_CMD_STATE_CONTROL_OFF     0x104U /* word 0x041 */
#define T239_DC_CMD_WINDOW_HEADER_OFF     0x108U /* word 0x042 */
#define T239_DC_CMD_DISPLAY_COMMAND_OFF   0x0c8U /* word 0x032 */
#define T239_DC_DISP_TIMING_OPTIONS_OFF   0x1014U /* word 0x405 */
#define T239_DC_DISP_REF_TO_SYNC_OFF      0x1018U /* word 0x406 */
#define T239_DC_DISP_SYNC_WIDTH_OFF       0x101cU /* word 0x407 */
#define T239_DC_DISP_BACK_PORCH_OFF       0x1020U /* word 0x408 */
#define T239_DC_DISP_ACTIVE_OFF           0x1024U /* word 0x409 */
#define T239_DC_DISP_FRONT_PORCH_OFF      0x1028U /* word 0x40a */
#define T239_DC_DISP_SHIFT_CLK_OPTIONS_OFF 0x10c4U /* word 0x431 */
#define T239_DC_DISP_DATA_ENABLE_OPTIONS_OFF 0x10c8U /* word 0x432 */

/* Window A plane registers: plane word times 4, see header above. */
#define T239_DC_WIN_OPTIONS_OFF           0x2e00U /* plane 0xb80, logical word 0x700 */
#define T239_DC_WIN_BUFFER_CONTROL_OFF    0x2e08U /* plane 0xb82, logical word 0x702 */
#define T239_DC_WIN_COLOR_DEPTH_OFF       0x2e0cU /* plane 0xb83, logical word 0x703 */
#define T239_DC_WIN_POSITION_OFF          0x2e10U /* plane 0xb84, logical word 0x704 */
#define T239_DC_WIN_SIZE_OFF              0x2e14U /* plane 0xb85, logical word 0x705 */
#define T239_DC_WIN_PRESCALED_SIZE_OFF    0x2e18U /* plane 0xb86, logical word 0x706 */
#define T239_DC_WIN_H_INITIAL_DDA_OFF     0x2e1cU /* plane 0xb87, logical word 0x707 */
#define T239_DC_WIN_V_INITIAL_DDA_OFF     0x2e20U /* plane 0xb88, logical word 0x708 */
#define T239_DC_WIN_DDA_INC_OFF           0x2e24U /* plane 0xb89, logical word 0x709 */
#define T239_DC_WIN_LINE_STRIDE_OFF       0x2e28U /* plane 0xb8a, logical word 0x70a */
#define T239_DC_WINBUF_START_ADDR_OFF     0x2f00U /* plane 0xbc0, logical word 0x800 */
#define T239_DC_WINBUF_ADDR_H_OFFSET_OFF  0x2f18U /* plane 0xbc6, logical word 0x806 */
#define T239_DC_WINBUF_ADDR_V_OFFSET_OFF  0x2f20U /* plane 0xbc8, logical word 0x808 */
#define T239_DC_WINBUF_SURFACE_KIND_OFF   0x2f2cU /* plane 0xbcb, logical word 0x80b */

/* Latch and command bits. dc.h words 0x041, 0x042, 0x032 field bits.
 * Window B and C latch bits exist in both NX di.h (di.h:98 to :99
 * and :105 to :106) and mainline dc.h. Window D latch bits and the
 * Window D select bit are NX di.h only (di.h:100, :107 and :116).
 * Mainline dc.h defines no Window D bits. The D bits are carried
 * here only for the init phase all-window latch shape. */
#define T239_DC_GENERAL_ACT_REQ   BIT(0)
#define T239_DC_WIN_A_ACT_REQ     BIT(1)
#define T239_DC_WIN_B_ACT_REQ     BIT(2)
#define T239_DC_WIN_C_ACT_REQ     BIT(3)
#define T239_DC_WIN_D_ACT_REQ     BIT(4) /* NX di.h only. */
#define T239_DC_GENERAL_UPDATE    BIT(8)
#define T239_DC_WIN_A_UPDATE      BIT(9)
#define T239_DC_WIN_B_UPDATE      BIT(10)
#define T239_DC_WIN_C_UPDATE      BIT(11)
#define T239_DC_WIN_D_UPDATE      BIT(12) /* NX di.h only. */
#define T239_DC_WINDOW_A_SELECT   BIT(4)
#define T239_DC_WINDOW_B_SELECT   BIT(5)
#define T239_DC_WINDOW_C_SELECT   BIT(6)
#define T239_DC_WINDOW_D_SELECT   BIT(7) /* NX di.h only. */
#define T239_DC_DISP_CTRL_STOP    (0U << 5)
#define T239_DC_DISP_CTRL_C_DISPLAY (1U << 5)
#define T239_DC_FRAME_END_INT     BIT(1)

/* Window A field values. Provisional dc.h values, same numbers the
 * dcmodel1 machine model decodes. */
#define T239_DC_WIN_ENABLE        BIT(30)
#define T239_DC_COLOR_DEPTH_B8G8R8A8 12U
#define T239_DC_BUFFER_CONTROL_HOST 0U
#define T239_DC_SURFACE_KIND_PITCH  0U

/*
 * Provisional geometry. INVENTED for this machine, not a panel
 * mode and not the NX 720 by 1280 panel. 64 by 48 with a 256 byte
 * stride is the dcmodel1 payload geometry in the slopemu tree
 * (tests/tegra239-dcmodel1, PATTERN_W and PATTERN_H), carried here
 * so the register values match what the dcmodel1 machine decodes.
 * Timing porch and sync values below are invented field minimums
 * (sync width 1, ref to sync V 1 and H 0, front porch at ref plus
 * 1), labelled provisional. No panel timing is claimed.
 */
#define T239_DISPLAY_WIDTH        64U
#define T239_DISPLAY_HEIGHT       48U
#define T239_DISPLAY_STRIDE       (T239_DISPLAY_WIDTH * 4U)

/* Driver-owned framebuffer. BSS in the IPL image, which loads in
 * DRAM at TEGRA239_IPL_LOAD_ADDR on this board. Pixel words are
 * 0xAARRGGBB in a u32, so bytes in memory are B, G, R, A, matching
 * the B8G8R8A8 color depth written below. */
static __attribute__((aligned(8)))
	u32 display_t239_fb[T239_DISPLAY_WIDTH * T239_DISPLAY_HEIGHT];

static void display_t239_dc_write32(u32 offset, u32 value)
{
	*(volatile u32 *)((uptr)TEGRA239_DC_BASE + offset) = value;
}

static u32 display_t239_dc_read32(u32 offset)
{
	return (*(volatile u32 *)((uptr)TEGRA239_DC_BASE + offset));
}

/* Two-step shadow latch for the general path only. */
static void display_t239_dc_latch_general(void)
{
	display_t239_dc_write32(T239_DC_CMD_STATE_CONTROL_OFF,
				T239_DC_GENERAL_UPDATE);
	display_t239_dc_write32(T239_DC_CMD_STATE_CONTROL_OFF,
				T239_DC_GENERAL_ACT_REQ);
}

/* Two-step shadow latch for all four windows, init phase shape. */
static void display_t239_dc_latch_all_windows(void)
{
	display_t239_dc_write32(T239_DC_CMD_STATE_CONTROL_OFF,
				T239_DC_GENERAL_UPDATE | T239_DC_WIN_A_UPDATE |
				T239_DC_WIN_B_UPDATE | T239_DC_WIN_C_UPDATE |
				T239_DC_WIN_D_UPDATE);
	display_t239_dc_write32(T239_DC_CMD_STATE_CONTROL_OFF,
				T239_DC_GENERAL_ACT_REQ | T239_DC_WIN_A_ACT_REQ |
				T239_DC_WIN_B_ACT_REQ | T239_DC_WIN_C_ACT_REQ |
				T239_DC_WIN_D_ACT_REQ);
}

/*
 * PROVISIONAL no-op. NX step: PMIC regulator LDO0 to 1.2 V and
 * enable for DSI AVDD (di.c:366 to :367). Absent on this machine:
 * no I2C controller instance and no PMIC slave in the slopemu
 * tegra239 machine, and the NX sleep inside that voltage set
 * polls the absent timer_us counter forever. Nothing is written.
 * See /mnt/data/dcclk/report.md, PMIC and I2C sections.
 */
static void display_t239_stub_pmic(void)
{
}

/*
 * PROVISIONAL no-op. NX step: CAR reset clears and clock enables
 * for MIPI_CAL, DSI and DISP1 plus source selects (di.c:370 to
 * :379). Absent on this machine: no CAR model instance and no
 * CAR base in the slopemu tegra239 machine; the NX CAR window
 * sits in the unimplemented syncpoint window, reads 0 and drops
 * writes. Nothing is written.
 */
static void display_t239_stub_car(void)
{
}

/*
 * PROVISIONAL no-op. NX step: PLLD programming and lock wait,
 * command rates (di.c:427) and high speed rates (di.c:553),
 * through clock_enable_plld in bdk/soc/clock.c. Absent on this
 * machine with CAR above: PLLD_BASE reads 0 forever through the
 * unimplemented window and the first usleep(1) in the lock wait
 * polls the absent timer_us counter forever. This driver makes
 * no lock poll and calls no NX sleep. Nothing is written. This
 * stub is called at both NX positions, command rate before the
 * DC init phase and high speed rate before the timing phase.
 */
static void display_t239_stub_plld(void)
{
}

/*
 * PROVISIONAL no-op. NX step: LCD and WLED pinmux, the plus and
 * minus 5.4 V LCD rail GPIO enables, the 10 ms rail settle, the
 * WLED pins and the panel reset hold (di.c:389 to :415). Absent
 * as a functional device on this machine: GPIO exists only as
 * dummyio storage at provisional T234 bases with no proven
 * Tegra239 pin map, pinmuxaux models exist but the NX aux
 * channels and pin numbers carry no Tegra239 proof, and the
 * settle sleep polls the absent timer_us counter. Nothing is
 * written and no sleep runs.
 */
static void display_t239_stub_gpio_pinmux(void)
{
}

/*
 * PROVISIONAL no-op. NX steps: DSI sequencer reset, DSI init
 * table and soft reset, DSI low power timings, panel reset
 * release, DSI_BTA timing, panel ID reads with retries, the
 * per-panel init switch, DCS SET_DISPLAY_ON, the DSI high speed
 * packet table, the DSI host mode table and both MIPI pad
 * calibration passes (di.c:433 to :596). Absent on this machine:
 * no DSI host model, no MIPI calibration model and no panel.
 * No DCS word is written here; there is no panel sequence to
 * fake. Nothing is written and no sleep runs.
 */
static void display_t239_stub_dsi_panel(void)
{
}

/*
 * PMC IO deep power down off. REAL writes: PMC is present-
 * modeled in the slopemu tegra239 machine at the proven base
 * TEGRA239_PMC_BASE. NX form of this step is at di.c:382 to
 * :383. The register offsets 0x1b8 and 0x1c0 are provisional
 * X1-model offsets (slopemu pmc.h IO_DPD_REQ_OFFSET and
 * IO_DPD2_REQ_OFFSET, same offsets as hekate pmc_t210.h); only
 * the PMC base and the register at offset 0x40 are proven for
 * this machine. DPD_OFF is bit 30 set, op 1 in the model. No
 * status poll follows, matching the NX step.
 */
#define T239_PMC_IO_DPD_REQ_OFF   0x1b8U
#define T239_PMC_IO_DPD2_REQ_OFF  0x1c0U
#define T239_PMC_IO_DPD_OFF_VALUE BIT(30)

static void display_t239_pmc_io_dpd_off(void)
{
	*(volatile u32 *)((uptr)TEGRA239_PMC_BASE + T239_PMC_IO_DPD_REQ_OFF) =
		T239_PMC_IO_DPD_OFF_VALUE;
	*(volatile u32 *)((uptr)TEGRA239_PMC_BASE + T239_PMC_IO_DPD2_REQ_OFF) =
		T239_PMC_IO_DPD_OFF_VALUE;
}

/*
 * Architectural counter reads for bounded waits, same shape as
 * the stage 7 UART poll in bdk/storage/menu_t239.c: CNTFRQ_EL0
 * at runtime with the board fallback tick. The NX timer_us
 * window is absent on this machine, so no NX usleep() path is
 * used anywhere in this driver.
 */
static u64 display_t239_timer_freq(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(value));
	return (value);
}

static u64 display_t239_timer_counter(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntpct_el0" : "=r"(value));
	return (value);
}

static void display_t239_print_hex32(u32 value)
{
	int shift;

	uart_t239_send("0x");
	for (shift = 28; shift >= 0; shift -= 4)
	{
		u32 digit = (value >> shift) & 0xfU;

		uart_t239_putc(digit < 10U ? (char)('0' + digit) :
						 (char)('a' + digit - 10U));
	}
}

/* Fill the driver framebuffer. Top half one color, bottom half
 * another, both as 0xAARRGGBB words. This fills DRAM only; the
 * display sees these pixels solely through the WINBUF_START_ADDR
 * register written in the window phase below. */
static void display_t239_fb_fill(void)
{
	u32 y;
	u32 x;

	for (y = 0; y < T239_DISPLAY_HEIGHT; y++)
	{
		u32 color = (y < T239_DISPLAY_HEIGHT / 2U) ? 0xffff0000U :
							  0xff0000ffU;

		for (x = 0; x < T239_DISPLAY_WIDTH; x++)
			display_t239_fb[y * T239_DISPLAY_WIDTH + x] = color;
	}
}

/*
 * DC init phase subset. Register set and write order from the
 * diseq init table, carry-shape rows only: state access, general
 * latch, all-window latch, all-window select with window options
 * cleared (window-disable shape), all-window latch, display stop,
 * all-window latch. Omitted NX-specific rows, per the diseq
 * labels: REG_ACT_CONTROL, MCCIF FIFO, memory priority and
 * timer, power control bits, both syncpoint writes, DV control,
 * WINC CSC coefficients, color and interface control, pin
 * polarity, blend background, CRC control, blend layer, display
 * command option 0 and disp window options.
 */
static void display_t239_dc_init(void)
{
	display_t239_dc_write32(T239_DC_CMD_STATE_ACCESS_OFF, 0U);
	display_t239_dc_latch_general();
	display_t239_dc_latch_all_windows();

	display_t239_dc_write32(T239_DC_CMD_WINDOW_HEADER_OFF,
				T239_DC_WINDOW_A_SELECT | T239_DC_WINDOW_B_SELECT |
				T239_DC_WINDOW_C_SELECT | T239_DC_WINDOW_D_SELECT);
	display_t239_dc_write32(T239_DC_WIN_OPTIONS_OFF, 0U);
	display_t239_dc_latch_all_windows();

	display_t239_dc_write32(T239_DC_CMD_DISPLAY_COMMAND_OFF,
				T239_DC_DISP_CTRL_STOP);
	display_t239_dc_latch_all_windows();
}

/*
 * Timing phase subset. Register set and write order from the
 * diseq timing table, minus the omitted rows: no pixel clock
 * divider write (NX di.c:559 value, and no CAR or PLLD behind
 * it), no pin output enable, no syncpoint increments. Two
 * general latch pairs follow the continuous display command.
 * A third general latch pair in the table is omitted with the
 * syncpoint writes. Values are the provisional geometry and
 * minimums above, not NX porch or sync values.
 */
static void display_t239_dc_timing(void)
{
	display_t239_dc_write32(T239_DC_DISP_TIMING_OPTIONS_OFF, 0U);
	/* REF_TO_SYNC: V 1, H 0. */
	display_t239_dc_write32(T239_DC_DISP_REF_TO_SYNC_OFF, (1U << 16));
	/* SYNC_WIDTH: V 1, H 1. */
	display_t239_dc_write32(T239_DC_DISP_SYNC_WIDTH_OFF, (1U << 16) | 1U);
	/* BACK_PORCH: V 0, H 0. */
	display_t239_dc_write32(T239_DC_DISP_BACK_PORCH_OFF, 0U);
	/* FRONT_PORCH: V 2, H 1. Written before ACTIVE, table order. */
	display_t239_dc_write32(T239_DC_DISP_FRONT_PORCH_OFF, (2U << 16) | 1U);
	/* ACTIVE: V height, H width. */
	display_t239_dc_write32(T239_DC_DISP_ACTIVE_OFF,
				(T239_DISPLAY_HEIGHT << 16) |
				T239_DISPLAY_WIDTH);
	/* SHIFT_CLOCK_OPTIONS: both H qualifiers none. */
	display_t239_dc_write32(T239_DC_DISP_SHIFT_CLK_OPTIONS_OFF,
				BIT(16) | BIT(0));
	/* DATA_ENABLE_OPTIONS: DE select active, normal control. */
	display_t239_dc_write32(T239_DC_DISP_DATA_ENABLE_OPTIONS_OFF,
				1U | (1U << 2));

	display_t239_dc_write32(T239_DC_CMD_DISPLAY_COMMAND_OFF,
				T239_DC_DISP_CTRL_C_DISPLAY);
	display_t239_dc_latch_general();
	display_t239_dc_latch_general();
}

/*
 * Window A pitch phase. Register set and write order from the
 * diseq window A table, minus the NX-specific DISP_WIN_OPTIONS
 * DSI_ENABLE row: this machine has no proven DSI output path, so
 * no DSI enable bit is written. LINE_STRIDE carries the raw
 * byte stride with no UV packing, the single-plane form the
 * mainline dc.c writes for an RGB plane. START_ADDR points at
 * the driver-owned framebuffer above, never an NX carveout.
 * Prescaled horizontal size is in bytes, window size in pixels.
 * The phase ends with the window A latch pair.
 */
static void display_t239_dc_window_a_pitch(void)
{
	display_t239_fb_fill();

	display_t239_dc_write32(T239_DC_CMD_WINDOW_HEADER_OFF,
				T239_DC_WINDOW_A_SELECT);
	display_t239_dc_write32(T239_DC_WIN_OPTIONS_OFF, 0U);
	display_t239_dc_write32(T239_DC_WIN_COLOR_DEPTH_OFF,
				T239_DC_COLOR_DEPTH_B8G8R8A8);
	display_t239_dc_write32(T239_DC_WIN_POSITION_OFF, 0U);
	display_t239_dc_write32(T239_DC_WIN_H_INITIAL_DDA_OFF, 0U);
	display_t239_dc_write32(T239_DC_WIN_V_INITIAL_DDA_OFF, 0U);
	display_t239_dc_write32(T239_DC_WIN_PRESCALED_SIZE_OFF,
				(T239_DISPLAY_HEIGHT << 16) |
				(T239_DISPLAY_WIDTH * 4U));
	display_t239_dc_write32(T239_DC_WIN_DDA_INC_OFF,
				(0x1000U << 16) | 0x1000U);
	display_t239_dc_write32(T239_DC_WIN_SIZE_OFF,
				(T239_DISPLAY_HEIGHT << 16) |
				T239_DISPLAY_WIDTH);
	display_t239_dc_write32(T239_DC_WIN_LINE_STRIDE_OFF,
				T239_DISPLAY_STRIDE);
	display_t239_dc_write32(T239_DC_WIN_BUFFER_CONTROL_OFF,
				T239_DC_BUFFER_CONTROL_HOST);
	display_t239_dc_write32(T239_DC_WINBUF_SURFACE_KIND_OFF,
				T239_DC_SURFACE_KIND_PITCH);
	display_t239_dc_write32(T239_DC_WINBUF_START_ADDR_OFF,
				(u32)(uptr)display_t239_fb);
	display_t239_dc_write32(T239_DC_WINBUF_ADDR_H_OFFSET_OFF, 0U);
	display_t239_dc_write32(T239_DC_WINBUF_ADDR_V_OFFSET_OFF, 0U);
	display_t239_dc_write32(T239_DC_WIN_OPTIONS_OFF, T239_DC_WIN_ENABLE);
	display_t239_dc_write32(T239_DC_CMD_DISPLAY_COMMAND_OFF,
				T239_DC_DISP_CTRL_C_DISPLAY);

	display_t239_dc_write32(T239_DC_CMD_STATE_CONTROL_OFF,
				T239_DC_GENERAL_UPDATE | T239_DC_WIN_A_UPDATE);
	display_t239_dc_write32(T239_DC_CMD_STATE_CONTROL_OFF,
				T239_DC_GENERAL_ACT_REQ | T239_DC_WIN_A_ACT_REQ);
}

/*
 * Counter spin delay. Waits for the given tick count on the
 * architectural counter, with a spin iteration cap as a second
 * bound so a frozen counter still terminates. Used between
 * frame-end status reads so the poll samples about once per
 * millisecond instead of hammering the status register. On an
 * unmapped INT_STATUS (topology1) each read is a rejected
 * transaction, so read count matters for the guest error log.
 */
static void display_t239_delay_ticks(u64 ticks)
{
	u64 start = display_t239_timer_counter();
	u32 spins = 0;

	while (spins < 20000000U)
	{
		if ((display_t239_timer_counter() - start) >= ticks)
			break;
		spins++;
	}
}

/*
 * Frame-end status poll, bounded. Reads DC_CMD_INT_STATUS for
 * the frame end bit (bit 1; position provisional, dc.h
 * FRAME_END_INT, same bit NX polls in di.c display_wait_interrupt).
 * Bounds: 100 ms of architectural counter time, sampled once
 * per millisecond, with a hard cap of 1000 reads. Returns 1
 * when the bit was seen, 0 on timeout. Timeout is not a hang
 * and not a driver failure here: on topology1 no machine model
 * sets this bit, so the caller reports the timeout and boot
 * continues. The dcmodel1 dc239 model does set FRAME_END_INT
 * on scanout (dc239.c:318 in the slopemu dcmodel1 tree), so
 * this timeout claim is scoped to topology1 only.
 */
#define T239_DC_FRAME_END_MAX_READS 1000U

static int display_t239_poll_frame_end(u32 *status_out)
{
	u64 freq = display_t239_timer_freq();
	u64 limit;
	u64 step;
	u64 start;
	u32 status = 0;
	u32 reads = 0;

	if (freq == 0)
		freq = (u64)TEGRA239_TICK_FREQ_HZ;
	limit = freq / 10U; /* 100 ms */
	step = freq / 1000U; /* 1 ms */
	if (step == 0)
		step = 1;
	start = display_t239_timer_counter();

	while (reads < T239_DC_FRAME_END_MAX_READS)
	{
		status = display_t239_dc_read32(T239_DC_CMD_INT_STATUS_OFF);
		reads++;
		if (status & T239_DC_FRAME_END_INT)
			break;
		if ((display_t239_timer_counter() - start) >= limit)
			break;
		display_t239_delay_ticks(step);
	}

	*status_out = status;
	return ((status & T239_DC_FRAME_END_INT) != 0);
}

void display_init_t239(void)
{
	u32 status = 0;

	/* NX order, with absent devices stubbed at their positions. */
	display_t239_stub_pmic();
	display_t239_stub_car();
	display_t239_pmc_io_dpd_off();
	display_t239_stub_gpio_pinmux();
	display_t239_stub_plld();

	display_t239_dc_init();

	/* DSI, panel and MIPI steps sit here in NX order, then the
	 * high speed PLLD step. All absent devices, all no-ops. */
	display_t239_stub_dsi_panel();
	display_t239_stub_plld();

	display_t239_dc_timing();
	display_t239_dc_window_a_pitch();

	uart_t239_send("DC fb=");
	display_t239_print_hex32((u32)(uptr)display_t239_fb);
	uart_t239_putc('\n');

	if (display_t239_poll_frame_end(&status))
	{
		uart_t239_send("DC frame-end status=");
		display_t239_print_hex32(status);
		uart_t239_putc('\n');
	}
	else
	{
		uart_t239_send("DC frame-end-timeout status=");
		display_t239_print_hex32(status);
		uart_t239_putc('\n');
	}
}

/*
 * Minimal UARTA access for stage 1.
 *
 * Base and shift come from bdk/board/tegra239/board_t239.h. The base is
 * PROVISIONAL T234-CROSSCHECK at 0x03100000. The shift 2 is an X1 carry
 * that gives the 4 byte register stride upstream uart_t uses. Register
 * indices below are the unshifted serial_mm indices. THR is index 0.
 * LSR is index 5, which lands at byte offset 0x14 after the shift.
 */
#define T239_UART_THR_OFFSET ((uptr)0x00 << TEGRA239_UART_REGSHIFT)
#define T239_UART_LSR_OFFSET ((uptr)0x05 << TEGRA239_UART_REGSHIFT)
#define T239_UART_LSR_THRE   BIT(5)
#define T239_UART_LSR_DR     BIT(0)

/* Invented FAKE stage 1 bound. Gives up on a stuck transmitter instead
 * of hanging forever if the UART model is absent. */
#define T239_UART_POLL_LIMIT 1000000U

static volatile u32 *uart_t239_reg(uptr offset)
{
	return (volatile u32 *)((uptr)TEGRA239_UART_BASE + offset);
}

void uart_t239_init(u32 baud)
{
	(void)baud;
	/*
	 * Divisor compute needs clock proof. Stage 1 writes no divisor
	 * latch, LCR or FIFO registers. The QEMU serial_mm device ignores
	 * baud. Sending uses polled THRE only until a UART input clock
	 * source is proven for this machine.
	 */
}

void uart_t239_putc(char c)
{
	volatile u32 *thr = uart_t239_reg(T239_UART_THR_OFFSET);
	volatile u32 *lsr = uart_t239_reg(T239_UART_LSR_OFFSET);
	u32 tries = 0;

	while (!(*lsr & T239_UART_LSR_THRE))
	{
		if (++tries >= T239_UART_POLL_LIMIT)
			return;
	}
	*thr = (u32)(u8)c;
}

void uart_t239_send(const char *str)
{
	while (*str)
	{
		uart_t239_putc(*str);
		str++;
	}
}

/*
 * Stage 7 polled receive, one byte per call. Returns -1 when LSR DR
 * is clear. When DR is set the byte comes from offset 0, the RBR and
 * THR shared register slot at shift 2. Reading it clears DR in the
 * serial_mm model. This helper assumes DLAB is 0. uart_t239_init has
 * never set LCR, so offset 0 stays the data register. The receive
 * path shares the stage 1 limits. No divisor, FIFO or interrupt
 * setup runs here.
 */
int uart_t239_try_getc(void)
{
	volatile u32 *rbr = uart_t239_reg(T239_UART_THR_OFFSET);
	volatile u32 *lsr = uart_t239_reg(T239_UART_LSR_OFFSET);

	if (!(*lsr & T239_UART_LSR_DR))
		return (-1);
	return ((int)(*rbr & 0xFFU));
}
