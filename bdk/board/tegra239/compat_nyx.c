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
 * Runtime shim for the Nyx payload on BOARD=tegra239.
 *
 * Nyx is compiled unmodified against the upstream headers, with bdk.h and
 * mem/heap.h shadowed by the tegra239 compat copies, plus real bdk heap,
 * sprintf, ini and blz. This file supplies the rest:
 *
 * - libc helpers (mem, string, strtol/atoi/itoa, qsort, crc32, bit count).
 * - FatFs over a persistent semihosted SD image, PL031 RTC.
 * - hardware stubs for fuses, SE, eMMC, USB and BPMP.
 * - a VIC stand-in presenting native 1920x1080 updates to NVDisplay.
 * - Joy-Con input from the PL011 UART and the t239 virtual input window.
 * - a local PL011 logging helper so Nyx progress shows on the serial log.
 */

#include <stddef.h>

#include <bdk.h>
#include <board/tegra239/board_t239.h>
#include <board/tegra239/nyx_boot_t239.h>
#include <display/nvdisplay_t239.h>
#include <hos/hos.h>
#include <libs/fatfs/ff.h>
#include <libs/fatfs/diskio.h>

/* ------------------------------------------------------------------ */
/* Embedded Nyx resources and default configs                         */

extern const u8 nyx_res_pak_start[];
extern const u8 nyx_res_pak_end[];
extern const u8 nyx_icon_switch_start[];
extern const u8 nyx_icon_switch_end[];
extern const u8 nyx_icon_payload_start[];
extern const u8 nyx_icon_payload_end[];

extern const u8 nyx_ipl_ini_start[];
extern const u8 nyx_ipl_ini_end[];

static const char nyx_default_nyx_ini[] =
	"[config]\n"
	"themebg=2D2D2D\n"
	"themecolor=167\n"
	"entries5col=0\n"
	"timeoffset=1\n"
	"timedst=1\n"
	"homescreen=0\n"
	"verification=1\n"
	"umsemmcrw=0\n"
	"jcdisable=0\n"
	"jcforceright=0\n"
	"bpmpclock=1\n";

/* ------------------------------------------------------------------ */
/* Local PL011 UART helper for markers and key input                  */

#define NYX_UART_DR    0x00U
#define NYX_UART_FR    0x18U
#define NYX_UART_TXFF  BIT(5)
#define NYX_UART_RXFE  BIT(4)

static volatile u32 *nyx_uart_reg(uptr offset)
{
	return (volatile u32 *)((uptr)TEGRA239_UART_BASE + offset);
}

static void nyx_uart_putc(char c)
{
	volatile u32 *fr = nyx_uart_reg(NYX_UART_FR);
	volatile u32 *dr = nyx_uart_reg(NYX_UART_DR);
	u32 tries = 0;

	while (*fr & NYX_UART_TXFF)
	{
		if (++tries >= 1000000U)
			return;
	}
	*dr = (u32)(u8)c;
}

static void nyx_uart_puts(const char *s)
{
	while (*s)
		nyx_uart_putc(*s++);
}

static int nyx_uart_getc(void)
{
	volatile u32 *fr = nyx_uart_reg(NYX_UART_FR);

	if (*fr & NYX_UART_RXFE)
		return -1;
	return (int)(*nyx_uart_reg(NYX_UART_DR) & 0xFFU);
}

static void nyx_uart_put_dec(u32 value)
{
	char buf[10];
	u32 n = 0;

	if (value == 0)
	{
		nyx_uart_putc('0');
		return;
	}
	while (value != 0)
	{
		buf[n++] = (char)('0' + (value % 10U));
		value /= 10U;
	}
	while (n != 0)
		nyx_uart_putc(buf[--n]);
}

/* ------------------------------------------------------------------ */
/* Freestanding memory and string helpers                             */

void *memset(void *dst, int c, size_t n)
{
	u8 *p = (u8 *)dst;
	u8 v = (u8)c;
	u64 pattern;
	uptr addr;

	if (n == 0)
		return dst;

	/* Align to 8 bytes before the wide stores. SCTLR_EL1.A is set. */
	while (((uptr)p & 7U) != 0 && n != 0)
	{
		*p++ = v;
		n--;
	}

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

	return dst;
}

void *memcpy(void *dst, const void *src, size_t n)
{
	u8 *d = (u8 *)dst;
	const u8 *s = (const u8 *)src;

	if (n == 0)
		return dst;

	if ((((uptr)d ^ (uptr)s) & 7U) == 0)
	{
		while (((uptr)d & 7U) != 0 && n != 0)
		{
			*d++ = *s++;
			n--;
		}
		while (n >= 8U)
		{
			*(volatile u64 *)(uptr)d = *(const volatile u64 *)(uptr)s;
			d += 8U;
			s += 8U;
			n -= 8U;
		}
	}
	else if ((((uptr)d ^ (uptr)s) & 3U) == 0)
	{
		while (((uptr)d & 3U) != 0 && n != 0)
		{
			*d++ = *s++;
			n--;
		}
		while (n >= 4U)
		{
			*(volatile u32 *)(uptr)d = *(const volatile u32 *)(uptr)s;
			d += 4U;
			s += 4U;
			n -= 4U;
		}
	}

	while (n-- != 0)
		*d++ = *s++;

	return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const u8 *pa = (const u8 *)a;
	const u8 *pb = (const u8 *)b;

	while (n-- != 0)
	{
		if (*pa != *pb)
			return (int)*pa - (int)*pb;
		pa++;
		pb++;
	}
	return 0;
}

size_t strlen(const char *s)
{
	size_t n = 0;

	while (s[n] != '\0')
		n++;
	return n;
}

char *strcpy(char *dst, const char *src)
{
	char *d = dst;

	while ((*d++ = *src++) != '\0')
		;
	return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
	size_t i = 0;

	while (i < n && src[i] != '\0')
	{
		dst[i] = src[i];
		i++;
	}
	while (i < n)
	{
		dst[i] = '\0';
		i++;
	}
	return dst;
}

char *strcat(char *dst, const char *src)
{
	char *d = dst + strlen(dst);

	while ((*d++ = *src++) != '\0')
		;
	return dst;
}

int strcmp(const char *a, const char *b)
{
	while (*a != '\0' && *a == *b)
	{
		a++;
		b++;
	}
	return (int)(u8)*a - (int)(u8)*b;
}

char *strcpy_ns(char *dst, char *src)
{
	u32 len;

	if (!src || !dst)
		return NULL;

	len = (u32)strlen(src);
	if (len && src[0] == ' ')
	{
		len--;
		src++;
	}
	strcpy(dst, src);
	if (len && dst[len - 1] == ' ')
		dst[len - 1] = 0;
	return dst;
}

long strtol(const char *nptr, char **endptr, int base)
{
	const char *s = nptr;
	unsigned long acc = 0;
	int any = 0;
	int neg = 0;
	int c;

	while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' ||
	       *s == '\f' || *s == '\v')
		s++;

	if (*s == '-')
	{
		neg = 1;
		s++;
	}
	else if (*s == '+')
		s++;

	if ((base == 0 || base == 16) && s[0] == '0' &&
	    (s[1] == 'x' || s[1] == 'X'))
	{
		s += 2;
		base = 16;
	}
	if (base == 0)
		base = (*s == '0') ? 8 : 10;

	for (;;)
	{
		c = (u8)*s;
		if (c >= '0' && c <= '9')
			c -= '0';
		else if (c >= 'a' && c <= 'z')
			c -= 'a' - 10;
		else if (c >= 'A' && c <= 'Z')
			c -= 'A' - 10;
		else
			break;

		if (c >= base)
			break;

		acc = acc * (unsigned long)base + (unsigned long)c;
		any = 1;
		s++;
	}

	if (endptr != NULL)
		*endptr = (char *)(any ? s : nptr);

	return (long)(neg ? -acc : acc);
}

int atoi(const char *nptr)
{
	return (int)strtol(nptr, NULL, 10);
}

char *itoa(int value, char *str, int base)
{
	static const char digits[] = "0123456789ABCDEF";
	char tmp[34];
	u32 v;
	u32 n = 0;
	u32 i = 0;
	int neg = 0;

	if (base < 2 || base > 16)
		base = 10;

	if (value < 0 && base == 10)
	{
		neg = 1;
		v = (u32)(-(value + 1)) + 1U;
	}
	else
		v = (u32)value;

	do
	{
		tmp[n++] = digits[v % (u32)base];
		v /= (u32)base;
	} while (v != 0);

	if (neg)
		str[i++] = '-';
	while (n != 0)
		str[i++] = tmp[--n];
	str[i] = '\0';

	return str;
}

static void nyx_swap_bytes(u8 *a, u8 *b, size_t size)
{
	while (size-- != 0)
	{
		u8 t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

void qsort(void *base, size_t num, size_t size, int (*compare)(const void *, const void *))
{
	u8 *arr = (u8 *)base;

	if (size == 0 || num < 2)
		return;

	/* Insertion sort is fine for the small LVGL/benchmark arrays. */
	for (size_t i = 1; i < num; i++)
	{
		size_t j = i;
		while (j > 0 && compare(arr + (j - 1) * size, arr + j * size) > 0)
		{
			nyx_swap_bytes(arr + (j - 1) * size, arr + j * size, size);
			j--;
		}
	}
}

int qsort_compare_int(const void *a, const void *b)
{
	int va = *(const int *)a;
	int vb = *(const int *)b;

	return (va > vb) - (va < vb);
}

u8 bit_count(u32 val)
{
	u8 count = 0;

	for (u32 i = 0; i < 32; i++)
		if ((val >> i) & 1U)
			count++;
	return count;
}

u32 bit_count_mask(u8 bits)
{
	u32 val = 0;

	for (u32 i = 0; i < bits; i++)
		val |= 1U << i;
	return val;
}

u32 crc32_calc(u32 crc, const u8 *buf, u32 len)
{
	static u32 table[256];
	static int table_ready;
	u32 i;

	if (!table_ready)
	{
		for (i = 0; i < 256; i++)
		{
			u32 rem = i;
			for (u32 j = 0; j < 8; j++)
			{
				if (rem & 1U)
					rem = (rem >> 1) ^ 0xEDB88320U;
				else
					rem >>= 1;
			}
			table[i] = rem;
		}
		table_ready = 1;
	}

	crc = ~crc;
	for (i = 0; i < len; i++)
		crc = (crc >> 8) ^ table[(crc & 0xFFU) ^ buf[i]];
	return ~crc;
}

/* ------------------------------------------------------------------ */
/* Timers                                                              */

static u64 nyx_cntfrq(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(value));
	if (value == 0)
		value = TEGRA239_TICK_FREQ_HZ;
	return value;
}

static u64 nyx_counter(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntpct_el0" : "=r"(value));
	return value;
}

static u64 nyx_boot_counter;
static int nyx_boot_counter_set;

static u64 nyx_elapsed_ticks(void)
{
	u64 now = nyx_counter();

	if (!nyx_boot_counter_set)
	{
		nyx_boot_counter = now;
		nyx_boot_counter_set = 1;
	}
	return now - nyx_boot_counter;
}

u32 get_tmr_s(void)
{
	return (u32)(nyx_elapsed_ticks() / nyx_cntfrq());
}

u32 get_tmr_ms(void)
{
	u64 freq = nyx_cntfrq();
	u64 elapsed = nyx_elapsed_ticks();

	return (u32)((elapsed / freq) * 1000ULL +
		     (((elapsed % freq) * 1000ULL) / freq));
}

u32 get_tmr_us(void)
{
	u64 freq = nyx_cntfrq();
	u64 elapsed = nyx_elapsed_ticks();

	return (u32)((elapsed / freq) * 1000000ULL +
		     (((elapsed % freq) * 1000000ULL) / freq));
}

void usleep(u32 us)
{
	u64 ticks = ((u64)us * nyx_cntfrq()) / 1000000ULL;
	u64 start = nyx_counter();

	while ((nyx_counter() - start) < ticks)
		;
}

void msleep(u32 ms)
{
	u64 ticks = ((u64)ms * nyx_cntfrq()) / 1000ULL;
	u64 start = nyx_counter();

	while ((nyx_counter() - start) < ticks)
		;
}

/* ------------------------------------------------------------------ */
/* First-boot resources and virtual SD                            */

typedef struct nyx_fs_file
{
	const char *path;
	const u8 *data;
	u32 size;
} nyx_fs_file_t;

/* ARM semihosting for the fixed virtual SD image. */
static long host_call(long op, u64 *args)
{
	register long x0 asm("x0") = op;
	register u64 *x1 asm("x1") = args;
	asm volatile("hlt #0xf000" : "+r"(x0) : "r"(x1) : "memory");
	return x0;
}

#define SD_SECTORS 131072U
static long image = -1;
static bool mounted;
DSTATUS disk_status(BYTE drive) { return drive || image < 0 ? STA_NOINIT : 0; }
DSTATUS disk_initialize(BYTE drive) { return disk_status(drive); }

static DRESULT transfer(BYTE drive, const void *buf, DWORD sector, UINT count, int op)
{
	if (disk_status(drive) || sector >= SD_SECTORS || !count || count > SD_SECTORS-sector)
		return RES_PARERR;
	u64 seek[] = {image, sector * 512ULL};
	u64 io[] = {image, (uptr)buf, count * 512ULL};
	return host_call(10, seek) || host_call(op, io) ? RES_ERROR : RES_OK;
}
DRESULT disk_read(BYTE d, BYTE *b, DWORD s, UINT n) { return transfer(d,b,s,n,6); }
DRESULT disk_write(BYTE d, const BYTE *b, DWORD s, UINT n) { return transfer(d,b,s,n,5); }
DRESULT disk_ioctl(BYTE d, BYTE cmd, void *buf)
{
	if (disk_status(d)) return RES_NOTRDY;
	switch (cmd) {
	case CTRL_SYNC: return RES_OK;
	case GET_SECTOR_COUNT: *(DWORD *)buf = SD_SECTORS; break;
	case GET_BLOCK_SIZE: *(DWORD *)buf = 1; break;
	case GET_SECTOR_SIZE: *(WORD *)buf = 512; break;
	default: return RES_PARERR;
	}
	return RES_OK;
}

int strcasecmp(const char *a, const char *b)
{
	for (;;) {
		int x = (u8)*a++, y = (u8)*b++;
		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (!x || x != y) return x-y;
	}
}

void *sd_file_read(const char *path, u32 *size)
{
	FIL f;
	if (f_open(&f,path,FA_READ)) return NULL;
	UINT len = f_size(&f), got;
	void *data = malloc(len);
	if (data && (f_read(&f,data,len,&got) || got != len)) {
		free(data);
		data = NULL;
	}
	f_close(&f);
	if (size) *size = data ? len : 0;
	return data;
}

int sd_save_to_file(const void *buf, u32 size, const char *path)
{
	FIL f;
	UINT written;
	if (f_open(&f,path,FA_WRITE | FA_CREATE_ALWAYS)) return 1;
	int failed = f_write(&f,buf,size,&written) || written != size;
	return f_close(&f) || failed;
}

/* sd.h state and storage stubs. */
sdmmc_t sd_sdmmc;
sdmmc_storage_t sd_storage;
FATFS sd_fs;
u32 sd_power_cycle_time_start;

static u16 nyx_sd_errors[3];

u16 *sd_get_error_count(void)
{
	return nyx_sd_errors;
}

bool sd_get_card_removed(void)
{
	return false;
}

bool sd_get_card_initialized(void)
{
	return image >= 0;
}

bool sd_get_card_mounted(void)
{
	return mounted;
}

u32 sd_get_mode(void)
{
	return SD_UHS_SDR104;
}

int sd_mount(void)
{
	if (mounted) return 0;
	if (image >= 0) sd_end();
	const char name[] = "sd.img";
	u64 args[] = {(uptr)name, 3, sizeof(name)-1};
	image = host_call(1,args);
	if (image < 0) return 1;
	u64 handle[] = {image};
	long size = host_call(12,handle);
	if (!size) {
		static u8 work[4096];
		if (disk_write(0,work,SD_SECTORS-1,1) ||
		f_mkfs("",FM_FAT | FM_SFD,0,work,sizeof(work))) return 1;
	} else if (size != SD_SECTORS*512) return 1;
	if (f_mount(&sd_fs,"",1)) return 1;
	const char *dirs[] = {"bootloader","bootloader/sys","bootloader/res",
		"bootloader/payloads","bootloader/ini"};
	for (unsigned i=0;i<5;i++) {
		FRESULT r = f_mkdir(dirs[i]);
		if (r && r != FR_EXIST) return 1;
	}
	const nyx_fs_file_t files[] = {
		{"bootloader/sys/res.pak", nyx_res_pak_start, nyx_res_pak_end - nyx_res_pak_start},
		{"bootloader/hekate_ipl.ini", nyx_ipl_ini_start, nyx_ipl_ini_end - nyx_ipl_ini_start},
		{"bootloader/nyx.ini", (const u8 *)nyx_default_nyx_ini, sizeof(nyx_default_nyx_ini)-1},
		{"bootloader/res/icon_switch.bmp", nyx_icon_switch_start, nyx_icon_switch_end - nyx_icon_switch_start},
		{"bootloader/res/icon_payload.bmp", nyx_icon_payload_start, nyx_icon_payload_end - nyx_icon_payload_start},
	};
	for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); i++)
	{
		const nyx_fs_file_t *f = &files[i];
		FRESULT status = f_stat(f->path, NULL);
		if (status == FR_OK) continue;
		if (status != FR_NO_FILE || sd_save_to_file(f->data, f->size, f->path))
			return 1;
	}
	mounted = true;
	nyx_uart_puts(size ? "NYX SD reopened\n" : "NYX SD initialized\n");
	return 0;
}

void sd_unmount(void)
{
}

void sd_end(void)
{
	if (image < 0) return;
	if (mounted) f_mount(NULL, "", 0);
	u64 handle[] = {image};
	host_call(2, handle);
	image = -1;
	mounted = false;
}

DRESULT disk_set_info(BYTE pdrv, BYTE cmd, void *buff)
{
	(void)pdrv;
	(void)cmd;
	(void)buff;
	return RES_OK;
}

int sdmmc_storage_read(sdmmc_storage_t *storage, u32 sector, u32 num_sectors, void *buf)
{
	(void)storage;
	(void)sector;
	(void)num_sectors;
	(void)buf;
	return 1;
}

int sdmmc_storage_write(sdmmc_storage_t *storage, u32 sector, u32 num_sectors, void *buf)
{
	(void)storage;
	(void)sector;
	(void)num_sectors;
	(void)buf;
	return 1;
}

int sdmmc_storage_gen_cmd(sdmmc_storage_t *storage, u32 arg, void *buf)
{
	(void)storage;
	(void)arg;
	(void)buf;
	return 1;
}

int sdmmc_storage_vendor_sandisk_report(sdmmc_storage_t *storage, void *buf)
{
	(void)storage;
	(void)buf;
	return 1;
}

void sd_storage_get_ext_regs(sdmmc_storage_t *storage, u8 *buf)
{
	(void)storage;
	if (buf)
		memset(buf, 0, 0x40);
}

int sd_storage_get_fmodes(sdmmc_storage_t *storage, u8 *buf, sd_func_modes_t *functions)
{
	(void)storage;
	(void)buf;
	if (functions)
		memset(functions, 0, sizeof(*functions));
	return 1;
}

u8 sd_storage_get_scr_sda_ver(sdmmc_storage_t *storage)
{
	(void)storage;
	return 0;
}

u32 sd_storage_get_ssr_au(sdmmc_storage_t *storage)
{
	(void)storage;
	return 0;
}

bool sd_storage_get_ddr200_support(sdmmc_storage_t *storage)
{
	(void)storage;
	return false;
}

int sd_storage_parse_perf_enhance(sdmmc_storage_t *storage, u8 fno, u8 page, u16 offset, u8 *buf)
{
	(void)storage;
	(void)fno;
	(void)page;
	(void)offset;
	(void)buf;
	return 1;
}

void sd_storage_get_vendor_info(sdmmc_storage_t *storage, sd_vendor_info_t *info)
{
	(void)storage;
	if (info)
		memset(info, 0, sizeof(*info));
}

/* eMMC and BIS stubs. */
sdmmc_t emmc_sdmmc;
sdmmc_storage_t emmc_storage;
FATFS emmc_fs;

static u16 nyx_emmc_errors[3];

u16 *emmc_get_error_count(void)
{
	return nyx_emmc_errors;
}

u32 emmc_get_mode(void)
{
	return EMMC_MMC_HS400;
}

int emmc_initialize(bool power_cycle)
{
	(void)power_cycle;
	return 1;
}

int emmc_set_partition(u32 partition)
{
	(void)partition;
	return 1;
}

void emmc_end(void)
{
}

void emmc_gpt_parse(link_t *gpt)
{
	if (gpt)
		list_init(gpt);
}

void emmc_gpt_free(link_t *gpt)
{
	(void)gpt;
}

emmc_part_t *emmc_part_find(link_t *gpt, const char *name)
{
	(void)gpt;
	(void)name;
	return NULL;
}

int emmc_part_read(emmc_part_t *part, u32 sector_off, u32 num_sectors, void *buf)
{
	(void)part;
	(void)sector_off;
	(void)num_sectors;
	(void)buf;
	return 1;
}

void nx_emmc_get_autorcm_masks(u8 *mod0, u8 *mod1)
{
	if (mod0)
		*mod0 = 0xF7;
	if (mod1)
		*mod1 = 0x86;
}

int nx_emmc_bis_read(u32 sector, u32 count, void *buff)
{
	(void)sector;
	(void)count;
	(void)buff;
	return 1;
}

void nx_emmc_bis_init(emmc_part_t *part, bool enable_cache, u32 emummc_offset)
{
	(void)part;
	(void)enable_cache;
	(void)emummc_offset;
}

void nx_emmc_bis_end(void)
{
}

int ram_disk_init(void *ram_fs, u32 ramdisk_size)
{
	(void)ram_fs;
	(void)ramdisk_size;
	return 1;
}

int usb_device_gadget_ums(usb_ctxt_t *usbs)
{
	(void)usbs;
	return 0;
}

int usb_device_gadget_hid(usb_ctxt_t *usbs)
{
	(void)usbs;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Display: native landscape NVDisplay via the IPL mailbox                */

static vic_surface_t nyx_vic_surface;
static u32 nyx_compose_count;

void vic_end(void)
{
}

int vic_init(void)
{
	return 0;
}

void vic_set_surface(const vic_surface_t *sfc)
{
	if (sfc)
		memcpy(&nyx_vic_surface, sfc, sizeof(nyx_vic_surface));
}

int vic_wait_idle(void)
{
	return 0;
}

_Static_assert(NYX_LV_VDB_ADR + NYX_FB_SZ <= NYX_LV_MEM_ADR, "VDB overlaps LVGL heap");
_Static_assert(NYX_LV_MEM_ADR + NYX_LV_MEM_SZ <= IPL_FB_ADDRESS, "LVGL heap overlaps IPL");
_Static_assert(NYX_FB_ADDRESS + NYX_FB_SZ <= NYX_FB2_ADDRESS, "Nyx framebuffers overlap");

static u32 dirty_x, dirty_y, dirty_w, dirty_h;
static u32 display_gain = 256;

static u32 adjust_channel(u32 channel)
{
	u32 level = ((channel & 255) * display_gain) >> 8;
	return level < 255 ? level : 255;
}

void ounce_dirty(u32 x1, u32 y1, u32 x2, u32 y2)
{
	if (x1 > x2 || y1 > y2 || x2 >= NYX_NATIVE_WIDTH || y2 >= NYX_NATIVE_HEIGHT)
		return;
	dirty_x = x1;
	dirty_y = y1;
	dirty_w = x2 - x1 + 1;
	dirty_h = y2 - y1 + 1;
}

int vic_compose(void)
{
	volatile t239_mailbox_t *mb = (volatile t239_mailbox_t *)(uptr)T239_MAILBOX_ADDR;
	const u32 *src = (const u32 *)(uptr)nyx_vic_surface.src_buf;
	if (mb->magic != T239_MAILBOX_MAGIC || !mb->fb || !src ||
	    mb->width != NYX_NATIVE_WIDTH || mb->height != NYX_NATIVE_HEIGHT ||
	    nyx_vic_surface.width != mb->width || nyx_vic_surface.height != mb->height)
		return 1;

	u32 *dst = (u32 *)(uptr)mb->fb;
	if (!nyx_compose_count || !dirty_w)
		ounce_dirty(0, 0, NYX_NATIVE_WIDTH - 1, NYX_NATIVE_HEIGHT - 1);
	for (u32 y = dirty_y; y < dirty_y + dirty_h; y++)
	{
		u32 offset = y * NYX_NATIVE_WIDTH + dirty_x;
		if (display_gain == 256)
			memcpy(dst + offset, src + offset, dirty_w * sizeof(u32));
		else for (u32 i = offset; i < offset + dirty_w; i++)
		{
			u32 rgb = src[i];
			dst[i] = (adjust_channel(rgb >> 16) << 16) |
			         (adjust_channel(rgb >> 8) << 8) | adjust_channel(rgb);
		}
	}
	__asm__ volatile("dsb sy" ::: "memory");
	nvdisplay_t239_present();
	if (++nyx_compose_count <= 3)
	{
		nyx_uart_puts("NYX compose native ");
		nyx_uart_put_dec(nyx_vic_surface.width);
		nyx_uart_putc('x');
		nyx_uart_put_dec(nyx_vic_surface.height);
		nyx_uart_puts(" update ");
		nyx_uart_put_dec(dirty_w);
		nyx_uart_putc('x');
		nyx_uart_put_dec(dirty_h);
		nyx_uart_putc('\n');
	}
	dirty_w = 0;
	return 0;
}

void display_backlight_brightness(u32 brightness, u32 step_delay)
{
	(void)step_delay;
	/* NVDisplay has no panel controller. Keep the default Nyx level at unity. */
	if (!brightness) return;
	u32 gain = brightness > 200 ? 640 : brightness * 256 / 80;
	if (gain == display_gain) return;
	display_gain = gain;
	if (nyx_compose_count)
	{
		dirty_w = 0;
		vic_compose();
	}
}

void display_set_decoded_panel_id(u32 id)
{
	(void)id;
}

u32 *display_init_window_a_pitch_vic(void)
{
	static bool logged;

	if (!logged)
	{
		nyx_uart_puts("NYX display window A\n");
		logged = true;
	}
	return (u32 *)(uptr)NYX_FB_ADDRESS;
}

u32 *display_init_window_d_console(void)
{
	return (u32 *)(uptr)LOG_FB_ADDRESS;
}

void display_window_d_console_enable(void)
{
}

void display_window_d_console_disable(void)
{
}

/* ------------------------------------------------------------------ */
/* Input: PL011 UART keys and the t239 virtual input window           */

#define NYX_VI_OFF_MAGIC     0x00U
#define NYX_VI_OFF_BTNS_L    0x08U
#define NYX_VI_OFF_BTNS_R    0x0CU
#define NYX_VI_OFF_LX        0x10U
#define NYX_VI_OFF_LY        0x14U
#define NYX_VI_MAGIC         0x31444150U

#define NYX_VI_L_LEFT        BIT(12)
#define NYX_VI_L_UP          BIT(13)
#define NYX_VI_L_RIGHT       BIT(14)
#define NYX_VI_L_DOWN        BIT(15)
#define NYX_VI_R_A           BIT(0)
#define NYX_VI_R_B           BIT(1)

#define NYX_SERIAL_HOLD_MS   150U
#define NYX_JC_CAL_POLLS     8U

static u32 nyx_vi_read(u32 offset)
{
	volatile u32 *reg = (volatile u32 *)((uptr)TEGRA239_VIRTUAL_INPUT_BASE + offset);

	return *reg;
}

static jc_gamepad_rpt_t nyx_pad;
static u32 nyx_jc_polls;
static u32 nyx_serial_stick_up;
static u32 nyx_serial_stick_down;
static u32 nyx_serial_stick_left;
static u32 nyx_serial_stick_right;
static u32 nyx_serial_btn_a;
static u32 nyx_serial_btn_b;

static bool nyx_time_reached(u32 deadline)
{
	return (s32)(get_tmr_ms() - deadline) >= 0;
}

jc_gamepad_rpt_t *joycon_poll(void)
{
	u32 now;

	memset(&nyx_pad, 0, sizeof(nyx_pad));
	nyx_pad.lstick_x = 0x800;
	nyx_pad.lstick_y = 0x800;
	nyx_pad.rstick_x = 0x800;
	nyx_pad.rstick_y = 0x800;
	nyx_pad.conn_l = true;

	nyx_jc_polls++;
	if (nyx_jc_polls <= NYX_JC_CAL_POLLS)
		return &nyx_pad;

	now = get_tmr_ms();

	/* Serial keys. Each byte extends the hold window. */
	for (;;)
	{
		int c = nyx_uart_getc();

		if (c < 0)
			break;

		switch (c)
		{
		case 'w':
		case 'W':
		case 'k':
		case 'K':
			nyx_serial_stick_up = now + NYX_SERIAL_HOLD_MS;
			break;
		case 's':
		case 'S':
		case 'j':
		case 'J':
			nyx_serial_stick_down = now + NYX_SERIAL_HOLD_MS;
			break;
		case 'a':
		case 'A':
		case 'h':
		case 'H':
			nyx_serial_stick_left = now + NYX_SERIAL_HOLD_MS;
			break;
		case 'd':
		case 'D':
		case 'l':
		case 'L':
			nyx_serial_stick_right = now + NYX_SERIAL_HOLD_MS;
			break;
		case ' ':
		case '\r':
		case '\n':
		case 'e':
		case 'E':
			nyx_serial_btn_a = now + NYX_SERIAL_HOLD_MS;
			break;
		case 'b':
		case 'B':
		case 'q':
		case 'Q':
			nyx_serial_btn_b = now + NYX_SERIAL_HOLD_MS;
			break;
		default:
			break;
		}
	}

	if (nyx_serial_stick_up && !nyx_time_reached(nyx_serial_stick_up))
		nyx_pad.lstick_y = 0xF00;
	else
		nyx_serial_stick_up = 0;

	if (nyx_serial_stick_down && !nyx_time_reached(nyx_serial_stick_down))
		nyx_pad.lstick_y = 0x100;
	else
		nyx_serial_stick_down = 0;

	if (nyx_serial_stick_left && !nyx_time_reached(nyx_serial_stick_left))
		nyx_pad.lstick_x = 0x100;
	else
		nyx_serial_stick_left = 0;

	if (nyx_serial_stick_right && !nyx_time_reached(nyx_serial_stick_right))
		nyx_pad.lstick_x = 0xF00;
	else
		nyx_serial_stick_right = 0;

	if (nyx_serial_btn_a && !nyx_time_reached(nyx_serial_btn_a))
		nyx_pad.a = 1;
	else
		nyx_serial_btn_a = 0;

	if (nyx_serial_btn_b && !nyx_time_reached(nyx_serial_btn_b))
		nyx_pad.b = 1;
	else
		nyx_serial_btn_b = 0;

	/* t239 virtual input window. */
	if (nyx_vi_read(NYX_VI_OFF_MAGIC) == NYX_VI_MAGIC)
	{
		u32 left = nyx_vi_read(NYX_VI_OFF_BTNS_L);
		u32 right = nyx_vi_read(NYX_VI_OFF_BTNS_R);
		s32 lx = (s32)nyx_vi_read(NYX_VI_OFF_LX);
		s32 ly = (s32)nyx_vi_read(NYX_VI_OFF_LY);

		if (left & NYX_VI_L_UP)
			nyx_pad.lstick_y = 0xF00;
		if (left & NYX_VI_L_DOWN)
			nyx_pad.lstick_y = 0x100;
		if (left & NYX_VI_L_LEFT)
			nyx_pad.lstick_x = 0x100;
		if (left & NYX_VI_L_RIGHT)
			nyx_pad.lstick_x = 0xF00;
		if (lx > 0x2000)
			nyx_pad.lstick_x = 0xF00;
		else if (lx < -0x2000)
			nyx_pad.lstick_x = 0x100;
		if (ly > 0x2000)
			nyx_pad.lstick_y = 0xF00;
		else if (ly < -0x2000)
			nyx_pad.lstick_y = 0x100;
		if (right & NYX_VI_R_A)
			nyx_pad.a = 1;
		if (right & NYX_VI_R_B)
			nyx_pad.b = 1;
	}

	return &nyx_pad;
}

void jc_init_hw(void)
{
}

void jc_deinit(void)
{
}

jc_gamepad_rpt_t *jc_get_bt_pairing_info(bool *is_l_hos, bool *is_r_hos)
{
	if (is_l_hos)
		*is_l_hos = false;
	if (is_r_hos)
		*is_r_hos = false;
	return NULL;
}

u8 btn_read_vol(void)
{
	return 0;
}

u8 btn_wait(void)
{
	for (;;)
	{
		int c = nyx_uart_getc();

		if (c >= 0)
			return BTN_POWER;

		if (nyx_vi_read(NYX_VI_OFF_MAGIC) == NYX_VI_MAGIC)
		{
			u32 bits = nyx_vi_read(NYX_VI_OFF_BTNS_L) |
				   nyx_vi_read(NYX_VI_OFF_BTNS_R);
			if (bits != 0)
				return BTN_POWER;
		}
		msleep(2);
	}
}

/* Touch via tegra_slopemu's t239-virtual-input MMIO page (0x1fff0000). */
static touch_info_t nyx_touch_info;
static bool nyx_touch_down;
static u16 nyx_touch_last_x;
static u16 nyx_touch_last_y;

int touch_power_on(void)
{
	nyx_touch_down = false;
	return 0;
}

void touch_power_off(void)
{
	nyx_touch_down = false;
}

int touch_poll(touch_event_t *event)
{
	if (!event)
		return 0;

	if (nyx_vi_read(NYX_VI_OFF_MAGIC) != NYX_VI_MAGIC)
		return 0;

	u32 count = nyx_vi_read(0x04U);
	memset(event, 0, sizeof(*event));

	if (count != 0)
	{
		u32 rx = nyx_vi_read(0x20U);
		u32 ry = nyx_vi_read(0x24U);
		if (rx > 0x7FFFU) rx = 0x7FFFU;
		if (ry > 0x7FFFU) ry = 0x7FFFU;
		/* Map both absolute endpoints to valid LVGL pixels. */
		u16 x = (u16)((rx * (NYX_NATIVE_WIDTH - 1U) + 0x3FFFU) / 0x7FFFU);
		u16 y = (u16)((ry * (NYX_NATIVE_HEIGHT - 1U) + 0x3FFFU) / 0x7FFFU);
		event->raw[0] = nyx_touch_down ? FTS4_EV_MULTI_TOUCH_MOTION : FTS4_EV_MULTI_TOUCH_ENTER;
		event->x = x;
		event->y = y;
		event->z = 64;
		event->touch = true;
		event->finger = 0;
		nyx_touch_down = true;
		nyx_touch_last_x = x;
		nyx_touch_last_y = y;
		return 1;
	}

	if (nyx_touch_down)
	{
		event->raw[0] = FTS4_EV_MULTI_TOUCH_LEAVE;
		event->x = nyx_touch_last_x;
		event->y = nyx_touch_last_y;
		event->touch = false;
		event->finger = 0;
		nyx_touch_down = false;
		return 1;
	}

	return 0;
}

touch_info_t *touch_get_chip_info(void)
{
	memset(&nyx_touch_info, 0, sizeof(nyx_touch_info));
	return &nyx_touch_info;
}

touch_panel_info_t *touch_get_panel_vendor(void)
{
	return NULL;
}

int touch_get_fw_info(touch_fw_info_t *fw)
{
	if (fw)
		memset(fw, 0, sizeof(*fw));
	return 1;
}

int touch_execute_autotune(void)
{
	return 0;
}

int touch_panel_ito_test(u8 *err)
{
	if (err)
		*err = 0;
	return 0;
}

int touch_sense_enable(void)
{
	return 0;
}

/* ------------------------------------------------------------------ */
/* Sensors, power and RTC                                             */

/* slopemu completes normal-mode I2C commands synchronously. */
static int sensor_read(uptr base, u8 addr, u8 reg, unsigned bytes)
{
	volatile u32 *bus = (volatile u32 *)base;
	bus[1] = addr << 1;
	bus[3] = reg;
	bus[0] = 1U << 9;
	if (bus[7] & 15) return -1;
	bus[1] = (addr << 1) | 1;
	bus[0] = (1U << 9) | (1U << 6) | ((bytes - 1) << 1);
	return (bus[7] & 15) ? -1 : (int)bus[3];
}

u16 tmp451_get_soc_temp(bool integer)
{
	int temp = sensor_read(0x031c0000, 0x4c, 1, 1);
	if (temp < 0) return 0;
	return integer ? temp : temp << 8;
}

void tmp451_init(void)
{
}

void tmp451_end(void)
{
}

void fan_set_from_temp(u32 temp)
{
	(void)temp;
}

int max17050_get_version(u32 *value)
{
	int version = sensor_read(0x0c250000, 0x36, 0x21, 2);
	if (version < 0) return 1;
	if (value) *value = version;
	return 0;
}

int max17050_get_property(enum MAX17050_reg reg, int *value)
{
	u8 address = reg == MAX17050_MinVolt || reg == MAX17050_MaxVolt ? MAX17050_MinMaxVolt : reg;
	int raw = sensor_read(0x0c250000, 0x36, address, 2);
	if (!value || raw < 0) return 1;
	switch (reg)
	{
	case MAX17050_RepSOC: *value = raw; break;
	case MAX17050_RepCap:
	case MAX17050_FullCAP:
	case MAX17050_DesignCap: *value = raw / 2; break;
	case MAX17050_MinVolt: *value = (raw & 255) * 20; break;
	case MAX17050_MaxVolt: *value = (raw >> 8) * 20; break;
	case MAX17050_V_empty: *value = (raw >> 7) * 10; break;
	case MAX17050_OCVInternal:
	case MAX17050_VCELL:
	case MAX17050_AvgVCELL: *value = (raw >> 3) * 625 / 1000; break;
	case MAX17050_TEMP: *value = (s16)raw * 10 / 256; break;
	case MAX17050_Current:
	case MAX17050_AvgCurrent: *value = (s16)raw * 15625 / 100; break;
	default: return 1;
	}
	return 0;
}

void max17050_fix_configuration(void)
{
}

void max17050_dump_regs(void *buf)
{
	if (buf)
		memset(buf, 0, 0x200);
}

int ounce_charger_input(void)
{
	/* MAX77986 CHG_INT_OK bit 6 is CHGIN_OK. */
	if (sensor_read(0x03190000, 0x6b, 0x00, 1) != 0x86) return -1;
	int status = sensor_read(0x03190000, 0x6b, 0x12, 1);
	return status < 0 ? -1 : !!(status & BIT(6));
}

int bq24193_get_version(u32 *value)
{
	if (value)
		*value = 0;
	return 0;
}

int bq24193_get_property(enum BQ24193_reg_prop prop, int *value)
{
	(void)prop;
	if (value)
		*value = 0;
	return 0;
}

void bq24193_enable_charger(void)
{
}

void bq24193_fake_battery_removal(void)
{
}

int bm92t36_get_version(u32 *value)
{
	if (value)
		*value = 0;
	return 0;
}

void bm92t36_get_source_info(bool *inserted, usb_pd_objects_t *usb_pd)
{
	if (inserted)
		*inserted = false;
	if (usb_pd)
		memset(usb_pd, 0, sizeof(*usb_pd));
}

/* ARM SYS_TIME returns UTC seconds since 1970. */

static void nyx_epoch_to_date(u32 epoch, rtc_time_t *time)
{
	u32 days;
	u32 z;
	u32 era;
	u32 doe;
	u32 yoe;
	u32 doy;
	u32 mp;
	u32 y;
	u32 d;
	u32 m;

	time->sec = (u8)(epoch % 60U);
	epoch /= 60U;
	time->min = (u8)(epoch % 60U);
	epoch /= 60U;
	time->hour = (u8)(epoch % 24U);
	days = epoch / 24U;

	/* Civil date from days since 1970-01-01. */
	z = days + 719468U;
	era = z / 146097U;
	doe = z - era * 146097U;
	yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
	y = yoe + era * 400U;
	doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
	mp = (5U * doy + 2U) / 153U;
	d = doy - (153U * mp + 2U) / 5U + 1U;
	m = mp < 10U ? mp + 3U : mp - 9U;
	if (m <= 2U)
		y++;
	time->year = (u16)y;
	time->month = (u8)m;
	time->day = (u8)d;
	time->weekday = (u8)((days + 4U) % 7U);
}

u32 max77620_rtc_date_to_epoch(const rtc_time_t *time)
{
	u32 year;
	u32 month;
	u32 epoch;

	if (!time)
		return 0;

	year = time->year;
	month = time->month;
	if (month < 3U)
	{
		month += 12U;
		year--;
	}
	epoch = 365U * year + year / 4U - year / 100U + year / 400U;
	epoch += (30U * month) + (3U * (month + 1U) / 5U) + time->day;
	epoch -= 719561U;
	epoch *= 86400U;
	epoch += 3600U * time->hour + 60U * time->min + time->sec;
	return epoch;
}

void max77620_rtc_get_time(rtc_time_t *time)
{
	if (time)
		nyx_epoch_to_date((u32)host_call(0x11, NULL), time);
}

static int clock_offset;
static bool clock_dst;

void max77620_rtc_get_time_adjusted(rtc_time_t *time)
{
	if (!time) return;
	u32 now = (u32)host_call(0x11, NULL);
	nyx_epoch_to_date(now, time);
	if (!clock_offset) return;
	/* Match Nyx's date range when storing the manual clock offset. */
	u16 md = (time->month << 8) | time->day;
	if (clock_dst && md >= 0x31C && md < 0xA1C)
		now += 3600;
	nyx_epoch_to_date(now + clock_offset, time);
}

void max77620_rtc_set_epoch_offset(int offset)
{
	clock_offset = offset == 1 ? 0 : offset;
}

void max77620_rtc_set_auto_dst(bool enable)
{
	clock_dst = enable;
}

/* ------------------------------------------------------------------ */
/* Hardware and HOS stubs                                             */

u32 ounce_memory_profile(void)
{
	volatile t239_mailbox_t *mb = (volatile t239_mailbox_t *)(uptr)T239_MAILBOX_ADDR;
	u32 gib = mb->ram_gib;
	u32 part = *(volatile u32 *)(uptr)T239_PROFILE_ADDR;
	if (gib != 12 || part > 3) part = 0;
	return (part << 8) | gib;
}

void ounce_report(u32 wait)
{
	int soc = 0, mv = 0;
	max17050_get_property(MAX17050_RepSOC, &soc);
	max17050_get_property(MAX17050_VCELL, &mv);
	u32 config = ounce_memory_profile();
	nyx_uart_puts("NYX T239 FDT GiB=");
	nyx_uart_put_dec(config & 255);
	nyx_uart_puts(" profile=");
	nyx_uart_put_dec((config >> 8) & 255);
	nyx_uart_puts(" bootwait=");
	nyx_uart_put_dec(wait);
	nyx_uart_puts(" temp=");
	nyx_uart_put_dec(tmp451_get_soc_temp(true));
	nyx_uart_puts(" charge=");
	nyx_uart_put_dec(soc >> 8);
	nyx_uart_puts(" mV=");
	nyx_uart_put_dec(mv);
	nyx_uart_puts(" charger=");
	int input = ounce_charger_input();
	nyx_uart_puts(input < 0 ? "unknown" : input ? "attached" : "detached");
	nyx_uart_puts(" epoch=");
	nyx_uart_put_dec(host_call(0x11, NULL));
	nyx_uart_putc('\n');
}

u32 hw_get_chip_id(void)
{
	static bool logged;

	if (!logged)
	{
		nyx_uart_puts("NYX compat init\n");
		logged = true;
	}
	return 239; /* Board ID, not an X1 HIDREV value. */
}

void hw_deinit(bool keep_display)
{
	(void)keep_display;
}

u32 fuse_read_hw_state(void)
{
	return 0;
}

bool fuse_check_patched_rcm(void)
{
	return false;
}

void fuse_force_8gb_dramid(void)
{
}

u32 fuse_read_dramid(bool raw_id)
{
	(void)raw_id;
	return 0;
}

u32 fuse_read_hw_type(void)
{
	return 0;
}

u32 fuse_read_odm(u32 idx)
{
	(void)idx;
	return 0;
}

u32 fuse_read_odm_keygen_rev(void)
{
	return 0;
}

u32 fuse_read_array(u32 *words)
{
	(void)words;
	return 0;
}

int fuse_read_ipatch(void (*ipatch)(u32 offset, u32 value))
{
	(void)ipatch;
	return 0;
}

int fuse_read_evp_thunk(u32 *iram_evp_thunks, u32 *iram_evp_thunks_len)
{
	(void)iram_evp_thunks;
	(void)iram_evp_thunks_len;
	return 0;
}

int kfuse_read(u32 *buf)
{
	if (buf)
		memset(buf, 0, 0x100);
	return 0;
}

void bpmp_mmu_maintenance(u32 op, bool force)
{
	(void)op;
	(void)force;
}

void bpmp_mmu_enable(void)
{
}

void bpmp_mmu_disable(void)
{
}

void bpmp_clk_rate_relaxed(bool enable)
{
	(void)enable;
}

void bpmp_clk_rate_get(void)
{
}

void bpmp_clk_rate_set(bpmp_freq_t fid)
{
	(void)fid;
}

void bpmp_halt(void)
{
	for (;;)
		__asm__ volatile("wfe");
}

void ccplex_boot_cpu0(u32 entry, bool lock)
{
	(void)entry;
	(void)lock;
}

void ccplex_powergate_cpu0(void)
{
}

int minerva_init(minerva_str_t *mtc_str)
{
	(void)mtc_str;
	return 0;
}

void minerva_change_freq(minerva_freq_t freq)
{
	(void)freq;
}

void minerva_periodic_training(void)
{
}

emc_mr_data_t sdram_read_mrx(emc_mr_t mrx)
{
	emc_mr_data_t data;

	(void)mrx;
	memset(&data, 0, sizeof(data));
	return data;
}

u8 i2c_recv_byte(u32 i2c_idx, u32 dev_addr, u32 reg)
{
	(void)i2c_idx;
	(void)dev_addr;
	(void)reg;
	return 0;
}

int se_aes_crypt_cbc(u32 ks, int enc, void *dst, const void *src, u32 size)
{
	(void)ks;
	(void)enc;
	(void)dst;
	(void)src;
	(void)size;
	return 1;
}

void se_aes_key_clear(u32 ks)
{
	(void)ks;
}

void se_aes_iv_clear(u32 ks)
{
	(void)ks;
}

int se_rng_pseudo(void *dst, u32 size)
{
	static u32 state = 0x12345678U;
	u8 *out = (u8 *)dst;

	for (u32 i = 0; i < size; i++)
	{
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		out[i] = (u8)state;
	}
	return 0;
}

int se_sha_hash_256_async(void *hash, const void *src, u32 size)
{
	(void)src;
	(void)size;
	if (hash)
		memset(hash, 0, 32);
	return 0;
}

int se_sha_hash_256_oneshot(void *hash, const void *src, u32 size)
{
	(void)src;
	(void)size;
	if (hash)
		memset(hash, 0, 32);
	return 0;
}

int se_sha_hash_256_finalize(void *hash)
{
	if (hash)
		memset(hash, 0, 32);
	return 0;
}

/* Mesosphere accepts EL1 with the MMU off. */
void ounce_boot_stock(void)
{
	const char name[] = "mesosphere-kips.bin";
	u64 args[] = {(uptr)name, 1, sizeof(name) - 1};
	long fd = host_call(1, args);
	if (fd < 0)
		return;

	u64 handle[] = {fd};
	long size = host_call(12, handle);
	u64 read_args[] = {fd, T239_KERNEL_BASE, size};
	const u32 *entry = (const u32 *)T239_KERNEL_BASE;
	bool valid = size >= 12 && size <= IPL_HEAP_START - T239_KERNEL_BASE &&
		!host_call(6, read_args) && entry[1] == 0x3153534D && /* MSS1 */
		(entry[0] >> 26) == 5 && (entry[0] & 0x03ffffff) >= 3 &&
		(entry[0] & 0x03ffffff) * 4 <= size - 4 && entry[2] >= 12 && entry[2] <= size - 4;
	host_call(2, handle);
	if (!valid)
		return;

	sd_end();
	nvdisplay_t239_stop();
	nyx_uart_puts("NYX Stock handoff to Ozone\n");
	asm volatile("msr daifset, #15; dsb sy; ic iallu; dsb sy; isb;"
		"mov x0, xzr; mov x1, xzr; mov x2, xzr; mov x3, xzr; br %0"
		:: "r"(entry) : "x0", "x1", "x2", "x3", "memory");
	__builtin_unreachable();
}

void power_set_state(power_state_t state)
{
	nyx_uart_puts("NYX power_set_state ");
	nyx_uart_put_dec((u32)state);
	nyx_uart_putc('\n');
	sd_end();
	/* virt,virtualization=on selects the SMC conduit for PSCI. */
	register u64 function asm("x0") =
		(state == POWER_OFF || state == POWER_OFF_RESET) ? 0x84000008 : 0x84000009;
	asm volatile("smc #0" : "+r"(function) :: "x1", "x2", "x3", "memory");
	for (;;)
		__asm__ volatile("wfe");
}

u8 *cal0_buf = NULL;
u32 pkg2_newkern_ini1_start;
u32 pkg2_newkern_ini1_end;

void hos_eks_clear(u32 mkey)
{
	(void)mkey;
}

int hos_keygen(pkg1_eks_t *eks, u32 mkey, tsec_ctxt_t *tsec_ctxt)
{
	(void)eks;
	(void)mkey;
	(void)tsec_ctxt;
	return 1;
}

int hos_bis_keygen(void)
{
	return 1;
}

void hos_bis_keys_clear(void)
{
}

int hos_dump_cal0(void)
{
	return 1;
}

const pkg1_id_t *pkg1_identify(u8 *pkg1, char *build_date)
{
	(void)pkg1;
	if (build_date)
		build_date[0] = '\0';
	return NULL;
}

bool pkg1_decrypt(const pkg1_id_t *id, u8 *pkg1)
{
	(void)id;
	(void)pkg1;
	return false;
}

const u8 *pkg1_unpack(void *wm_dst, void *sm_dst, void *ldr_dst,
		      const pkg1_id_t *id, u8 *pkg1)
{
	(void)wm_dst;
	(void)sm_dst;
	(void)ldr_dst;
	(void)id;
	(void)pkg1;
	return NULL;
}

void pkg2_get_newkern_info(u8 *kern_data)
{
	(void)kern_data;
}

u32 pkg2_calc_kip1_size(pkg2_kip1_t *kip1)
{
	(void)kip1;
	return 0;
}

pkg2_hdr_t *pkg2_decrypt(void *data, u8 mkey)
{
	(void)data;
	(void)mkey;
	return NULL;
}
