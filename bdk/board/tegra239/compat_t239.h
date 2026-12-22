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

#ifndef _COMPAT_T239_H_
#define _COMPAT_T239_H_

/*
 * Runtime support for the upstream hekate gfx, tui and logos code on
 * BOARD=tegra239. The declarations for the shim functions themselves
 * live in compat/bdk.h, which shadows bdk/bdk.h for those sources only.
 *
 * t239_compat_init sets the default hekate_config fields and clears the
 * input queue. Call it once before the first tui_do_menu call.
 */
void t239_compat_init(void);

#endif
