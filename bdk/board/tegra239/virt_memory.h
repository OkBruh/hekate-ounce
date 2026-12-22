/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OUNCE_VIRT_MEMORY_H
#define OUNCE_VIRT_MEMORY_H

#include <utils/types.h>

static u32 fdt_word(const u8 *p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

/* virt loads its FDT at the T239 loader base. The T239 machine has one RAM bank
 * with two address and two size cells. Reject unexpected layouts. */
static u32 virt_ram_gib(const u8 *dt, u32 capacity)
{
	if (capacity < 40 || fdt_word(dt) != 0xd00dfeed) return 0;
	u32 size = fdt_word(dt + 4);
	u32 pos = fdt_word(dt + 8), strings = fdt_word(dt + 12);
	u32 names_len = fdt_word(dt + 32), tree_len = fdt_word(dt + 36);
	if (size > capacity || size < 40 || pos > size || strings > size ||
	    tree_len > size - pos || names_len > size - strings) return 0;

	u32 end = pos + tree_len, depth = 0;
	bool memory = false;
	while (end - pos >= 4)
	{
		u32 token = fdt_word(dt + pos);
		pos += 4;
		if (token == 1) /* FDT_BEGIN_NODE */
		{
			u32 start = pos;
			while (pos < end && dt[pos]) pos++;
			if (pos == end) return 0;
			if (++depth == 2)
			{
				static const char name[] = "memory@83f80000";
				memory = pos - start == sizeof(name) - 1;
				for (u32 i = 0; memory && i < sizeof(name) - 1; i++)
					memory = dt[start + i] == name[i];
			}
			pos++;
		}
		else if (token == 2) /* FDT_END_NODE */
		{
			if (!depth) return 0;
			depth--;
		}
		else if (token == 3) /* FDT_PROP */
		{
			if (end - pos < 8) return 0;
			u32 len = fdt_word(dt + pos), key = fdt_word(dt + pos + 4);
			pos += 8;
			if (len > end - pos || key >= names_len) return 0;
			if (memory && depth == 2 && len == 16 && names_len - key >= 4 &&
			    fdt_word(dt + strings + key) == 0x72656700 && /* reg */
			    !fdt_word(dt + pos) && fdt_word(dt + pos + 4) == 0x83f80000)
			{
				u64 bytes = ((u64)fdt_word(dt + pos + 8) << 32) | fdt_word(dt + pos + 12);
				if ((bytes & 0x3fffffff) || bytes > (24ULL << 30)) return 0;
				return bytes >> 30;
			}
			pos += len;
		}
		else if (token != 4) return 0; /* FDT_NOP or end */
		pos = (pos + 3) & ~3U;
		if (pos > end) return 0;
	}
	return 0;
}
#endif
