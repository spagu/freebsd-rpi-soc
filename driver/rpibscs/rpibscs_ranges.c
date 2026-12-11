/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* "ranges" translation; see rpibscs_ranges.h. */

#include "rpibscs_ranges.h"

static bool
cellsOk(unsigned int n)
{

	return (n == 1 || n == 2);
}

/* `n` cells at `p`, the first most significant. */
static uint64_t
cellsValue(const uint32_t *p, unsigned int n)
{
	uint64_t v = 0;
	unsigned int i;

	for (i = 0; i < n; i++)
		v = (v << 32) | p[i];
	return (v);
}

bool
rpibscsRangesTranslate(const uint32_t *ranges, size_t nCells,
    unsigned int childCells, unsigned int parentCells,
    unsigned int sizeCells, uint64_t busAddr, uint64_t *phys)
{
	size_t stride, off;
	uint64_t child, parent, size;

	if (!cellsOk(childCells) || !cellsOk(parentCells) ||
	    !cellsOk(sizeCells))
		return (false);
	stride = childCells + parentCells + sizeCells;
	for (off = 0; off + stride <= nCells; off += stride) {
		child = cellsValue(ranges + off, childCells);
		parent = cellsValue(ranges + off + childCells, parentCells);
		size = cellsValue(ranges + off + childCells + parentCells,
		    sizeCells);
		if (busAddr >= child && busAddr - child < size) {
			*phys = parent + (busAddr - child);
			return (true);
		}
	}
	return (false);
}
