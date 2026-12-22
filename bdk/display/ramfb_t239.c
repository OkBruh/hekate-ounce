/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

/*
 * fw_cfg ramfb driver for BOARD=tegra239.
 *
 * The virt machine creates fw_cfg with a DMA window at
 * TEGRA239_FW_CFG_BASE. All fw_cfg fields are big endian:
 *
 *   control register +0: selector key and control bits,
 *   data register +8: 8 bytes wide, unused here,
 *   DMA register +0x10: 8 byte write of the big endian descriptor
 *   address.
 *
 * A DMA descriptor is 16 bytes: be32 control, be32 length, be64 guest
 * address. Control bits 15:0 select read (0x02), select (0x08) or
 * write (0x10); bits 31:16 carry the selector key. QEMU writes the
 * control word back to guest memory when the transfer finishes, zero
 * on success or 0x01 (ERROR) on failure.
 *
 * Init reads the file directory (key 0x19, 4096 bytes), finds the
 * "etc/ramfb" node and writes one 28 byte config to its selector key:
 * be64 framebuffer address, be32 fourcc, be32 flags, be32 width, be32
 * height, be32 stride. That write triggers QEMU's ramfb setup, which
 * maps the guest framebuffer as the scanout surface.
 */

#include <display/ramfb_t239.h>
#include <board/tegra239/board_t239.h>

#define T239_FW_CFG_DMA_OFF        0x10U
#define T239_FW_CFG_FILE_DIR       0x19U
#define T239_FW_CFG_DMA_CTL_ERROR  0x01U
#define T239_FW_CFG_DMA_CTL_READ   0x02U
#define T239_FW_CFG_DMA_CTL_SELECT 0x08U
#define T239_FW_CFG_DMA_CTL_WRITE  0x10U
#define T239_FW_CFG_DIR_BYTES      4096U
#define T239_FW_CFG_FILE_ENTRY     64U
#define T239_FW_CFG_FILE_NAME_MAX  56U
/* DRM_FORMAT_XRGB8888, fourcc 'XR24'. */
#define T239_RAMFB_FOURCC_XRGB8888 0x34325258U
#define T239_RAMFB_CFG_BYTES       28U

#define T239_FW_CFG_POLL_LIMIT     1000000U

static __attribute__((aligned(8))) u8 ramfb_dma_desc[16];
static __attribute__((aligned(8))) u8 ramfb_file_dir[T239_FW_CFG_DIR_BYTES];
static __attribute__((aligned(4096)))
	u32 ramfb_framebuffer[RAMFB_T239_MAX_WIDTH * RAMFB_T239_MAX_HEIGHT];

static void ramfb_put_be32(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 24);
	p[1] = (u8)(v >> 16);
	p[2] = (u8)(v >> 8);
	p[3] = (u8)v;
}

static void ramfb_put_be64(u8 *p, u64 v)
{
	ramfb_put_be32(p, (u32)(v >> 32));
	ramfb_put_be32(p + 4U, (u32)v);
}

static u16 ramfb_get_be16(const u8 *p)
{
	return (u16)(((u16)p[0] << 8) | (u16)p[1]);
}

static u32 ramfb_get_be32(const u8 *p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) |
	       ((u32)p[2] << 8) | (u32)p[3];
}

/*
 * Run one fw_cfg DMA transfer. select is the fw_cfg key, write selects
 * the direction. buf must be identity mapped guest memory (the image
 * runs with the MMU off) and len the exact byte count. Returns 0 on
 * success, -1 on a DMA error or a poll timeout.
 */
static int ramfb_fw_cfg_dma(u16 select, int write, void *buf, u32 len)
{
	volatile u64 *dma_reg =
		(volatile u64 *)((uptr)TEGRA239_FW_CFG_BASE + T239_FW_CFG_DMA_OFF);
	volatile u32 *desc_control = (volatile u32 *)(void *)ramfb_dma_desc;
	u32 control = ((u32)select << 16) | T239_FW_CFG_DMA_CTL_SELECT |
		      (write ? T239_FW_CFG_DMA_CTL_WRITE : T239_FW_CFG_DMA_CTL_READ);
	u32 status = 0;
	u32 tries = 0;

	ramfb_put_be32(ramfb_dma_desc + 0U, control);
	ramfb_put_be32(ramfb_dma_desc + 4U, len);
	ramfb_put_be64(ramfb_dma_desc + 8U, (u64)(uptr)buf);
	__asm__ volatile("dsb sy" ::: "memory");

	/* The DMA register is DEVICE_BIG_ENDIAN, so the little endian
	 * guest stores the byte swapped descriptor address. */
	*dma_reg = __builtin_bswap64((u64)(uptr)ramfb_dma_desc);
	__asm__ volatile("dsb sy" ::: "memory");

	/* QEMU writes the completion status back into the descriptor
	 * control word, big endian. Zero means done, bit 0 means error. */
	for (;;)
	{
		status = __builtin_bswap32(*desc_control);
		if (status == 0)
			return (0);
		if (status & T239_FW_CFG_DMA_CTL_ERROR)
			return (-1);
		if (++tries >= T239_FW_CFG_POLL_LIMIT)
			return (-1);
	}
}

static int ramfb_name_equals(const u8 *name, const char *want)
{
	u32 i;

	for (i = 0; i < T239_FW_CFG_FILE_NAME_MAX; i++)
	{
		u8 a = name[i];
		u8 b = (u8)want[i];

		if (a != b)
			return (0);
		if (a == 0)
			return (1);
	}
	return (0);
}

/* Return the fw_cfg selector key for a file node, or -1. */
static int ramfb_find_file(const char *name)
{
	u32 count;
	u32 max_entries = (T239_FW_CFG_DIR_BYTES - 4U) / T239_FW_CFG_FILE_ENTRY;
	u32 i;

	if (ramfb_fw_cfg_dma(T239_FW_CFG_FILE_DIR, 0, ramfb_file_dir,
			     T239_FW_CFG_DIR_BYTES) != 0)
		return (-1);

	count = ramfb_get_be32(ramfb_file_dir);
	if (count > max_entries)
		count = max_entries;

	for (i = 0; i < count; i++)
	{
		const u8 *entry = ramfb_file_dir + 4U +
				  i * T239_FW_CFG_FILE_ENTRY;
		const u8 *entry_name = entry + 8U;
		u16 select = ramfb_get_be16(entry + 4U);

		if (ramfb_name_equals(entry_name, name))
			return ((int)select);
	}
	return (-1);
}

int ramfb_t239_init(struct ramfb_t239_info *info, u32 width, u32 height)
{
	u8 cfg[T239_RAMFB_CFG_BYTES];
	u32 stride;
	int key;

	if (info == NULL || width < 16U || width > RAMFB_T239_MAX_WIDTH ||
	    height < 16U || height > RAMFB_T239_MAX_HEIGHT)
		return (-1);

	key = ramfb_find_file("etc/ramfb");
	if (key < 0)
		return (-2);

	stride = width * 4U;
	ramfb_put_be64(cfg + 0U, (u64)(uptr)ramfb_framebuffer);
	ramfb_put_be32(cfg + 8U, T239_RAMFB_FOURCC_XRGB8888);
	ramfb_put_be32(cfg + 12U, 0U);
	ramfb_put_be32(cfg + 16U, width);
	ramfb_put_be32(cfg + 20U, height);
	ramfb_put_be32(cfg + 24U, stride);

	if (ramfb_fw_cfg_dma((u16)key, 1, cfg, T239_RAMFB_CFG_BYTES) != 0)
		return (-3);

	info->fb = ramfb_framebuffer;
	info->width = width;
	info->height = height;
	info->stride = stride;
	return (0);
}
