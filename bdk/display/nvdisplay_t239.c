// SPDX-License-Identifier: GPL-2.0-or-later
#include "nvdisplay_t239.h"
#include <string.h>

/* Map only display pages through the emulator's three-level SMMU ABI. */
static void map_display(void)
{
	u64 *root = (u64 *)(DISP_INST + 0x13000);
	u64 *mid = root + 512;
	u64 *leaf = mid + 512;
	root[DISP_INST >> 30] = (uptr)mid | 1;
	for (u32 i = 0; i < 5; i++)
		mid[((DISP_INST >> 21) & 511) + i] = (uptr)(leaf + i * 512) | 1;
	for (u32 i = 0; i <= 0x12; i++)
		leaf[i] = (DISP_INST + i * 4096) | (i == 0x12 ? 7 : 3);
	for (u32 i = 0; i < (1920 * 1080 * 4 + 4095) / 4096; i++)
		leaf[512 + i] = (DISP_FB + i * 4096) | 3;
	asm volatile("dsb sy" ::: "memory");
	DISP_STREAM = (uptr)root | 1;
}

/* Window 0 uses channel 1. The instance table indexes 16-byte units. */
static void context(u32 handle, u32 address, u32 bytes)
{
	u32 *table = (u32 *)DISP_INST;
	u32 instance = 0x200 + 2 * handle;
	u32 *obj = table + instance * 4;
	table[handle * 2] = handle;
	table[handle * 2 + 1] = (1 << 25) | (instance << 14);
	obj[0] = 3;
	obj[1] = address >> 8;
	obj[3] = (address + bytes - 1) >> 8;
}

int nvdisplay_t239_init(struct nvdisplay_t239_info *info, u32 width, u32 height)
{
	if (width != 1920 || height != 1080 || *(volatile u32 *)0x12000000UL != 0x54325331)
		return -1;
	memset((void *)DISP_INST, 0, 0x1a000);
	map_display();
	context(1, DISP_FB, width * height * 4);
	context(2, DISP_NOTIFY, 4096);
	const u32 core[] = {
		DISP_METHOD(0x1000), 0, /* window 0 owned by head 0 */
		DISP_METHOD(0x200), 0,
	};
	const u32 win[] = {
		DISP_METHOD(0x308), 1 << 4, /* immediate presentation during boot */
		DISP_METHOD(0x21c), 2, DISP_METHOD(0x220), 1 << 12,
		DISP_METHOD(0x224), width | (height << 16),
		DISP_METHOD(0x228), 1 << 4, /* pitch layout */
		DISP_METHOD(0x22c), 0xe6, /* X8R8G8B8 */
		DISP_METHOD(0x230), width * 4 / 64,
		DISP_METHOD(0x33c), 5, /* scan columns from right for the clockwise portrait panel */
		DISP_METHOD(0x240), 1, DISP_METHOD(0x260), 0,
		DISP_METHOD(0x200), 0,
	};
	memcpy((void *)DISP_CORE, core, sizeof(core));
	memcpy((void *)DISP_WIN, win, sizeof(win));
	asm volatile("dsb sy" ::: "memory");
	DISP_REG(0x14) = DISP_INST >> 16;
	DISP_REG(0x10) = 0xb;
	DISP_REG(0xb24) = (DISP_CORE >> 8) | 3;
	DISP_REG(0xb34) = (DISP_WIN >> 8) | 3;
	DISP_REG(0x4e0) = 1;
	DISP_REG(0x70000) = sizeof(core);
	DISP_REG(0x4e4) = 3;
	DISP_WIN_PUT = sizeof(win);
	for (u32 i = 0; i < 100000; i++)
		if (*(volatile u32 *)DISP_NOTIFY & (1U << 30))
		{
			*info = (struct nvdisplay_t239_info){(u32 *)DISP_FB, width, height, width * 4};
			return 0;
		}
	nvdisplay_t239_stop();
	return -1;
}
