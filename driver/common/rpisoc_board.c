/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The board profiles.  Every number has its source in docs/background.md;
 * the Pi 5 addresses are the Linux device tree's (bcm2712-ds.dtsi), with
 * the soc bus at 0x10_0000_0000, and the conversion coefficients are
 * the thermal-zones "coefficients" of each board's device tree.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stddef.h>
#include <string.h>
#endif

#include "rpisoc_board.h"

static const struct rpisocProfile rpisocProfiles[] = {
	{
		.board = RPISOC_BOARD_PI5,
		.name = "Raspberry Pi 5 Model B",
		.matchBy = RPISOC_MATCH_SMBIOS,
		.match = "Raspberry Pi 5 Model B",
		.temp = {
			.base = 0x107d542000UL,	/* AVS monitor */
			.reg = 0x200,
			.validMask = 1u << 16,
			.codeMask = 0x3ff,
			.slope = -550,
			.offset = 450000,
		},
		.wdogBase = 0x107d200000UL,
		.rngBase = 0x107d208000UL,
		.mboxBase = 0x107c013880UL,
	},
	{
		.board = RPISOC_BOARD_PI4,
		.name = "Raspberry Pi 4 Model B",
		.matchBy = RPISOC_MATCH_FDT,
		.match = "raspberrypi,4-model-b",
		.temp = {
			.reg = 0x200,		/* in the AVS monitor */
			.validMask = (1u << 16) | (1u << 10),
			.codeMask = 0x3ff,
			.slope = -487,
			.offset = 410040,
		},
	},
	{
		.board = RPISOC_BOARD_ZERO2W,
		.name = "Raspberry Pi Zero 2 W",
		.matchBy = RPISOC_MATCH_FDT,
		.match = "raspberrypi,model-zero-2-w",
		.temp = {
			.reg = 0x04,		/* TSENSSTAT */
			.validMask = 1u << 10,
			.codeMask = 0x3ff,
			.slope = -538,
			.offset = 412000,
		},
	},
};

#define	RPISOC_NPROFILES	(sizeof(rpisocProfiles) / sizeof(rpisocProfiles[0]))

const struct rpisocProfile *
rpisocProfileBySmbios(const char *product)
{
	size_t i;

	if (product == NULL)
		return (NULL);
	for (i = 0; i < RPISOC_NPROFILES; i++)
		if (rpisocProfiles[i].matchBy == RPISOC_MATCH_SMBIOS &&
		    strcmp(rpisocProfiles[i].match, product) == 0)
			return (&rpisocProfiles[i]);
	return (NULL);
}

const struct rpisocProfile *
rpisocProfileByFdt(bool (*isCompatible)(const char *, void *), void *arg)
{
	size_t i;

	for (i = 0; i < RPISOC_NPROFILES; i++)
		if (rpisocProfiles[i].matchBy == RPISOC_MATCH_FDT &&
		    isCompatible(rpisocProfiles[i].match, arg))
			return (&rpisocProfiles[i]);
	return (NULL);
}
