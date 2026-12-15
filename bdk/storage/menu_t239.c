/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 */

/*
 * Stage 4 UART text menu parse for BOARD=tegra239, no display,
 * with the stage 5 ini source, the stage 6 FAT payload source and
 * the stage 7 FAKE UART key selection added at the end.
 * Reads hekate_ipl.ini from the FAKECARD FAT16 volume through
 * fat_t239.c, parses ini style sections, and prints one MENU line
 * per payload entry on UART. Selection uses the first entry of
 * the [config] autobootlist value when that value names a payload
 * section. Without autobootlist, or with an empty first entry,
 * the first payload section wins. The autoboot key is parsed and
 * printed. It does not select in this stage. The stage 4 raw
 * config window at host LBA 26624 is retired and no code reads it
 * anymore.
 *
 * Failures print MENU FAIL with a stage name and return nonzero
 * so main_t239 parks in its halt loop. The stages are
 * storage-null, bad-section, entry-name-too-long,
 * too-many-entries, no-sections, autobootlist-not-found and
 * missing-filepath. FAT read failures print FAT FAIL lines from
 * fat_t239.c and return before parsing or before launch.
 * No-sections means no payload section was parsed. The [config]
 * section alone does not count as a payload section.
 * Missing-filepath means the selected entry carries no filepath
 * value. Stage 6 launches the selected entry filepath file
 * through payload_t239_load_and_jump_from_filepath. Any entry
 * index can launch. The stage 3 raw FAKEPAYLD load is removed.
 *
 * Stage 7 FAKE UART key protocol. This protocol is invented for
 * this machine. It is not a retail claim and not an upstream
 * Hekate protocol. After the entries print and the autobootlist
 * value resolves the initial highlighted entry, the menu polls
 * the board UART for MENU_T239_UART_POLL_MS milliseconds.
 * Digit keys 1 to 9 move the highlight. Digit d highlights entry
 * index d minus 1, so key 2 highlights the second entry. A valid
 * digit prints MENU highlighted with the new index and name.
 * Carriage return and line feed both count as Enter and launch
 * the highlighted entry at once. A digit outside the entry count
 * prints MENU ignore key=<digit> and polling continues with the
 * highlight unchanged. All other bytes are ignored silently. If
 * Enter never arrives before the window ends, the highlighted
 * entry launches anyway. With no keypress at all that is the
 * stage 6 autobootlist selection, which is entry 0 for the
 * stage 6 smoke ini. The window is one overall deadline from
 * the prompt line. A digit does not restart it.
 */

#include <storage/menu_t239.h>
#include <storage/fat_t239.h>
#include <storage/payload_t239.h>
#include <soc/hw_init_t239.h>
#include <board/tegra239/board_t239.h>

#define MENU_T239_NAME_MAX     32U
#define MENU_T239_FILEPATH_MAX 64U
#define MENU_T239_CONFIG_VALUE_MAX 64U
/* Stage 7 FAKE UART poll window in milliseconds. Invented value. */
#define MENU_T239_UART_POLL_MS 3000U

struct menu_t239_entry
{
	char name[MENU_T239_NAME_MAX + 1U];
	char filepath[MENU_T239_FILEPATH_MAX + 1U];
};

static struct menu_t239_entry menu_t239_entries[MENU_T239_MAX_ENTRIES];
static char menu_t239_autoboot[MENU_T239_CONFIG_VALUE_MAX + 1U];
static char menu_t239_autobootlist[MENU_T239_CONFIG_VALUE_MAX + 1U];

static int fail(const char *stage)
{
	uart_t239_send("MENU FAIL ");
	uart_t239_send(stage);
	uart_t239_putc('\n');
	return -1;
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
			return 0;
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

static void print_menu_entries(u32 entry_count)
{
	u32 i;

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

/*
 * Generic timer reads for the stage 7 poll window. The frequency
 * comes from CNTFRQ_EL0 at runtime, with the board fallback tick
 * when the register reads zero. No timer interrupt or compare
 * register setup runs. The poll loop compares counter spans only.
 */
static u64 menu_t239_timer_freq(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(value));
	return (value);
}

static u64 menu_t239_timer_counter(void)
{
	u64 value = 0;

	__asm__ volatile("mrs %0, cntpct_el0" : "=r"(value));
	return (value);
}

/*
 * Stage 7 FAKE UART key poll. See the file header for the full
 * protocol. Prints the prompt line, then polls until Enter or
 * until the window ends. Returns the highlighted entry index to
 * launch. The caller keeps the stage 6 selected and filepath
 * gates after this returns.
 */
static u32 poll_uart_selection(u32 entry_count, u32 selected)
{
	u64 freq = menu_t239_timer_freq();
	u64 limit;
	u64 start;

	if (freq == 0)
		freq = (u64)TEGRA239_TICK_FREQ_HZ;
	limit = freq * (u64)MENU_T239_UART_POLL_MS / 1000U;

	uart_t239_send("MENU prompt FAKE keys 1-9 then Enter timeout_ms=");
	print_dec32(MENU_T239_UART_POLL_MS);
	uart_t239_putc('\n');

	start = menu_t239_timer_counter();
	while ((menu_t239_timer_counter() - start) < limit)
	{
		int c = uart_t239_try_getc();

		if (c < 0)
			continue;
		if (c == '\r' || c == '\n')
			break;
		if (c >= '1' && c <= '9')
		{
			u32 index = (u32)(c - '1');

			if (index < entry_count)
			{
				selected = index;
				uart_t239_send("MENU highlighted index=");
				print_dec32(selected);
				uart_t239_send(" name=");
				uart_t239_send(menu_t239_entries[selected].name);
				uart_t239_putc('\n');
			}
			else
			{
				uart_t239_send("MENU ignore key=");
				uart_t239_putc((char)c);
				uart_t239_putc('\n');
			}
		}
	}
	return (selected);
}

int menu_t239_parse_and_launch(sdhci_t239_storage_t *storage)
{
	const u8 *ini_buf = NULL;
	u32 ini_len = 0;
	u32 entry_count = 0;
	u32 selected = 0;
	u32 i;

	uart_t239_send("MENU UART text menu, no display\n");

	if (storage == NULL)
		return (fail("storage-null"));

	clear_entries();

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

	/*
	 * First autobootlist entry wins. The value is a comma
	 * separated name list in this stage. Only the part before
	 * the first comma is used, with surrounding spaces cut.
	 */
	if (menu_t239_autobootlist[0] != '\0')
	{
		u32 name_len = 0;
		u32 name_start = 0;
		int found = 0;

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

		if (name_len > name_start)
		{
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
					selected = i;
					found = 1;
					break;
				}
			}
			if (!found)
				return (fail("autobootlist-not-found"));
		}
	}

	/* Stage 7 FAKE UART keys may move the highlight. No keypress
	 * leaves the stage 6 autobootlist selection in place. */
	selected = poll_uart_selection(entry_count, selected);

	uart_t239_send("MENU selected index=");
	print_dec32(selected);
	uart_t239_send(" name=");
	uart_t239_send(menu_t239_entries[selected].name);
	uart_t239_putc('\n');

	if (menu_t239_entries[selected].filepath[0] == '\0')
		return (fail("missing-filepath"));

	/* Stage 6 FAT payload file for the selected entry. */
	return (payload_t239_load_and_jump_from_filepath(
		storage, menu_t239_entries[selected].filepath));
}
