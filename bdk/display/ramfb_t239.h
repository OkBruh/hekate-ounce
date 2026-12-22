/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

#ifndef _RAMFB_T239_H_
#define _RAMFB_T239_H_

#include <utils/types.h>

/*
 * QEMU fw_cfg ramfb display for the t239-memmap virt machine.
 *
 * ramfb is the early boot framebuffer device. QEMU exposes a
 * "etc/ramfb" node in the fw_cfg file directory. Writing a 28 byte
 * config through the fw_cfg DMA interface points the device at a guest
 * physical framebuffer and tells the display UI its geometry. The
 * driver owns one static BSS framebuffer, so no heap allocation runs.
 * Pixel words are 0x00RRGGBB in a u32, which is B, G, R, X in memory
 * and matches DRM_FORMAT_XRGB8888, fourcc 'XR24'.
 */
#define RAMFB_T239_MAX_WIDTH  1920U
#define RAMFB_T239_MAX_HEIGHT 1080U

struct ramfb_t239_info
{
	u32 *fb;
	u32 width;
	u32 height;
	u32 stride; /* bytes per line */
};

/*
 * Configure the ramfb device for a width by height framebuffer and
 * return the framebuffer in info. Returns 0 on success. Negative
 * values mean bad arguments, no fw_cfg file directory, no etc/ramfb
 * node, or a rejected fw_cfg DMA transfer.
 */
int ramfb_t239_init(struct ramfb_t239_info *info, u32 width, u32 height);

#endif
