/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Where the GPCLK registers are, from the device tree.  The "cprman"
 * node's reg is in the bus address of its parent (the soc node), so it
 * is run through that node's ranges.  This does not allocate the
 * register range as a bus resource: bcm2835_clkman holds it, and a
 * second reservation would fail [R: bcm2835_clkman.c allocates the
 * whole range with RF_ACTIVE only].  The module maps the block by
 * address, as its siblings do for their blocks.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/malloc.h>

#include "rpiclk_var.h"

#define	RPICLK_CELLS_MAX	2

/* #address-cells and #size-cells of `node`, with the specification's defaults. */
static void
rpiclkFdtCells(phandle_t node, unsigned *addrCells, unsigned *sizeCells)
{
	pcell_t v;

	*addrCells = 2;
	*sizeCells = 1;
	if (OF_getencprop(node, "#address-cells", &v, sizeof(v)) ==
	    sizeof(v))
		*addrCells = v;
	if (OF_getencprop(node, "#size-cells", &v, sizeof(v)) == sizeof(v))
		*sizeCells = v;
}

static uint64_t
rpiclkFdtValue(const pcell_t *cells, unsigned n)
{
	uint64_t value = 0;
	unsigned i;

	for (i = 0; i < n; i++)
		value = (value << 32) | cells[i];
	return (value);
}

int
rpiclkFdtPhys(phandle_t node, uint64_t *paddr)
{
	pcell_t reg[2 * RPICLK_CELLS_MAX], *ranges;
	unsigned ac, sc, pac, psc;
	phandle_t bus;
	ssize_t len;
	bool ok;

	bus = OF_parent(node);
	if (bus <= 0)
		return (ENXIO);
	rpiclkFdtCells(bus, &ac, &sc);
	if (ac < 1 || ac > RPICLK_CELLS_MAX || sc < 1 || sc > RPICLK_CELLS_MAX)
		return (ENXIO);
	len = (ac + sc) * sizeof(pcell_t);
	if (OF_getencprop(node, "reg", reg, len) < len)
		return (ENXIO);
	if (rpiclkFdtValue(reg + ac, sc) < RPICLK_CTL_BASE + RPICLK_WINDOW_LEN)
		return (ENXIO);

	rpiclkFdtCells(OF_parent(bus), &pac, &psc);
	len = OF_getproplen(bus, "ranges");
	if (len < 0 || len % sizeof(pcell_t) != 0)
		return (ENXIO);
	ranges = malloc(len + sizeof(pcell_t), M_TEMP, M_WAITOK | M_ZERO);
	if (len > 0 && OF_getencprop(bus, "ranges", ranges, len) != len) {
		free(ranges, M_TEMP);
		return (ENXIO);
	}
	ok = rpiclkRangesTranslate(ranges, len / sizeof(pcell_t), ac, pac, sc,
	    rpiclkFdtValue(reg, ac) + RPICLK_CTL_BASE, paddr);
	free(ranges, M_TEMP);
	return (ok ? 0 : ENXIO);
}
