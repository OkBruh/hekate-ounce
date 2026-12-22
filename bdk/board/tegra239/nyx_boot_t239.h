/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _NYX_BOOT_T239_H_
#define _NYX_BOOT_T239_H_

#include <utils/types.h>

/*
 * Small handoff record between hekate and the Nyx payload. hekate
 * configures NVDisplay once and writes the framebuffer address here before
 * jumping to Nyx. Nyx reads it in compat_nyx.c to find the visible
 * framebuffer for native landscape updates.
 */
#define T239_MAILBOX_ADDR  0x8FF00000U
#define T239_PROFILE_ADDR  (T239_MAILBOX_ADDR + 0x20U)
#define T239_MAILBOX_MAGIC 0x32334D54U /* "TM32" */

typedef struct _t239_mailbox_t
{
	volatile u32 magic;
	volatile u32 width;
	volatile u32 height;
	volatile u32 ram_gib;
	volatile u64 fb;
} t239_mailbox_t;

#endif
