/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/common/rpisoc_board.c. */

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "check.h"
#include "rpisoc_board.h"

static bool
matchName(const char *compat, void *arg)
{

	return (strcmp(compat, (const char *)arg) == 0);
}

static bool
matchNone(const char *compat, void *arg)
{

	(void)compat;
	(void)arg;
	return (false);
}

int
main(void)
{
	const struct rpisocProfile *p;

	/* SMBIOS: the Pi 5 only, exact name. */
	p = rpisocProfileBySmbios("Raspberry Pi 5 Model B");
	CHECK(p != NULL && p->board == RPISOC_BOARD_PI5);
	CHECK(p != NULL && p->temp.base == 0x107d542000UL);
	CHECK(p != NULL && p->temp.reg == 0x200);
	CHECK(p != NULL && p->temp.slope == -550 && p->temp.offset == 450000);
	CHECK(p != NULL && p->wdogBase == 0x107d200000UL);
	CHECK(p != NULL && p->rngBase == 0x107d208000UL);
	CHECK(p != NULL && p->mboxBase == 0x107c013880UL);
	/* Pi 5: no firmware power devices (rpipower does not support it). */
	CHECK(p != NULL && p->powerIdMask == 0);
	CHECK(rpisocProfileBySmbios(NULL) == NULL);
	CHECK(rpisocProfileBySmbios("") == NULL);
	CHECK(rpisocProfileBySmbios("Raspberry Pi 5 Model B Rev 1.0") == NULL);
	/* An FDT match string is not an SMBIOS product. */
	CHECK(rpisocProfileBySmbios("raspberrypi,4-model-b") == NULL);

	/* Device tree: Pi 4 and Zero 2 W, blocks not by address. */
	p = rpisocProfileByFdt(matchName, "raspberrypi,4-model-b");
	CHECK(p != NULL && p->board == RPISOC_BOARD_PI4);
	CHECK(p != NULL && p->temp.base == 0 && p->wdogBase == 0 &&
	    p->rngBase == 0 && p->mboxBase == 0);
	CHECK(p != NULL && p->temp.slope == -487 && p->temp.offset == 410040);
	CHECK(p != NULL && p->temp.validMask == ((1u << 16) | (1u << 10)));
	CHECK(p != NULL && p->powerIdMask == 0x1ffu);

	p = rpisocProfileByFdt(matchName, "raspberrypi,model-zero-2-w");
	CHECK(p != NULL && p->board == RPISOC_BOARD_ZERO2W);
	CHECK(p != NULL && p->temp.reg == 0x04 && p->temp.validMask == 1u << 10);
	CHECK(p != NULL && p->temp.slope == -538 && p->temp.offset == 412000);
	CHECK(p != NULL && p->powerIdMask == 0x1ffu);

	/* The SMBIOS name is not a device tree compatible string. */
	CHECK(rpisocProfileByFdt(matchName, "Raspberry Pi 5 Model B") == NULL);
	CHECK(rpisocProfileByFdt(matchNone, NULL) == NULL);

	return (CHECK_DONE("test_board"));
}
