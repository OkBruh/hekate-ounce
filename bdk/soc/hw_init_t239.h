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

#ifndef _HW_INIT_T239_H_
#define _HW_INIT_T239_H_

#include <utils/types.h>

/*
 * Stage 1 hardware entry points for BOARD=tegra239.
 *
 * These are new t239 names. They stand in for upstream functions in files
 * this stage does not link. Only calls made by retained stage 1 code get a
 * stub here. See hw_init_t239.c for the mapping and the TODO reason for
 * each stub.
 */
void hw_init_t239(void);
void sdram_init_t239(void);
void minerva_init_t239(void);
void bpmp_init_t239(void);
void display_init_t239(void);

/* Minimal polled UART on the board header UARTA base. See hw_init_t239.c. */
void uart_t239_init(u32 baud);
void uart_t239_putc(char c);
void uart_t239_send(const char *str);
/* Stage 7 polled receive. Returns the next byte 0 to 255, or -1 when the
 * UART receiver has no data ready. See hw_init_t239.c. */
int uart_t239_try_getc(void);

#endif
