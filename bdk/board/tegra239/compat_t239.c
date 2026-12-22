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

/*
 * Runtime shim for the upstream hekate gfx, tui and logos sources on
 * BOARD=tegra239.
 *
 * Provides what bdk/mem/heap.c, bdk/utils/btn.c, bdk/soc/timer.c,
 * bdk/display/di.c and bdk/power/max17050.c would provide on T210, plus
 * a byte safe memset/memcpy. SCTLR_EL1.A is enabled at reset and GCC
 * keeps merging adjacent zero stores into unaligned wide stores, so
 * memset only emits 8 byte stores on 8 byte aligned addresses and
 * memcpy copies bytes.
 *
 * Input comes from two sources and is delivered to upstream btn_wait()
 * as discrete button events:
 *   t239_virtual_input: host arrows or dpad map to VOL_UP/VOL_DOWN,
 *   A or Plus map to POWER. Only press edges enqueue, so a held key
 *   does not repeat.
 *   PL011 UART: w/k previous, s/j next, CR/LF/space select. Each byte
 *   enqueues one event.
 * Rendering can take longer than a short key pulse, so events are
 * queued rather than sampled by upstream btn_wait().
 */

#include <stddef.h>

#include <board/tegra239/compat_t239.h>
#include <board/tegra239/board_t239.h>
#include <soc/hw_init_t239.h>
#include <utils/btn.h>

#include "../../../bootloader/config.h"

hekate_config h_cfg;

/* ------------------------------------------------------------------ */
/* Freestanding memory helpers                                        */

void *memset(void *dst, int c, size_t n)
{
	u8 *p = (u8 *)dst;
	u8 v = (u8)c;
	u64 pattern;
	uptr addr;
	size_t lead;

	if (n == 0)
		return (dst);

	/* Align to 8 bytes first so the wide stores never fault with
	 * SCTLR_EL1.A set. */
	lead = (size_t)((8U - ((uptr)p & 7U)) & 7U);
	if (lead > n)
		lead = n;
	while (lead-- != 0)
		*p++ = v;

	n -= (size_t)((uptr)p - (uptr)dst);
	pattern = (u64)v;
	pattern |= pattern << 8;
	pattern |= pattern << 16;
	pattern |= pattern << 32;

	addr = (uptr)p;
	while (n >= 8U)
	{
		*(volatile u64 *)addr = pattern;
		addr += 8U;
		n -= 8U;
	}
	p = (u8 *)addr;
	while (n-- != 0)
		*p++ = v;

	return (dst);
}

void *memcpy(void *dst, const void *src, size_t n)
{
	u8 *d = (u8 *)dst;
	const u8 *s = (const u8 *)src;

	/* Byte loop: source buffers can be unaligned (BLZ footers sit at
	 * the tail of a u8 array and are 4 byte aligned at best). */
	while (n-- != 0)
		*d++ = *s++;

	return (dst);
}

/* ------------------------------------------------------------------ */
/* Static heap                                                        */

/* Upstream menu, logo and BLZ callers need a handful of KiB. A 128KiB
 * arena with a first fit free list covers every menu allocation and
 * lets nested menus free and reallocate without leaking. */
#define COMPAT_HEAP_ARENA_SIZE (128U * 1024U)

typedef struct compat_heap_block
{
	u32 size;
	u32 free;
} compat_heap_block_t;

static __attribute__((aligned(8))) u8 compat_heap_arena[COMPAT_HEAP_ARENA_SIZE];
static u32 compat_heap_ready;

static void compat_heap_init(void)
{
	compat_heap_block_t *first = (compat_heap_block_t *)compat_heap_arena;

	first->size = COMPAT_HEAP_ARENA_SIZE - sizeof(compat_heap_block_t);
	first->free = 1;
	compat_heap_ready = 1;
}

void *malloc(size_t size)
{
	compat_heap_block_t *blk;
	u8 *cursor;
	u8 *end;
	u32 need;

	if (!compat_heap_ready)
		compat_heap_init();
	if (size == 0)
		size = 1;
	need = (u32)ALIGN(size, 8U);

	cursor = compat_heap_arena;
	end = compat_heap_arena + COMPAT_HEAP_ARENA_SIZE;
	while (cursor < end)
	{
		blk = (compat_heap_block_t *)cursor;
		if (blk->free && blk->size >= need)
		{
			/* Split when the remainder can hold a header and at
			 * least 8 usable bytes. */
			if (blk->size >= need + sizeof(compat_heap_block_t) + 8U)
			{
				compat_heap_block_t *next =
					(compat_heap_block_t *)((u8 *)blk +
						sizeof(compat_heap_block_t) + need);

				next->size = blk->size - need -
					     sizeof(compat_heap_block_t);
				next->free = 1;
				blk->size = need;
			}
			blk->free = 0;
			return ((u8 *)blk + sizeof(compat_heap_block_t));
		}
		cursor += sizeof(compat_heap_block_t) + blk->size;
	}
	return (NULL);
}

void *zalloc(size_t size)
{
	void *ptr = malloc(size);

	if (ptr != NULL)
		memset(ptr, 0, size);
	return (ptr);
}

void free(void *ptr)
{
	compat_heap_block_t *blk;
	u8 *arena_end = compat_heap_arena + COMPAT_HEAP_ARENA_SIZE;
	u8 *next;

	if (ptr == NULL)
		return;
	blk = (compat_heap_block_t *)((u8 *)ptr - sizeof(compat_heap_block_t));
	blk->free = 1;

	/* Coalesce forward with every adjacent free block. */
	for (;;)
	{
		next = (u8 *)blk + sizeof(compat_heap_block_t) + blk->size;
		if (next >= arena_end)
			break;
		{
			compat_heap_block_t *nb = (compat_heap_block_t *)next;

			if (nb->free)
			{
				blk->size += sizeof(compat_heap_block_t) + nb->size;
				continue;
			}
		}
		break;
	}
}

/* ------------------------------------------------------------------ */
/* Generic timer and sleeps                                           */

static u64 compat_cntfrq(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(value));
	if (value == 0)
		value = TEGRA239_TICK_FREQ_HZ;
	return (value);
}

static u64 compat_counter(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntpct_el0" : "=r"(value));
	return (value);
}

static u64 compat_boot_counter;
static int compat_boot_set;

static u64 compat_elapsed_ticks(void)
{
	u64 now = compat_counter();

	if (!compat_boot_set)
	{
		compat_boot_counter = now;
		compat_boot_set = 1;
	}
	return (now - compat_boot_counter);
}

static u64 compat_now_us(void)
{
	u64 freq = compat_cntfrq();
	u64 elapsed = compat_elapsed_ticks();

	return ((elapsed / freq) * 1000000ULL) +
	       (((elapsed % freq) * 1000000ULL) / freq);
}

u32 get_tmr_s(void)
{
	return ((u32)(compat_elapsed_ticks() / compat_cntfrq()));
}

u32 get_tmr_ms(void)
{
	u64 freq = compat_cntfrq();
	u64 elapsed = compat_elapsed_ticks();

	return ((u32)((elapsed / freq) * 1000ULL +
		      (((elapsed % freq) * 1000ULL) / freq)));
}

u32 get_tmr_us(void)
{
	return ((u32)compat_now_us());
}

static void compat_sleep_ticks(u64 ticks)
{
	u64 start = compat_counter();

	while ((compat_counter() - start) < ticks)
	{
	}
}

void usleep(u32 us)
{
	u64 ticks = ((u64)us * compat_cntfrq()) / 1000000ULL;

	compat_sleep_ticks(ticks);
}

void msleep(u32 ms)
{
	u64 ticks = ((u64)ms * compat_cntfrq()) / 1000ULL;

	compat_sleep_ticks(ticks);
}

/* ------------------------------------------------------------------ */
/* Display and battery stubs                                          */

void display_backlight_brightness(u32 brightness, u32 step_delay)
{
	/* No backlight controller on the tegra239 machine. ramfb is always
	 * lit, so tui_do_menu's brightness call has nothing to program. */
	(void)brightness;
	(void)step_delay;
}

int max17050_get_property(enum MAX17050_reg reg, int *value)
{
	/* No MAX17050 model. Report a full idle pack: 100.0%, 4200 mV,
	 * 0 mA. tui_sbar draws these values in the status bar. */
	if (value != NULL)
	{
		switch (reg)
		{
		case MAX17050_RepSOC:
			*value = (100 << 8);
			break;
		case MAX17050_VCELL:
		case MAX17050_AvgVCELL:
			*value = 4200;
			break;
		case MAX17050_Current:
		case MAX17050_AvgCurrent:
		default:
			*value = 0;
			break;
		}
	}
	return (0);
}

/* ------------------------------------------------------------------ */
/* Input: virtual input window and PL011 UART                          */

#define COMPAT_VI_OFF_MAGIC      0x00U
#define COMPAT_VI_OFF_LEFT_LO    0x08U
#define COMPAT_VI_OFF_RIGHT_LO   0x0CU
#define COMPAT_VI_MAGIC          0x31444150U
#define COMPAT_VI_PAD1_MAGIC     0x31444150U

#define COMPAT_VI_BIT_A          0U
#define COMPAT_VI_BIT_PLUS       10U
#define COMPAT_VI_BIT_LEFT       12U
#define COMPAT_VI_BIT_UP         13U
#define COMPAT_VI_BIT_RIGHT      14U
#define COMPAT_VI_BIT_DOWN       15U
#define COMPAT_VI_MASK_UP        (BIT(COMPAT_VI_BIT_LEFT) | BIT(COMPAT_VI_BIT_UP))
#define COMPAT_VI_MASK_DOWN      (BIT(COMPAT_VI_BIT_RIGHT) | BIT(COMPAT_VI_BIT_DOWN))
#define COMPAT_VI_MASK_POWER     (BIT(COMPAT_VI_BIT_A) | BIT(COMPAT_VI_BIT_PLUS))

#define COMPAT_INPUT_POLL_US       4000ULL
#define COMPAT_SERIAL_HOLD_US      120000ULL
#define COMPAT_EVENT_QUEUE_LEN     16U
#define COMPAT_BTN_MASK (BTN_POWER | BTN_VOL_DOWN | BTN_VOL_UP)

static u8 compat_event_queue[COMPAT_EVENT_QUEUE_LEN];
static u32 compat_event_head;
static u32 compat_event_tail;
static u32 compat_event_count;

static u8 compat_vi_mapped;
static u8 compat_serial_bits;
static u64 compat_serial_hold_until;
static u64 compat_last_poll_us;
static int compat_polled_once;

static u32 compat_vi_read(u32 offset)
{
	volatile u32 *reg =
		(volatile u32 *)((uptr)TEGRA239_VIRTUAL_INPUT_BASE + offset);

	return (*reg);
}

static void compat_enqueue(u8 buttons)
{
	buttons &= COMPAT_BTN_MASK;
	if (buttons == 0 || compat_event_count >= COMPAT_EVENT_QUEUE_LEN)
		return;
	compat_event_queue[compat_event_tail] = buttons;
	compat_event_tail = (compat_event_tail + 1U) % COMPAT_EVENT_QUEUE_LEN;
	compat_event_count++;
}

static u8 compat_serial_to_buttons(int c)
{
	switch (c)
	{
	case 'w':
	case 'W':
	case 'k':
	case 'K':
		return (BTN_VOL_UP);
	case 's':
	case 'S':
	case 'j':
	case 'J':
		return (BTN_VOL_DOWN);
	case '\r':
	case '\n':
	case ' ':
		return (BTN_POWER);
	default:
		return (0);
	}
}

static void compat_input_poll(void)
{
	u64 now;
	u32 bits;
	u8 mapped;
	u8 edges;
	int c;

	now = compat_now_us();
	if (compat_polled_once &&
	    (now - compat_last_poll_us) < COMPAT_INPUT_POLL_US)
		return;
	compat_polled_once = 1;
	compat_last_poll_us = now;

	/* Serial keys: each valid byte is one press event. The level
	 * stays set for a short window for btn_read_vol callers. */
	while ((c = uart_t239_try_getc()) >= 0)
	{
		u8 btn = compat_serial_to_buttons(c);

		if (btn != 0)
		{
			compat_serial_bits |= btn;
			compat_serial_hold_until = now + COMPAT_SERIAL_HOLD_US;
			compat_enqueue(btn);
		}
	}
	if (compat_serial_bits != 0 && now >= compat_serial_hold_until)
		compat_serial_bits = 0;

	/* Virtual input: only press edges enqueue. */
	if (compat_vi_read(COMPAT_VI_OFF_MAGIC) == COMPAT_VI_MAGIC ||
	    compat_vi_read(COMPAT_VI_OFF_MAGIC) == COMPAT_VI_PAD1_MAGIC)
	{
		bits = compat_vi_read(COMPAT_VI_OFF_LEFT_LO) |
		       compat_vi_read(COMPAT_VI_OFF_RIGHT_LO);
	}
	else
	{
		bits = 0;
	}

	mapped = 0;
	if (bits & COMPAT_VI_MASK_UP)
		mapped |= BTN_VOL_UP;
	if (bits & COMPAT_VI_MASK_DOWN)
		mapped |= BTN_VOL_DOWN;
	if (bits & COMPAT_VI_MASK_POWER)
		mapped |= BTN_POWER;

	edges = mapped & (u8)~compat_vi_mapped;
	compat_vi_mapped = mapped;
	if (edges != 0)
		compat_enqueue(edges);
}

u8 btn_read(void)
{
	u8 level;

	compat_input_poll();
	level = compat_vi_mapped;
	if (compat_now_us() < compat_serial_hold_until)
		level |= compat_serial_bits;
	else
		compat_serial_bits = 0;
	return (level);
}

u8 btn_read_vol(void)
{
	return (btn_read() & (BTN_VOL_DOWN | BTN_VOL_UP));
}

u8 btn_wait(void)
{
	for (;;)
	{
		compat_input_poll();
		if (compat_event_count != 0)
		{
			u8 buttons = compat_event_queue[compat_event_head];

			compat_event_head =
				(compat_event_head + 1U) % COMPAT_EVENT_QUEUE_LEN;
			compat_event_count--;
			return (buttons);
		}
		compat_sleep_ticks((compat_cntfrq() / 1000ULL));
	}
}

/*
 * Other upstream btn.h entry points. Nothing linked here calls them,
 * but keeping the level based versions available keeps the header
 * contract complete if later stage code links them.
 */
u8 btn_read_home(void)
{
	return (0);
}

u8 btn_wait_timeout(u32 time_ms, u8 mask)
{
	u32 elapsed = 0;

	for (;;)
	{
		compat_input_poll();
		if (compat_event_count != 0)
		{
			u8 buttons = compat_event_queue[compat_event_head];

			compat_event_head =
				(compat_event_head + 1U) % COMPAT_EVENT_QUEUE_LEN;
			compat_event_count--;
			if (buttons & mask)
				return (buttons & mask);
		}
		if (elapsed >= time_ms)
			return (0);
		msleep(1);
		elapsed++;
	}
}

u8 btn_wait_timeout_single(u32 time_ms, u8 mask)
{
	u8 single = (u8)(mask & BTN_SINGLE);

	mask &= (u8)~BTN_SINGLE;
	if (!mask)
		return (0);
	return (btn_wait_timeout(time_ms, mask) & (single ? mask : 0xFF));
}

/* ------------------------------------------------------------------ */
/* Per-run init                                                       */

void t239_compat_init(void)
{
	memset(&h_cfg, 0, sizeof(h_cfg));
	h_cfg.autoboot = 0;
	h_cfg.autoboot_list = 0;
	h_cfg.bootwait = 3;
	h_cfg.noticker = 0;
	h_cfg.backlight = 100;
	h_cfg.autohosoff = 0;
	h_cfg.autonogc = 1;
	h_cfg.updater2p = 0;
	h_cfg.bootprotect = 0;
	h_cfg.errors = 0;
	h_cfg.eks = NULL;

	compat_event_head = 0;
	compat_event_tail = 0;
	compat_event_count = 0;
	compat_vi_mapped = 0;
	compat_serial_bits = 0;
	compat_serial_hold_until = 0;
	compat_polled_once = 0;
}
