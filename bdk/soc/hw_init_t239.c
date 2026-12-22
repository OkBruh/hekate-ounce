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

#include <soc/hw_init_t239.h>
#include <board/tegra239/board_t239.h>

/*
 * Stage 1 hardware init for BOARD=tegra239. Trimmed replacement for
 * upstream hw_init() in bdk/soc/hw_init.c. Upstream hw_init programs
 * T210 CAR clocks, PMIC rails, pinmux, I2C, DRAM training and BPMP MMU
 * state. None of that runs here. This file owns the stage 1 stubs plus
 * the PL011 UART at TEGRA239_UART_BASE. Display bring-up lives in
 * bdk/display/ramfb_t239.c and bdk/display/gui_t239.c.
 *
 * The old DC window A driver is retired. The t239-memmap virt machine
 * implements the DC window at 0x13800000 as t239_nvdisplay, which
 * needs the full RM pushbuffer and channel stack, not raw DC registers.
 * Display output now goes through the fw_cfg ramfb device instead.
 */

void hw_init_t239(void)
{
	uart_t239_init(115200);
	sdram_init_t239();
	minerva_init_t239();
	bpmp_init_t239();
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
 * Minimal PL011 UART access for the t239-memmap virt machine.
 *
 * TEGRA239_UART_BASE is VIRT_UART0 at 0x09000000. Register offsets are
 * the ARM PL011 ones: DR 0x00, FR 0x18, CR 0x30. FR bit 5 (TXFF) set
 * means the transmit FIFO is full, bit 4 (RXFE) set means the receive
 * FIFO is empty. Sends poll TXFF with a bound so a missing model cannot
 * hang boot. Receive returns -1 when RXFE is set.
 *
 * uart_t239_init enables the UART, transmitter and receiver in CR. It
 * writes no divisor: QEMU's PL011 ignores baud, and the Tegra239 UART
 * input clock is not proven here.
 */
#define T239_PL011_DR_OFF    0x00U
#define T239_PL011_FR_OFF    0x18U
#define T239_PL011_CR_OFF    0x30U
#define T239_PL011_FR_TXFF   BIT(5)
#define T239_PL011_FR_RXFE   BIT(4)
#define T239_PL011_CR_UARTEN BIT(0)
#define T239_PL011_CR_TXE    BIT(8)
#define T239_PL011_CR_RXE    BIT(9)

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
	*uart_t239_reg(T239_PL011_CR_OFF) =
		T239_PL011_CR_UARTEN | T239_PL011_CR_TXE | T239_PL011_CR_RXE;
}

void uart_t239_putc(char c)
{
	volatile u32 *fr = uart_t239_reg(T239_PL011_FR_OFF);
	volatile u32 *dr = uart_t239_reg(T239_PL011_DR_OFF);
	u32 tries = 0;

	while (*fr & T239_PL011_FR_TXFF)
	{
		if (++tries >= T239_UART_POLL_LIMIT)
			return;
	}
	*dr = (u32)(u8)c;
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
 * Polled receive, one byte per call. Returns -1 while FR RXFE is set.
 * Reading DR clears the receive FIFO entry in the PL011 model. No
 * interrupt, FIFO trigger or baud programming runs here.
 */
int uart_t239_try_getc(void)
{
	volatile u32 *fr = uart_t239_reg(T239_PL011_FR_OFF);
	volatile u32 *dr = uart_t239_reg(T239_PL011_DR_OFF);

	if (*fr & T239_PL011_FR_RXFE)
		return (-1);
	return ((int)(*dr & 0xFFU));
}
