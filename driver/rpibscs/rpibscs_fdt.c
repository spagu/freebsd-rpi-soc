/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The physical address of a block from its bus address, through the
 * "ranges" of the board's /soc node.  The tree attaches no driver to
 * this block, so the module maps it by address; asking the board's own
 * tree for the translation keeps the profile free of per-SoC bases.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>

#include <dev/ofw/openfirm.h>

#include "rpibscs_ranges.h"
#include "rpibscs_var.h"

static MALLOC_DEFINE(M_RPIBSCS, "rpibscs", "rpibscs temporary buffers");

/* A cell count property of `node`, `def` when it is absent. */
static unsigned int
rpibscsCells(phandle_t node, const char *name, unsigned int def)
{
	pcell_t cells;

	if (OF_getencprop(node, name, &cells, sizeof(cells)) !=
	    sizeof(cells))
		return (def);
	return (cells);
}

int
rpibscsFdtPhys(uint32_t busAddr, uint64_t *phys)
{
	phandle_t root, soc;
	pcell_t *ranges;
	ssize_t len;
	bool found;

	root = OF_finddevice("/");
	soc = OF_finddevice("/soc");
	if (root == -1 || soc == -1)
		return (ENXIO);
	len = OF_getproplen(soc, "ranges");
	if (len <= 0 || (len % sizeof(pcell_t)) != 0)
		return (ENXIO);
	ranges = malloc(len, M_RPIBSCS, M_WAITOK);
	if (OF_getencprop(soc, "ranges", ranges, len) != len) {
		free(ranges, M_RPIBSCS);
		return (ENXIO);
	}
	found = rpibscsRangesTranslate(ranges, len / sizeof(pcell_t),
	    rpibscsCells(soc, "#address-cells", 2),
	    rpibscsCells(root, "#address-cells", 2),
	    rpibscsCells(soc, "#size-cells", 1), busAddr, phys);
	free(ranges, M_RPIBSCS);
	return (found ? 0 : ENXIO);
}
