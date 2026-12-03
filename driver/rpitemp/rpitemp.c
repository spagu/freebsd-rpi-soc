/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpitemp: the SoC temperature sensor of the Raspberry Pi 5, 4 and
 * Zero 2 W.
 *
 * One module, two ways in.  The Pi 5 starts through ACPI, which lists
 * no sensor: this file maps the block by the profile's address when the
 * module loads.  The Pi 4 and Zero 2 W have the sensor in their device
 * tree: rpitemp_fdt.c attaches to it through newbus.  The sysctls and
 * the conversion are shared (rpitemp_core.c, rpitemp_sysctl.c).
 *
 * The sensor block is only ever read.  On the Pi 5 the fan module reads
 * the same register every second.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include "rpisoc_detect.h"
#include "rpitemp_hw.h"
#include "rpitemp_var.h"

/* The Pi 5 block, mapped by address.  NULL when not in use. */
static volatile uint32_t *rpitempRegs;
static uint64_t rpitempRegsAddr;

static uint32_t
rpitempReadMapped(void *ctx, uint32_t reg)
{

	return (rpitempHwRead(ctx, reg));
}

/* The Pi 5 way: map, then start. */
static int
rpitempLoadMapped(const struct rpisocProfile *profile)
{
	volatile uint32_t *regs;
	int error;

	regs = rpisocMap(profile->temp.base);
	if (regs == NULL) {
		printf("rpitemp: cannot map the sensor block\n");
		return (ENOMEM);
	}
	error = rpitempStart(profile, rpitempReadMapped,
	    __DEVOLATILE(void *, regs));
	if (error != 0) {
		rpisocUnmap(regs, profile->temp.base);
		return (error);
	}
	rpitempRegs = regs;
	rpitempRegsAddr = profile->temp.base;
	return (0);
}

/* Mirror of rpitempLoadMapped(). */
static int
rpitempUnloadMapped(void)
{
	int error;

	if (rpitempRegs == NULL)
		return (0);
	error = rpitempStop();
	if (error != 0)
		return (error);
	rpisocUnmap(rpitempRegs, rpitempRegsAddr);
	rpitempRegs = NULL;
	return (0);
}

static int
rpitempLoad(void)
{
	const struct rpisocProfile *profile;

	profile = rpisocDetect();
	if (profile == NULL) {
		printf("rpitemp: this board is not known; not loading\n");
		return (ENXIO);
	}
	/* The device tree boards attach through rpitemp_fdt.c. */
	if (profile->temp.base == 0)
		return (0);
	return (rpitempLoadMapped(profile));
}

static int
rpitempModEvent(module_t mod __unused, int event, void *arg __unused)
{

	switch (event) {
	case MOD_LOAD:
		return (rpitempLoad());
	case MOD_UNLOAD:
		return (rpitempUnloadMapped());
	case MOD_SHUTDOWN:
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t rpitempMod = {
	"rpitemp",
	rpitempModEvent,
	NULL
};

DECLARE_MODULE(rpitemp, rpitempMod, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(rpitemp, 1);
