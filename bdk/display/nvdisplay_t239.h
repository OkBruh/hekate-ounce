// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <utils/types.h>
#include <board/tegra239/board_t239.h>

#define NVDISPLAY_T239_MAX_WIDTH 1920U
#define NVDISPLAY_T239_MAX_HEIGHT 1080U
struct nvdisplay_t239_info {
	u32 *fb;
	u32 width, height, stride;
};

int nvdisplay_t239_init(struct nvdisplay_t239_info *info, u32 width, u32 height);

/* Physical pages between the Nyx image and the virt FDT. */
#define DISP_INST 0x82000000UL
#define DISP_CORE (DISP_INST + 0x10000)
#define DISP_WIN  (DISP_INST + 0x11000)
#define DISP_NOTIFY (DISP_INST + 0x12000)
#define DISP_FB (DISP_INST + 0x200000)
#define DISP_REG(off) (*(volatile u32 *)(uptr)(TEGRA239_DC_BASE + (off)))
#define DISP_STREAM (*(volatile u64 *)0x12000200UL) /* virt SMMU device 32 */
#define DISP_METHOD(m) ((1U << 18) | (m))
#define DISP_WIN_PUT DISP_REG(0x80000)
#define DISP_WIN_GET DISP_REG(0x80004)

/* Each UPDATE latches the same pitch-linear surface after a dirty copy. */
static inline void nvdisplay_t239_present(void)
{
	volatile u32 *pb = (volatile u32 *)DISP_WIN;
	u32 i = DISP_WIN_GET / 4;
	if (i >= 1020)
	{
		pb[i] = 1U << 29; /* JUMP to byte zero */
		i = 0;
	}
	pb[i++] = DISP_METHOD(0x200);
	pb[i++] = 0;
	asm volatile("dsb sy" ::: "memory");
	DISP_WIN_PUT = i * 4;
}

static inline void nvdisplay_t239_stop(void)
{
	/* Wrap both queues to zero before vi2 binds its own pushbuffers. */
	((volatile u32 *)DISP_WIN)[DISP_WIN_GET / 4] = 1U << 29;
	((volatile u32 *)DISP_CORE)[DISP_REG(0x70004) / 4] = 1U << 29;
	asm volatile("dsb sy" ::: "memory");
	DISP_WIN_PUT = 0;
	DISP_REG(0x70000) = 0;
	DISP_REG(0x4e4) = 0;
	DISP_REG(0x4e0) = 0;
	DISP_REG(0xb34) = DISP_REG(0xb24) = 0;
	DISP_REG(0x10) = DISP_REG(0x14) = 0;
	DISP_STREAM = 0;
	asm volatile("dsb sy" ::: "memory");
}
