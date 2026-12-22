/*
 * Copyright (c) 2026 hekate-ounce contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms and conditions of the GNU General Public License,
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

/* Heap prototypes for BOARD=tegra239. Upstream mem/heap.h declares
 * malloc with u32 sizes, which clashes with newlib's stdlib.h size_t
 * declarations when Nyx sources include both. The tegra239 compat shim
 * implements these over a static arena. */
#ifndef _HEAP_H_
#define _HEAP_H_

#include <stddef.h>
#include <utils/types.h>

typedef struct _hnode
{
	int used;
	u32 size;
	struct _hnode *prev;
	struct _hnode *next;
	u32 align[4];
} hnode_t;

typedef struct _heap
{
	void *start;
	hnode_t *first;
	hnode_t *last;
} heap_t;

typedef struct
{
	u32 total;
	u32 used;
	u32 nodes_total;
	u32 nodes_used;
} heap_monitor_t;

void heap_init(void *base);
void heap_set(heap_t *heap);
void *malloc(size_t size);
void *calloc(size_t num, size_t size);
void *zalloc(size_t size);
void  free(void *buf);
void heap_monitor(heap_monitor_t *mon, bool print_node_stats);

#endif
