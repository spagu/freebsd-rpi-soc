/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The domain table and its rules.  See rpipower_dom.h.
 */

#include "rpipower_dom.h"

/*
 * Ids and names: the vendor page's device list [R].  The SD card holds
 * the root file system on the boards this supports, so it is critical.
 * Ids 9 and 10 are on the page without a name, so they are named by
 * number; a board offers them only when its profile's mask has them.
 */
static const struct rpipowerDom rpipowerDoms[] = {
	{ 0, "sdcard", true },
	{ 1, "uart0", false },
	{ 2, "uart1", false },
	{ 3, "usb", false },
	{ 4, "i2c0", false },
	{ 5, "i2c1", false },
	{ 6, "i2c2", false },
	{ 7, "spi", false },
	{ 8, "ccp2tx", false },
	{ 9, "id9", false },
	{ 10, "id10", false },
};

#define	RPIPOWER_NDOMS	(sizeof(rpipowerDoms) / sizeof(rpipowerDoms[0]))

_Static_assert(RPIPOWER_NDOMS == RPIPOWER_DOM_MAX,
    "RPIPOWER_DOM_MAX must equal the table size");

size_t
rpipowerDomCount(void)
{

	return (RPIPOWER_NDOMS);
}

const struct rpipowerDom *
rpipowerDomAt(size_t index)
{

	return (index < RPIPOWER_NDOMS ? &rpipowerDoms[index] : NULL);
}

const struct rpipowerDom *
rpipowerDomById(uint32_t id)
{
	size_t i;

	for (i = 0; i < RPIPOWER_NDOMS; i++)
		if (rpipowerDoms[i].id == id)
			return (&rpipowerDoms[i]);
	return (NULL);
}

bool
rpipowerDomInMask(uint32_t mask, uint32_t id)
{

	return (id < 32 && (mask & (1u << id)) != 0);
}

int
rpipowerDomCheckSet(const struct rpipowerDom *dom, int allowControl, bool on)
{

	if (allowControl == 0)
		return (EPERM);
	if (dom->critical && !on)
		return (EBUSY);
	return (0);
}

bool
rpipowerDomNeedsRestore(const struct rpipowerDomMemo *memo, bool currentOn)
{

	return (memo->changed && memo->initialOn != currentOn);
}
