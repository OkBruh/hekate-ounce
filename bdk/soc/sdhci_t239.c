/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 */

/*
 * Stage 2 polled PIO SDHCI backend for the slopemu tegra239 machine.
 * SDMMC4 at 0x03460000 is a generic-sdhci instance and the card on
 * its sd-bus is an eMMC. Register offsets and bits below are the
 * generic-sdhci model offsets. They prove nothing about Tegra239
 * hardware. The init step order and the command codes follow the
 * proven slopemu sdinit, sdcmd and sdread payloads.
 *
 * Init order. CAPAB gate, SWRST all, PWRCON 0x0f, LED set, CLKCON
 * internal clock stable, CLKCON SD clock on, NORINTSTSEN for
 * command complete, transfer complete and buffer read ready,
 * CMD0, CMD1 OCR loop, CMD2 CID, CMD3 RCA 1, CMD7 select, then
 * CMD6 partition access for this machine and image pair. See the
 * CMD6 comment in the init function.
 * No CMD8 and no CMD9. CMD8 is SEND_EXT_CSD on the eMMC model
 * and is illegal in idle state. CMD9 is not needed to read blocks.
 *
 * Reads use CMD17, one 512 byte block per command. No CMD18.
 * Each poll is bounded. A timeout returns an error to the caller.
 */

#include <soc/sdhci_t239.h>
#include <board/tegra239/board_t239.h>

/* SDMMC4 base. Proven machine window, see board_t239.h. */
#define SDHCI_BASE TEGRA239_SDMMC4_BASE

/* Generic-sdhci register offsets. Model only. */
#define REG_BLKSIZE   0x04U
#define REG_BLKCNT    0x06U
#define REG_ARGUMENT  0x08U
#define REG_TRNMOD    0x0CU
#define REG_CMDREG    0x0EU
#define REG_RSPREG0   0x10U
#define REG_RSPREG1   0x14U
#define REG_RSPREG2   0x18U
#define REG_RSPREG3   0x1CU
#define REG_BDATA     0x20U
#define REG_HOSTCTL   0x28U
#define REG_PWRCON    0x29U
#define REG_CLKCON    0x2CU
#define REG_SWRST     0x2FU
#define REG_NORINTSTS 0x30U
#define REG_NORINTSTSEN 0x34U
#define REG_CAPAB_LO  0x40U

#define NIS_CMDCMP 0x0001U
#define NIS_TRSCMP 0x0002U
#define NIS_RBUFRDY 0x0020U
#define NIS_ALL_DATA (NIS_CMDCMP | NIS_TRSCMP | NIS_RBUFRDY)

#define NISEN_CMDCMP 0x0001U
#define NISEN_TRSCMP 0x0002U
#define NISEN_RBUFRDY 0x0020U

#define TRNMOD_BLK_CNT_EN 0x0002U
#define TRNMOD_READ 0x0010U

#define CMD_RSP_NONE 0U
#define CMD_RSP_R2 1U
#define CMD_RSP_R48 2U
#define CMD_DATA_PRESENT 0x0020U

#define POLL_TIMEOUT 100000U
#define OCR_TRIES 100U
#define CMD1_ARG 0x40ff8000U
#define OCR_READY 0x80000000U
#define RCA_VALUE 1U

static u8 rd8(u32 off)
{
	return *(volatile u8 *)(uptr)(SDHCI_BASE + off);
}

static u16 rd16(u32 off)
{
	return *(volatile u16 *)(uptr)(SDHCI_BASE + off);
}

static u32 rd32(u32 off)
{
	return *(volatile u32 *)(uptr)(SDHCI_BASE + off);
}

static void wr8(u32 off, u8 value)
{
	*(volatile u8 *)(uptr)(SDHCI_BASE + off) = value;
}

static void wr16(u32 off, u16 value)
{
	*(volatile u16 *)(uptr)(SDHCI_BASE + off) = value;
}

static void wr32(u32 off, u32 value)
{
	*(volatile u32 *)(uptr)(SDHCI_BASE + off) = value;
}

/* Bounded poll on one byte register mask. Returns 0 on match. */
static int poll8(u32 off, u8 mask, int want_set)
{
	u32 i;

	for (i = 0; i < POLL_TIMEOUT; i++)
	{
		u8 value = rd8(off);

		if (want_set)
		{
			if ((value & mask) == mask)
				return 0;
		}
		else if ((value & mask) == 0)
			return 0;
	}
	return -1;
}

/* Bounded poll on one halfword register mask. Returns 0 on match. */
static int poll16(u32 off, u16 mask, int want_set)
{
	u32 i;

	for (i = 0; i < POLL_TIMEOUT; i++)
	{
		u16 value = rd16(off);

		if (want_set)
		{
			if ((value & mask) == mask)
				return 0;
		}
		else if ((value & mask) == 0)
			return 0;
	}
	return -1;
}

/*
 * Issue one command and poll command complete. Argument goes to
 * 0x08, transfer mode halfword to 0x0C, then the command register
 * halfword to 0x0E. The write at 0x0E covers the top byte of the
 * word at 0x0C and triggers the send in the model. Stale status
 * bits clear first. rsp0_out may be NULL.
 */
static int send_cmd(u32 index, u32 arg, u32 rsp_bits, u16 trnmod, u32 *rsp0_out)
{
	u32 i;

	wr16(REG_NORINTSTS, (u16)NIS_ALL_DATA);
	wr32(REG_ARGUMENT, arg);
	wr16(REG_TRNMOD, trnmod);
	wr16(REG_CMDREG, (u16)((index << 8) | (trnmod != 0 ? CMD_DATA_PRESENT : 0U) | rsp_bits));

	for (i = 0; i < POLL_TIMEOUT; i++)
	{
		if ((rd16(REG_NORINTSTS) & NIS_CMDCMP) != 0)
		{
			if (rsp0_out != NULL)
				*rsp0_out = rd32(REG_RSPREG0);
			return 0;
		}
	}
	return -1;
}

int sdhci_t239_storage_init_mmc(sdhci_t239_storage_t *storage)
{
	u32 i;
	u32 rsp0;
	int ocr_ready;

	if (storage == NULL)
		return -1;

	storage->initialized = 0;
	storage->has_sector_access = 0;
	storage->rca = 0;

	/* CAPAB gate. Zero means no register block answered. */
	{
		u32 capab = 0;

		for (i = 0; i < POLL_TIMEOUT; i++)
		{
			capab = rd32(REG_CAPAB_LO);
			if (capab != 0)
				break;
		}
		if (capab == 0)
			return -1;
	}

	/* SWRST all, then poll the bit clear. */
	wr8(REG_SWRST, 0x01U);
	if (poll8(REG_SWRST, 0x01U, 0) != 0)
		return -1;

	/* PWRCON power on plus voltage 7, value 0x0f. */
	wr8(REG_PWRCON, 0x0fU);
	if (poll8(REG_PWRCON, 0x01U, 1) != 0)
		return -1;

	/* LED bit in HOSTCTL. Same step as sdinit. */
	{
		u8 hostctl = rd8(REG_HOSTCTL);

		wr8(REG_HOSTCTL, (u8)(hostctl | 0x01U));
		if (poll8(REG_HOSTCTL, 0x01U, 1) != 0)
			return -1;
	}

	/* CLKCON internal clock on, SD clock off, poll stable. */
	{
		u16 clkcon = rd16(REG_CLKCON);

		wr16(REG_CLKCON, (u16)((clkcon & ~0x0004U) | 0x0001U));
		if (poll16(REG_CLKCON, 0x0002U, 1) != 0)
			return -1;
	}

	/* CLKCON SD clock on, poll the full on mask 0x07. */
	{
		u16 clkcon = rd16(REG_CLKCON);

		wr16(REG_CLKCON, (u16)(clkcon | 0x0004U));
		if (poll16(REG_CLKCON, 0x0007U, 1) != 0)
			return -1;
	}

	/* Enable the three status bits the polls below need. */
	wr16(REG_NORINTSTSEN, (u16)(NISEN_CMDCMP | NISEN_TRSCMP | NISEN_RBUFRDY));
	if (poll16(REG_NORINTSTSEN, (u16)(NISEN_CMDCMP | NISEN_TRSCMP | NISEN_RBUFRDY), 1) != 0)
		return -1;

	/* CMD0 GO_IDLE_STATE, no response. */
	if (send_cmd(0, 0, CMD_RSP_NONE, 0, NULL) != 0)
		return -1;

	/*
	 * CMD1 SEND_OP_COND loop for eMMC. Poll OCR ready bit 31.
	 * Keep the ready OCR word. Bit 30 is CARD_CAPACITY. Clear
	 * means standard capacity addressing, so CMD17 arguments
	 * are byte addresses. Set means block addressing. The
	 * model clears bit 30 for this image size, so block 1
	 * needs argument 512, not 1. Sector 0 hid this in the
	 * first smoke, which passed block 0 and failed the GPT
	 * header signature at block 1.
	 */
	ocr_ready = 0;
	rsp0 = 0;
	for (i = 0; i < OCR_TRIES; i++)
	{
		if (send_cmd(1, CMD1_ARG, CMD_RSP_R48, 0, &rsp0) != 0)
			return -1;
		if ((rsp0 & OCR_READY) != 0)
		{
			ocr_ready = 1;
			break;
		}
	}
	if (!ocr_ready)
		return -1;
	storage->has_sector_access = (rsp0 & 0x40000000U) != 0;

	/*
	 * CMD2 ALL_SEND_CID, 136 bit response. rspreg0 can hold the
	 * stale CMD1 OCR word on failure, so the gate reads rspreg1
	 * to rspreg3, as the proven payloads do.
	 */
	if (send_cmd(2, 0, CMD_RSP_R2, 0, NULL) != 0)
		return -1;
	if ((rd32(REG_RSPREG1) | rd32(REG_RSPREG2) | rd32(REG_RSPREG3)) == 0)
		return -1;

	/*
	 * CMD3 SET_RELATIVE_ADDR for eMMC. RCA 1 in bits 31 to 16.
	 * Expected R1 is model fixed at 0x500 here. Command
	 * complete alone cannot detect a failed CMD3 in the model.
	 */
	if (send_cmd(3, RCA_VALUE << 16, CMD_RSP_R48, 0, &rsp0) != 0)
		return -1;
	if (rsp0 != 0x00000500U)
		return -1;
	storage->rca = RCA_VALUE;

	/*
	 * CMD7 select, argument RCA 1. Expected R1 is model fixed
	 * at 0x700 here, READY_FOR_DATA plus standby state.
	 */
	if (send_cmd(7, RCA_VALUE << 16, CMD_RSP_R48, 0, &rsp0) != 0)
		return -1;
	if (rsp0 != 0x00000700U)
		return -1;

	/*
	 * CMD6 SWITCH, write byte to EXT_CSD_PART_CONFIG index 179,
	 * partition access value 1. Fix for this machine and image
	 * pair. The machine sets eMMC boot-partition-size 0x400000
	 * and boot-config 0x08, access 0. In the QEMU sd model the
	 * default access adds twice the boot partition size, 8MiB,
	 * to every block address. The fake NAND image from
	 * make_fake_nand.py has no boot prefix. Its GPT starts at
	 * image block 0. Access 1 maps to offset 0 in that model,
	 * so card block 0 reads image block 0 here. Arg layout is
	 * access mode 3 in bits 25 to 24, index 179 in bits 23 to
	 * 16, value 1 in bits 15 to 8, which is 0x03b30100.
	 * Expected R1 is the model word for transfer state, 0x900.
	 * First smoke without this step printed GPT FAIL mbr-sig.
	 */
	if (send_cmd(6, 0x03b30100U, 3U, 0, &rsp0) != 0)
		return -1;
	if (rsp0 != 0x00000900U)
		return -1;

	storage->initialized = 1;
	return 0;
}

/*
 * Read num_sectors 512 byte blocks starting at sector, one CMD17
 * per block, programmed IO through BDATA at 0x20. For each block
 * the poll order is command complete in send_cmd, then buffer
 * read ready, drain 128 words, then transfer complete.
 */
int sdhci_t239_storage_read(sdhci_t239_storage_t *storage, u32 sector, u32 num_sectors, void *buf)
{
	u32 s;
	u32 *words;

	if (storage == NULL || buf == NULL || !storage->initialized)
		return -1;

	words = (u32 *)buf;

	for (s = 0; s < num_sectors; s++)
	{
		u32 w;
		u32 arg;

		wr16(REG_BLKSIZE, (u16)SDHCI_T239_BLOCKSIZE);
		wr16(REG_BLKCNT, 1U);

		/* Byte address unless OCR bit 30 selected block addressing. */
		arg = storage->has_sector_access ? (sector + s)
		                                 : ((sector + s) * SDHCI_T239_BLOCKSIZE);
		if (send_cmd(17, arg, CMD_RSP_R48,
			     (u16)(TRNMOD_READ | TRNMOD_BLK_CNT_EN), NULL) != 0)
			return -1;

		if (poll16(REG_NORINTSTS, (u16)NIS_RBUFRDY, 1) != 0)
			return -1;

		for (w = 0; w < SDHCI_T239_BLOCKSIZE / 4U; w++)
			words[s * (SDHCI_T239_BLOCKSIZE / 4U) + w] = rd32(REG_BDATA);

		if (poll16(REG_NORINTSTS, (u16)NIS_TRSCMP, 1) != 0)
			return -1;
	}
	return 0;
}

/*
 * Partition 0 only. Upstream set_mmc_partition switches eMMC
 * hardware partitions with CMD6. Stage 2 reads the user area
 * only, so any other partition number is an error.
 */
int sdhci_t239_storage_set_mmc_partition(sdhci_t239_storage_t *storage, u32 partition)
{
	if (storage == NULL || !storage->initialized)
		return -1;
	return partition == 0 ? 0 : -1;
}

/* Upstream end goes back to idle state with CMD0. */
int sdhci_t239_storage_end(sdhci_t239_storage_t *storage)
{
	if (storage == NULL || !storage->initialized)
		return -1;

	if (send_cmd(0, 0, CMD_RSP_NONE, 0, NULL) != 0)
		return -1;

	storage->initialized = 0;
	storage->has_sector_access = 0;
	storage->rca = 0;
	return 0;
}
