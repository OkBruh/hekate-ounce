/*
 * Menu source and menu loop for BOARD=tegra239, drawn with the
 * upstream hekate TUI. See bdk/storage/menu_t239.h for the contract.
 *
 * The menu items follow _launch_config in bootloader/main.c. The
 * rendering and input loop are bootloader/gfx/tui.c tui_do_menu. The
 * tegra239 specific parts are the ramfb 720x1280 setup, the FAT16 ini
 * and payload bridge from earlier stages, the built-in entry list
 * used when no storage is present, and the compat shim that supplies
 * timers, heap, buttons and battery values to the upstream sources.
 */

#include <storage/menu_t239.h>
#include <storage/fat_t239.h>
#include <storage/payload_t239.h>
#include <soc/hw_init_t239.h>
#include <board/tegra239/board_t239.h>
#include <board/tegra239/compat_t239.h>
#include <display/ramfb_t239.h>
#include <gfx.h>
#include <tui.h>

#define MENU_T239_CONFIG_VALUE_MAX 64U
#define MENU_T239_NAME_MAX 32U
#define MENU_T239_FILEPATH_MAX 64U
#define MENU_T239_UI_WIDTH 720U
#define MENU_T239_UI_HEIGHT 1280U
/* 5 fixed items, MENU_T239_MAX_ENTRIES configs, one fallback caption
 * and one MENT_END slot. */
#define MENU_T239_MENT_SLOTS (MENU_T239_MAX_ENTRIES + 7U)

/* One config entry. Upstream uses ini_sec_t here; on tegra239 the
 * parser stores the same name and filepath pair in this struct. */
struct menu_t239_entry
{
	char name[MENU_T239_NAME_MAX + 1U];
	char filepath[MENU_T239_FILEPATH_MAX + 1U];
};

/* Built-in entries used when no storage is present. */
static const char *const menu_t239_builtin_names[] = {
	"CFW (SYSNAND)",
	"CFW (EMUNAND)",
	"Stock (SYSNAND)",
	"Stock (EMUNAND)",
	"Payloads",
	"Reboot Options",
	"Console Info",
	"Power Off",
};

static struct menu_t239_entry menu_t239_entries[MENU_T239_MAX_ENTRIES];
static ment_t menu_t239_ments[MENU_T239_MENT_SLOTS];
static char menu_t239_autoboot[MENU_T239_CONFIG_VALUE_MAX + 1U];
static char menu_t239_autobootlist[MENU_T239_CONFIG_VALUE_MAX + 1U];
static sdhci_t239_storage_t *menu_t239_storage;

static void print_hex64(u64 value)
{
	static const char hex[] = "0123456789abcdef";
	s32 shift;

	uart_t239_send("0x");
	for (shift = 60; shift >= 0; shift -= 4)
		uart_t239_putc(hex[(value >> (u32)shift) & 0xFU]);
}

static int fail(const char *stage)
{
	uart_t239_send("MENU FAIL ");
	uart_t239_send(stage);
	uart_t239_putc('\n');
	return (-1);
}

static void print_dec32(u32 value)
{
	char digits[10];
	u32 count = 0;

	if (value == 0)
	{
		uart_t239_putc('0');
		return;
	}
	while (value != 0)
	{
		digits[count] = (char)('0' + (value % 10U));
		count++;
		value /= 10U;
	}
	while (count != 0)
	{
		count--;
		uart_t239_putc(digits[count]);
	}
}

static int is_space_byte(u8 c)
{
	return (c == ' ' || c == '\t' || c == '\r');
}

static void trim_range(const u8 *buf, u32 *start, u32 *end)
{
	while (*start < *end && is_space_byte(buf[*start]))
		(*start)++;
	while (*end > *start && is_space_byte(buf[*end - 1U]))
		(*end)--;
}

/* Compare a bounded range in buf with a NUL terminated string. */
static int range_equals_cstr(const u8 *buf, u32 start, u32 end, const char *text)
{
	u32 i;

	for (i = 0; text[i] != '\0'; i++)
	{
		if (start + i >= end || buf[start + i] != (u8)text[i])
			return (0);
	}
	return (start + i == end);
}

static u32 cstr_len(const char *text)
{
	u32 len = 0;

	while (text[len] != '\0')
		len++;
	return (len);
}

static int cstr_equals_range(const char *text, const u8 *buf, u32 start, u32 end)
{
	return (range_equals_cstr(buf, start, end, text));
}

static void copy_range(char *dest, u32 dest_size, const u8 *buf, u32 start, u32 end)
{
	u32 len = end - start;
	u32 i;

	if (dest_size == 0)
		return;
	if (len >= dest_size)
		len = dest_size - 1U;
	for (i = 0; i < len; i++)
		dest[i] = (char)buf[start + i];
	dest[len] = '\0';
}

static void copy_cstr(char *dest, u32 dest_size, const char *src)
{
	u32 i = 0;

	if (dest_size == 0)
		return;
	while (src[i] != '\0' && i < dest_size - 1U)
	{
		dest[i] = src[i];
		i++;
	}
	dest[i] = '\0';
}

static void clear_entries(void)
{
	u32 i;
	u32 j;

	for (i = 0; i < MENU_T239_MAX_ENTRIES; i++)
	{
		for (j = 0; j <= MENU_T239_NAME_MAX; j++)
			menu_t239_entries[i].name[j] = '\0';
		for (j = 0; j <= MENU_T239_FILEPATH_MAX; j++)
			menu_t239_entries[i].filepath[j] = '\0';
	}
	for (i = 0; i <= MENU_T239_CONFIG_VALUE_MAX; i++)
	{
		menu_t239_autoboot[i] = '\0';
		menu_t239_autobootlist[i] = '\0';
	}
}

static void build_builtin_entries(u32 *entry_count_out)
{
	u32 count = sizeof(menu_t239_builtin_names) /
		    sizeof(menu_t239_builtin_names[0]);
	u32 i;

	if (count > MENU_T239_MAX_ENTRIES)
		count = MENU_T239_MAX_ENTRIES;
	for (i = 0; i < count; i++)
	{
		copy_cstr(menu_t239_entries[i].name,
			  sizeof(menu_t239_entries[i].name),
			  menu_t239_builtin_names[i]);
		menu_t239_entries[i].filepath[0] = '\0';
	}
	*entry_count_out = count;
}

/*
 * Parse buf[0..len) as ini text. On success stores the payload
 * entry count in *entry_count_out and returns 0. On failure
 * prints MENU FAIL and returns nonzero.
 */
static int parse_ini(const u8 *buf, u32 len, u32 *entry_count_out)
{
	u32 pos = 0;
	u32 entry_count = 0;
	int in_config = 0;
	s32 current_entry = -1;

	while (pos < len)
	{
		u32 line_start = pos;
		u32 line_end;

		while (pos < len && buf[pos] != (u8)'\n')
			pos++;
		line_end = pos;
		if (pos < len)
			pos++;

		trim_range(buf, &line_start, &line_end);
		if (line_start >= line_end)
			continue;
		if (buf[line_start] == (u8)';' ||
		    buf[line_start] == (u8)'#')
			continue;

		if (buf[line_start] == (u8)'[')
		{
			u32 close = line_start + 1U;
			u32 name_start;
			u32 name_end;

			while (close < line_end && buf[close] != (u8)']')
				close++;
			if (close >= line_end)
				return (fail("bad-section"));
			name_start = line_start + 1U;
			name_end = close;
			trim_range(buf, &name_start, &name_end);
			if (name_start >= name_end)
				return (fail("bad-section"));

			if (cstr_equals_range("config", buf, name_start, name_end))
			{
				in_config = 1;
				current_entry = -1;
			}
			else
			{
				if ((name_end - name_start) > MENU_T239_NAME_MAX)
					return (fail("entry-name-too-long"));
				if (entry_count >= MENU_T239_MAX_ENTRIES)
					return (fail("too-many-entries"));
				copy_range(menu_t239_entries[entry_count].name,
					   sizeof(menu_t239_entries[entry_count].name),
					   buf, name_start, name_end);
				menu_t239_entries[entry_count].filepath[0] = '\0';
				current_entry = (s32)entry_count;
				entry_count++;
				in_config = 0;
			}
			continue;
		}

		{
			u32 eq = line_start;
			u32 key_start;
			u32 key_end;
			u32 val_start;
			u32 val_end;

			while (eq < line_end && buf[eq] != (u8)'=')
				eq++;
			if (eq >= line_end)
				continue;
			key_start = line_start;
			key_end = eq;
			val_start = eq + 1U;
			val_end = line_end;
			trim_range(buf, &key_start, &key_end);
			trim_range(buf, &val_start, &val_end);
			if (key_start >= key_end)
				continue;

			if (in_config)
			{
				if (cstr_equals_range("autoboot", buf, key_start, key_end))
					copy_range(menu_t239_autoboot, sizeof(menu_t239_autoboot),
						   buf, val_start, val_end);
				else if (cstr_equals_range("autobootlist", buf, key_start, key_end) ||
					 cstr_equals_range("autoboot_list", buf, key_start, key_end))
					copy_range(menu_t239_autobootlist, sizeof(menu_t239_autobootlist),
						   buf, val_start, val_end);
			}
			else if (current_entry >= 0)
			{
				if (cstr_equals_range("filepath", buf, key_start, key_end))
					copy_range(menu_t239_entries[current_entry].filepath,
						   sizeof(menu_t239_entries[current_entry].filepath),
						   buf, val_start, val_end);
			}
		}
	}

	*entry_count_out = entry_count;
	return (0);
}

static void print_entry_lines(u32 entry_count)
{
	u32 i;

	for (i = 0; i < entry_count; i++)
	{
		uart_t239_send("MENU ");
		print_dec32(i);
		uart_t239_putc(' ');
		uart_t239_send(menu_t239_entries[i].name);
		uart_t239_send(" filepath=");
		if (menu_t239_entries[i].filepath[0] != '\0')
			uart_t239_send(menu_t239_entries[i].filepath);
		else
			uart_t239_putc('-');
		uart_t239_putc('\n');
	}
}

static void print_menu_entries(u32 entry_count)
{
	uart_t239_send("MENU config autoboot=");
	if (menu_t239_autoboot[0] != '\0')
		uart_t239_send(menu_t239_autoboot);
	else
		uart_t239_putc('-');
	uart_t239_send(" autobootlist=");
	if (menu_t239_autobootlist[0] != '\0')
		uart_t239_send(menu_t239_autobootlist);
	else
		uart_t239_putc('-');
	uart_t239_putc('\n');

	uart_t239_send("MENU entries=");
	print_dec32(entry_count);
	uart_t239_putc('\n');

	print_entry_lines(entry_count);
}

/*
 * First autobootlist entry wins. The value is a comma separated name
 * list. Only the part before the first comma is used, with
 * surrounding spaces cut. Returns 0 and stores the index in
 * *selected_out, or prints MENU FAIL autobootlist-not-found and
 * returns nonzero.
 */
static int resolve_autobootlist(u32 entry_count, u32 *selected_out)
{
	u32 name_len = 0;
	u32 name_start = 0;
	u32 i;

	*selected_out = 0;
	if (menu_t239_autobootlist[0] == '\0')
		return (0);

	while (menu_t239_autobootlist[name_len] != '\0' &&
	       menu_t239_autobootlist[name_len] != ',')
		name_len++;
	while (name_start < name_len &&
	       (menu_t239_autobootlist[name_start] == ' ' ||
		menu_t239_autobootlist[name_start] == '\t'))
		name_start++;
	while (name_len > name_start &&
	       (menu_t239_autobootlist[name_len - 1U] == ' ' ||
		menu_t239_autobootlist[name_len - 1U] == '\t'))
		name_len--;

	if (name_len == name_start)
		return (0);

	for (i = 0; i < entry_count; i++)
	{
		u32 entry_len = cstr_len(menu_t239_entries[i].name);
		u32 j;
		int match = (entry_len == (name_len - name_start));

		for (j = 0; match && j < entry_len; j++)
		{
			if (menu_t239_entries[i].name[j] !=
			    menu_t239_autobootlist[name_start + j])
				match = 0;
		}
		if (match)
		{
			*selected_out = i;
			return (0);
		}
	}
	return (fail("autobootlist-not-found"));
}

/*
 * Empty directory handlers. tegra239 has no FAT directory listing, so
 * both match the upstream failed path: clear the screen, print the
 * upstream message in the upstream color and wait for a key.
 */
static void menu_t239_launch_payloads(void *unused)
{
	(void)unused;
	gfx_clear_grey(0x1B);
	gfx_con_setpos(0, 0);
	EPRINTF("No payloads found.");
	btn_wait();
}

static void menu_t239_launch_ini_list(void *unused)
{
	(void)unused;
	gfx_clear_grey(0x1B);
	gfx_con_setpos(0, 0);
	EPRINTF("No .ini files in bootloader/ini!");
	btn_wait();
}

/*
 * Build the Launch configurations menu the same way _launch_config
 * does in bootloader/main.c: Back, separator, the two handlers, a
 * separator, then one MENT_DATA row per config or the yellow
 * "No main configs found..." caption, and a MENT_END terminator.
 */
static void menu_t239_build_menu(menu_t *menu, u32 entry_count)
{
	ment_t *ments = menu_t239_ments;
	u32 idx = 0;
	u32 i;

	for (i = 0; i < MENU_T239_MENT_SLOTS; i++)
	{
		ments[i].type    = MENT_END;
		ments[i].caption = NULL;
		ments[i].color   = 0;
		ments[i].data    = NULL;
		ments[i].handler = NULL;
	}

	ments[0].type    = MENT_BACK;
	ments[0].caption = "Back";

	ments[1].type    = MENT_CHGLINE;

	ments[2].type    = MENT_HANDLER;
	ments[2].caption = "Payloads...";
	ments[2].handler = menu_t239_launch_payloads;

	ments[3].type    = MENT_HANDLER;
	ments[3].caption = "More configs...";
	ments[3].handler = menu_t239_launch_ini_list;

	ments[4].type    = MENT_CHGLINE;

	idx = 5;
	if (entry_count == 0)
	{
		ments[idx].type    = MENT_CAPTION;
		ments[idx].caption = "No main configs found...";
		ments[idx].color   = TXT_CLR_WARNING;
		idx++;
	}
	else
	{
		for (i = 0; i < entry_count && i < MENU_T239_MAX_ENTRIES; i++)
		{
			ments[idx].type    = MENT_DATA;
			ments[idx].caption = menu_t239_entries[i].name;
			ments[idx].data    = &menu_t239_entries[i];
			idx++;
		}
	}
	ments[idx].type = MENT_END;

	menu->ents    = ments;
	menu->caption = "Launch configurations";
	menu->x       = 0;
	menu->y       = 0;
}

int menu_t239_run(sdhci_t239_storage_t *storage)
{
	const u8 *ini_buf = NULL;
	u32 ini_len = 0;
	u32 entry_count = 0;
	u32 selected = 0;
	u32 items;
	struct ramfb_t239_info fb;
	menu_t menu;

	clear_entries();

	if (storage == NULL)
	{
		build_builtin_entries(&entry_count);
		uart_t239_send("MENU builtin entries=");
		print_dec32(entry_count);
		uart_t239_putc('\n');
		print_entry_lines(entry_count);
	}
	else
	{
		/* Stage 5 ini source. FAT failures already printed FAT FAIL. */
		if (fat_t239_read_hekate_ipl_ini(storage, &ini_buf, &ini_len) != 0)
			return (-1);
		if (ini_buf == NULL)
			ini_len = 0;

		if (parse_ini(ini_buf, ini_len, &entry_count) != 0)
			return (-1);

		if (entry_count == 0)
			return (fail("no-sections"));

		print_menu_entries(entry_count);

		if (resolve_autobootlist(entry_count, &selected) != 0)
			return (-1);
	}

	uart_t239_send("MENU selected index=");
	print_dec32(selected);
	uart_t239_send(" name=");
	uart_t239_send(menu_t239_entries[selected].name);
	uart_t239_putc('\n');

	/* Bring up the upstream hekate TUI on the 720x1280 ramfb. */
	t239_compat_init();
	if (ramfb_t239_init(&fb, MENU_T239_UI_WIDTH, MENU_T239_UI_HEIGHT) != 0)
		return (fail("display-ramfb-init"));
	gfx_init_ctxt(fb.fb, fb.width, fb.height, fb.stride / 4U);
	gfx_con_init();

	uart_t239_send("MENU display ramfb ");
	print_dec32(fb.width);
	uart_t239_putc('x');
	print_dec32(fb.height);
	uart_t239_send(" fb=");
	print_hex64((u64)(uptr)fb.fb);
	uart_t239_putc('\n');

	items = 3U + entry_count;
	uart_t239_send("MENU tui caption=Launch configurations items=");
	print_dec32(items);
	uart_t239_putc('\n');

	menu_t239_build_menu(&menu, entry_count);
	menu_t239_storage = storage;

	for (;;)
	{
		struct menu_t239_entry *entry = (struct menu_t239_entry *)tui_do_menu(&menu);

		if (entry == NULL)
		{
			uart_t239_send("MENU back\n");
			continue;
		}

		uart_t239_send("MENU activate name=");
		uart_t239_send(entry->name);
		uart_t239_send(" filepath=");
		if (entry->filepath[0] != '\0')
			uart_t239_send(entry->filepath);
		else
			uart_t239_putc('-');
		uart_t239_putc('\n');

		if (menu_t239_storage != NULL && entry->filepath[0] != '\0')
		{
			if (payload_t239_load_and_jump_from_filepath(
				    menu_t239_storage, entry->filepath) != 0)
			{
				fail("payload-launch");
				gfx_con.mute = false;
				gfx_printf("\nPress any key...\n");
				btn_wait();
			}
		}
		else
		{
			uart_t239_send("MENU no-payload name=");
			uart_t239_send(entry->name);
			uart_t239_putc('\n');
		}
	}
}
