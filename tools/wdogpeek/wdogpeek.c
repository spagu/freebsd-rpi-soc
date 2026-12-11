/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * wdogpeek: a test-only, read-only view of the BCM PM watchdog timer on
 * boards where the tree's bcmwd driver owns the block (Pi 4, Pi 3 B) and
 * rpiwdog does not load.  It borrows bcmwd's resource: finds the attached
 * device, checks the driver name and softc size against the copy in
 * bcmwd_softc.h, and exposes hw.wdogpeek.sample, "ticks ns", the same
 * format as hw.rpiwdog.sample.  It never writes a register and is not in
 * MODULES, `make install` or `make modules`; build it here with `make`.
 *
 * bcmwd has no detach method, so its softc and mapping stay for as long
 * as the device exists; the handler checks the device is still attached
 * on every read.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/bus.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <machine/bus.h>

#include "bcmwd_softc.h"

#define	WDOGPEEK_DRIVER	"bcmwd"

static device_t wdogpeekDev;	/* the bcmwd device, NULL when not found */

static int
wdogpeekSysctlSample(SYSCTL_HANDLER_ARGS)
{
	struct bcmwd_softc *sc;
	char text[48];
	uint32_t ticks;
	sbintime_t now;

	if (wdogpeekDev == NULL || !device_is_attached(wdogpeekDev))
		return (ENXIO);
	sc = device_get_softc(wdogpeekDev);
	critical_enter();
	ticks = bus_space_read_4(sc->bst, sc->bsh,
	    sc->regs_offset + BCMWD_WDOG_REG);
	now = sbinuptime();
	critical_exit();
	snprintf(text, sizeof(text), "%u %ju", ticks & BCMWD_TICKS_MASK,
	    (uintmax_t)sbttons(now));
	return (sysctl_handle_string(oidp, text, sizeof(text), req));
}

static SYSCTL_NODE(_hw, OID_AUTO, wdogpeek, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "Read-only view of the BCM PM watchdog timer");

SYSCTL_PROC(_hw_wdogpeek, OID_AUTO, sample,
    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 0,
    wdogpeekSysctlSample, "A",
    "Timer register and uptime in ns, read together: \"ticks ns\"");

/* Find bcmwd and check it is the driver and softc this file was written for. */
static int
wdogpeekFind(void)
{
	devclass_t dc;
	device_t dev;
	driver_t *drv;

	dc = devclass_find(WDOGPEEK_DRIVER);
	if (dc == NULL || (dev = devclass_get_device(dc, 0)) == NULL ||
	    !device_is_attached(dev))
		return (ENXIO);
	drv = device_get_driver(dev);
	if (drv == NULL || strcmp(drv->name, WDOGPEEK_DRIVER) != 0 ||
	    drv->size != sizeof(struct bcmwd_softc)) {
		printf("wdogpeek: %s driver does not match the softc layout\n",
		    WDOGPEEK_DRIVER);
		return (ENXIO);
	}
	wdogpeekDev = dev;
	return (0);
}

static int
wdogpeekEvent(module_t mod, int what, void *arg)
{

	switch (what) {
	case MOD_LOAD:
		return (wdogpeekFind());
	case MOD_UNLOAD:
		wdogpeekDev = NULL;
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t wdogpeekMod = {
	"wdogpeek", wdogpeekEvent, NULL
};
DECLARE_MODULE(wdogpeek, wdogpeekMod, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(wdogpeek, 1);
