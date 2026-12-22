/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Board=tegra239 boot entry. Trimmed descendant of ipl_main() in
 * bootloader/main.c. It keeps the upstream sequence shape in short
 * form: hardware init, banner, storage probe, configuration load,
 * then hand off to Nyx on the NVDisplay display.
 *
 * The upstream Nyx payload is compiled as its own image and embedded
 * in this binary as a blob. When NVDisplay configures 1920x1080, this
 * file writes the hekate/Nyx handoff storage and a small reload trampoline
 * into nyx_storage_t, copies the embedded Nyx image to NYX_LOAD_ADDR
 * and jumps to it. If NVDisplay is unavailable it falls back to the
 * upstream hekate TUI (menu_t239_run) on the same storage probe.
 *
 * Battery, LP0, Minerva and HOS launch steps from ipl_main do not run.
 */

#include <stddef.h>

#include <utils/types.h>
#include <utils/util.h>
#include <memory_map.h>
#include <soc/hw_init_t239.h>
#include <soc/sdhci_t239.h>
#include <storage/gpt_t239.h>
#include <storage/menu_t239.h>
#include <display/nvdisplay_t239.h>
#include <board/tegra239/nyx_boot_t239.h>
#include <board/tegra239/virt_memory.h>

/* Freestanding memory helpers from compat_t239.c. */
void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);

extern const u8 nyx_blob_start[];
extern const u8 nyx_blob_end[];

void main_t239(void);

/*
 * Minimal stage 1 heap. Static arena in BSS, bump allocation only.
 * No free path exists yet because no retained caller can free.
 *
 * Invented FAKE stage 1 size, 64KiB. Upstream heap.c stays out of this
 * stage because heap_monitor() there calls gfx_printf(). A later stage
 * can link heap.c once a gfx or UART print path replaces that call.
 */
#define T239_HEAP_ARENA_SIZE 0x10000U

static __attribute__((aligned(8))) u8 t239_heap_arena[T239_HEAP_ARENA_SIZE];
static uptr t239_heap_offset;

static void *t239_heap_init(void)
{
	t239_heap_offset = 0;
	return t239_heap_arena;
}

static void *t239_bump_alloc(u32 size)
{
	uptr offset = ALIGN(t239_heap_offset, 8);

	if (offset + size > T239_HEAP_ARENA_SIZE)
		return NULL;

	t239_heap_offset = offset + size;
	return t239_heap_arena + offset;
}

/* Clean data cache to PoC and invalidate instruction cache for a range. */
static void t239_code_sync(void *start, size_t len)
{
	uptr first = (uptr)start & ~(uptr)63U;
	uptr end = (uptr)start + (uptr)len;
	uptr p;

	for (p = first; p < end; p += 64U)
		__asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
	__asm__ volatile("dsb ish" ::: "memory");
	for (p = first; p < end; p += 64U)
		__asm__ volatile("ic ivau, %0" :: "r"(p) : "memory");
	__asm__ volatile("dsb ish" ::: "memory");
	__asm__ volatile("isb" ::: "memory");
}

static void t239_boot_nyx(const struct nvdisplay_t239_info *fb)
{
	volatile nyx_storage_t *nyx_str =
		(volatile nyx_storage_t *)(uptr)NYX_STORAGE_ADDR;
	volatile t239_mailbox_t *mb =
		(volatile t239_mailbox_t *)(uptr)T239_MAILBOX_ADDR;
	u8 *stub_bytes = (u8 *)(uptr)nyx_str->hekate;
	u32 *stub = (u32 *)(uptr)stub_bytes;
	u64 target = (u64)(uptr)&main_t239;
	const u8 *blob = nyx_blob_start;
	size_t blob_size = (size_t)(nyx_blob_end - nyx_blob_start);
	u8 *dst = (u8 *)(uptr)NYX_LOAD_ADDR;
	void (*entry)(void) = (void (*)(void))(uptr)NYX_LOAD_ADDR;

	/* Publish the NVDisplay geometry for the Nyx VIC shim. */
	mb->magic = 0;
	mb->width = fb->width;
	mb->height = fb->height;
	/* The Nyx heap may have overwritten the DTB before a Nyx reload. */
	static u32 detected_gib;
	if (!detected_gib)
		detected_gib = virt_ram_gib((const u8 *)0x83f80000UL, 0x100000);
	if (!detected_gib)
		detected_gib = virt_ram_gib((const u8 *)0x8c000000UL, 0x100000);
	mb->ram_gib = detected_gib;
	mb->fb = (u64)(uptr)fb->fb;
	__asm__ volatile("dsb sy" ::: "memory");
	mb->magic = T239_MAILBOX_MAGIC;
	__asm__ volatile("dsb sy" ::: "memory");

	/* Fill the handoff record Nyx reads at NYX_STORAGE_ADDR. */
	nyx_str->version = 0x00060506U; /* hekate 6.5.6. */
	nyx_str->cfg = 0;
	memset((void *)(uptr)nyx_str->hekate, 0, 0x200);
	nyx_str->info_ex.magic = NYX_NEW_INFO;
	nyx_str->info_ex.rsvd_flags = 0;
	nyx_str->info.magic = NYX_NEW_INFO;
	nyx_str->info.sd_init = 0;
	nyx_str->info.sd_errors[0] = 0;
	nyx_str->info.sd_errors[1] = 0;
	nyx_str->info.sd_errors[2] = 0;
	nyx_str->info.panel_id = 0;
	nyx_str->info.errors = 0;

	/* Reload trampoline at nyx_str->hekate: ldr x16, [pc, #16];
	 * br x16; nop; nop; .quad main_t239. Nyx calls it to reboot. */
	stub[0] = 0x58000090U;
	stub[1] = 0xD61F0200U;
	stub[2] = 0xD503201FU;
	stub[3] = 0xD503201FU;
	for (u32 i = 0; i < 8U; i++)
		stub_bytes[16U + i] = (u8)(target >> (i * 8U));
	t239_code_sync(stub_bytes, 24U);

	/* Copy the embedded Nyx image to its linked address and jump. */
	memcpy(dst, blob, blob_size);
	t239_code_sync(dst, blob_size);
	__asm__ volatile("dsb sy" ::: "memory");
	__asm__ volatile("isb" ::: "memory");
	entry();
}

void main_t239(void)
{
	void *probe = NULL;
	struct nvdisplay_t239_info fb;
	sdhci_t239_storage_t *menu_storage = NULL;

	/* Stub calls inside hw_init_t239 cover sdram, minerva and bpmp.
	 * PL011 UART init runs there too, with its baud argument unused. */
	hw_init_t239();

	(void)t239_heap_init();
	probe = t239_bump_alloc(16);
	(void)probe;

	/*
	 * Upstream banner string. bootloader/main.c line 1449 sends
	 * "hekate: Hello!\n" with length 15 under DEBUG_UART_PORT.
	 * One LF byte. No CR added.
	 */
	uart_t239_send("hekate: Hello!\n");

	/*
	 * Prefer the real Nyx GUI. NVDisplay is configured once here and the
	 * framebuffer pointer is passed to Nyx in the t239 mailbox. If
	 * NVDisplay init fails, fall back to the upstream hekate TUI.
	 */
	if (nvdisplay_t239_init(&fb, NVDISPLAY_T239_MAX_WIDTH, NVDISPLAY_T239_MAX_HEIGHT) == 0)
	{
		uart_t239_send("NYX boot NVDisplay 1920x1080\n");
		t239_boot_nyx(&fb);
		uart_t239_send("NYX FAIL returned\n");
	}
	else
	{
		uart_t239_send("NYX FAIL NVDisplay fallback menu\n");
		/* Only the fallback TUI uses the separate SDMMC4 device. */
		static sdhci_t239_storage_t storage;

		if (sdhci_t239_storage_init_mmc(&storage) != 0)
		{
			uart_t239_send("SDHCI FAIL init\n");
		}
		else
		{
			uart_t239_send("SDHCI OK\n");
			if (gpt_t239_print(&storage) == 0)
				menu_storage = &storage;
		}
		(void)menu_t239_run(menu_storage);
	}

	/*
	 * Halt loop. Stage 1 has no power driver and no wake source.
	 * wfe parks the boot CPU until the QEMU timeout ends the run.
	 */
	while (true)
	{
		__asm__ volatile ("wfe");
	}
}
