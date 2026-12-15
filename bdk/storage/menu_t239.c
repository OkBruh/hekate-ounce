/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 */

/*
 * Stage 4 UART text menu parse for BOARD=tegra239, no display.
 * Reads the FAKE raw config window at MENU_T239_CONFIG_FIRST_LBA
 * through the stage 2 SDHCI reads, parses ini style sections, and
 * prints one MENU line per payload entry on UART. Selection uses
 * the first entry of the [config] autobootlist value when that
 * value names a payload section. Without autobootlist, or with an
 * empty first entry, the first payload section wins. The autoboot
 * key is parsed and printed. It does not select in this stage.
 *
 * Failures print MENU FAIL with a stage name and return nonzero
 * so main_t239 parks in its halt loop. The stages are
 * storage-null, read-config, missing-terminator, bad-section,
 * entry-name-too-long, too-many-entries, no-sections,
 * autobootlist-not-found and unsupported-index.
 * Missing-terminator means no NUL byte exists in the 8 sector
 * window. No-sections means no payload section was parsed. The
 * [config] section alone does not count as a payload section.
 * Unsupported-index means the selected payload entry index is
 * not 0. Only index 0 maps to FAKEPAYLD in this stage, through
 * payload_t239_load_and_jump from stage 3.
 */

#include <storage/menu_t239.h>
#include <storage/payload_t239.h>
#include <soc/hw_init_t239.h>

#define MENU_T239_NAME_MAX     32U
#define MENU_T239_FILEPATH_MAX 64U
#define MENU_T239_CONFIG_VALUE_MAX 64U

struct menu_t239_entry
{
	char name[MENU_T239_NAME_MAX + 1U];
	char filepath[MENU_T239_FILEPATH_MAX + 1U];
};

static __attribute__((aligned(8))) u8 menu_t239_config_buf[MENU_T239_CONFIG_BYTES];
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
 * Parse buf[0..term_len) as ini text. On success stores the
 * payload entry count in *entry_count_out and returns 0.
 * On failure prints MENU FAIL and returns nonzero.
 */
static int parse_ini(u32 term_len, u32 *entry_count_out)
{
	u32 pos = 0;
	u32 entry_count = 0;
	int in_config = 0;
	s32 current_entry = -1;

	while (pos < term_len)
	{
		u32 line_start = pos;
		u32 line_end;

		while (pos < term_len && menu_t239_config_buf[pos] != (u8)'\n')
			pos++;
		line_end = pos;
		if (pos < term_len)
			pos++;

		trim_range(menu_t239_config_buf, &line_start, &line_end);
		if (line_start >= line_end)
			continue;
		if (menu_t239_config_buf[line_start] == (u8)';' ||
		    menu_t239_config_buf[line_start] == (u8)'#')
			continue;

		if (menu_t239_config_buf[line_start] == (u8)'[')
		{
			u32 close = line_start + 1U;
			u32 name_start;
			u32 name_end;

			while (close < line_end && menu_t239_config_buf[close] != (u8)']')
				close++;
			if (close >= line_end)
				return (fail("bad-section"));
			name_start = line_start + 1U;
			name_end = close;
			trim_range(menu_t239_config_buf, &name_start, &name_end);
			if (name_start >= name_end)
				return (fail("bad-section"));

			if (cstr_equals_range("config", menu_t239_config_buf, name_start, name_end))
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
					   menu_t239_config_buf, name_start, name_end);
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

			while (eq < line_end && menu_t239_config_buf[eq] != (u8)'=')
				eq++;
			if (eq >= line_end)
				continue;
			key_start = line_start;
			key_end = eq;
			val_start = eq + 1U;
			val_end = line_end;
			trim_range(menu_t239_config_buf, &key_start, &key_end);
			trim_range(menu_t239_config_buf, &val_start, &val_end);
			if (key_start >= key_end)
				continue;

			if (in_config)
			{
				if (cstr_equals_range("autoboot", menu_t239_config_buf, key_start, key_end))
					copy_range(menu_t239_autoboot, sizeof(menu_t239_autoboot),
						   menu_t239_config_buf, val_start, val_end);
				else if (cstr_equals_range("autobootlist", menu_t239_config_buf, key_start, key_end) ||
					 cstr_equals_range("autoboot_list", menu_t239_config_buf, key_start, key_end))
					copy_range(menu_t239_autobootlist, sizeof(menu_t239_autobootlist),
						   menu_t239_config_buf, val_start, val_end);
			}
			else if (current_entry >= 0)
			{
				if (cstr_equals_range("filepath", menu_t239_config_buf, key_start, key_end))
					copy_range(menu_t239_entries[current_entry].filepath,
						   sizeof(menu_t239_entries[current_entry].filepath),
						   menu_t239_config_buf, val_start, val_end);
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

int menu_t239_parse_and_launch(sdhci_t239_storage_t *storage)
{
	u32 term_len = MENU_T239_CONFIG_BYTES;
	u32 entry_count = 0;
	u32 selected = 0;
	u32 i;
	int have_terminator = 0;

	uart_t239_send("MENU UART text menu, no display\n");

	if (storage == NULL)
		return (fail("storage-null"));

	clear_entries();

	if (sdhci_t239_storage_read(storage, MENU_T239_CONFIG_FIRST_LBA,
				    MENU_T239_CONFIG_SECTORS, menu_t239_config_buf) != 0)
		return (fail("read-config"));

	for (i = 0; i < MENU_T239_CONFIG_BYTES; i++)
	{
		if (menu_t239_config_buf[i] == 0)
		{
			term_len = i;
			have_terminator = 1;
			break;
		}
	}
	if (!have_terminator)
		return (fail("missing-terminator"));

	if (parse_ini(term_len, &entry_count) != 0)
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

	uart_t239_send("MENU selected index=");
	print_dec32(selected);
	uart_t239_send(" name=");
	uart_t239_send(menu_t239_entries[selected].name);
	uart_t239_putc('\n');

	if (selected != 0)
		return (fail("unsupported-index"));

	/* Index 0 is FAKEPAYLD in this stage. See payload_t239.h. */
	return (payload_t239_load_and_jump(storage));
}
