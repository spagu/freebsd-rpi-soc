/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* The register table of tools/pciedump; see pciedump_regs.h. */

#include "pciedump_regs.h"

/*
 * Each row names the firmware's own use [R]: "rmw" is the read of
 * MmioAndThenOr32/16 or MmioAnd32, "poll" the plain read.
 */
const struct pcieDumpReg pcieDumpRegs[] = {
	{ PCIEDUMP_LINK_CAP,	4, false, "linkCap" },		/* rmw */
	{ PCIEDUMP_LINK_STATUS,	2, true,  "linkStatus" },	/* read once up */
	{ PCIEDUMP_LINK_CTL2,	2, false, "linkCtl2" },		/* rmw */
	{ PCIEDUMP_RC_ASPM,	4, false, "aspm" },		/* rmw */
	{ PCIEDUMP_MISC_CTRL,	4, false, "miscCtrl" },		/* rmw */
	{ PCIEDUMP_PCIE_CTRL,	4, false, "pcieCtrl" },		/* rmw */
	{ PCIEDUMP_PCIE_STATUS,	4, false, "pcieStatus" },	/* poll */
	{ PCIEDUMP_WIN0_BL,	4, false, "win0BaseLimit" },	/* rmw */
	{ PCIEDUMP_WIN1_BL,	4, false, "win1BaseLimit" },	/* rmw */
	{ PCIEDUMP_WIN0_BASE_HI, 4, false, "win0BaseHi" },	/* rmw */
	{ PCIEDUMP_WIN0_LIMIT_HI, 4, false, "win0LimitHi" },	/* rmw */
	{ PCIEDUMP_WIN1_BASE_HI, 4, false, "win1BaseHi" },	/* rmw */
	{ PCIEDUMP_WIN1_LIMIT_HI, 4, false, "win1LimitHi" },	/* rmw */
	{ PCIEDUMP_HARD_DEBUG,	4, false, "hardDebug" },	/* rmw */
};

const size_t pcieDumpNRegs = sizeof(pcieDumpRegs) / sizeof(pcieDumpRegs[0]);

int
pcieDumpRegIndex(uint32_t off)
{
	size_t i;

	for (i = 0; i < pcieDumpNRegs; i++)
		if (pcieDumpRegs[i].off == off)
			return ((int)i);
	return (-1);
}
