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
 * TODO stage 4. Stand-in for upstream display_init() in bdk/display/di.c.
 * The board header sets TEGRA239_HAS_DISPLAY to 0 for our machine today.
 * Stage 1 is headless UART only.
 */
void display_init_t239(void)
{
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
