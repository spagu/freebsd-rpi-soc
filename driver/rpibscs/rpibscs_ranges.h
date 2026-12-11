/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Translation of a bus address through a device tree "ranges" property,
 * so the module finds the physical address of the block on each board
 * from the board's own tree (the bus address is the same on all).
 */

#ifndef _RPIBSCS_RANGES_H_
#define	_RPIBSCS_RANGES_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

/*
 * `ranges` holds `nCells` cells in host byte order, entries of
 * (child address, parent address, size) with the given cell counts, the
 * first cell most significant.  Each count must be 1 or 2.  True and
 * `*phys` set when `busAddr` is inside an entry; false for any other
 * case, including a count out of range.
 */
bool	rpibscsRangesTranslate(const uint32_t *ranges, size_t nCells,
	    unsigned int childCells, unsigned int parentCells,
	    unsigned int sizeCells, uint64_t busAddr, uint64_t *phys);

#endif /* _RPIBSCS_RANGES_H_ */
