/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpiwdog: the hardware watchdog of the Raspberry Pi 5 for watchdog(9)
 * and watchdogd(8).
 *
 * Why this is not an attachment of the tree's bcmwd (bcm2835_wdog.c):
 * bcmwd attaches only through the device tree (ofw_bus compatible
 * strings), and the Pi 5 starts through ACPI, so nothing attaches [M].
 * Its register code (bcmwd_watchdog_fn) is static and works on a softc
 * that bcmwd_attach() fills from a bus resource, so a module cannot call
 * it either.  This module therefore carries the same small register
 * sequence (rpiwdog_hw.c) and maps the block by the physical address
 * from the board profile (wdogBase).  On the Pi 4 and Zero 2 W the
 * device tree is used and bcmwd covers the watchdog, so the module
 * refuses to load there.
 *
 * Unload is refused while the watchdog is armed: silently disarming
 * would leave watchdogd believing the machine is protected.  Stop
 * watchdogd first (it disarms on a clean exit).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/eventhandler.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <machine/atomic.h>
#include <sys/watchdog.h>

#include "rpisoc_detect.h"
#include "rpiwdog_hw.h"
#include "rpiwdog_var.h"

struct rpiwdogSoftc rpiwdog;

/*
 * The mutex is set up when the module is linked in, before the sysctl
 * nodes exist and before the load handler runs, and destroyed after the
 * unload handler: hw.rpiwdog.ticks_left takes it to read the timer.
 */
MTX_SYSINIT(rpiwdogMtx, &rpiwdog.mtx, "rpiwdog", MTX_DEF);

/* watchdog_list handler; semantics in sys/watchdog.h. */
static void
rpiwdogHandler(void *arg, u_int cmd, int *error)
{
	struct rpiwdogSoftc *sc = arg;
	uint32_t timerTicks;

	mtx_lock(&sc->mtx);
	if (sc->stopping) {
		mtx_unlock(&sc->mtx);
		return;
	}
	switch (rpiwdogCmdDecode(cmd, &timerTicks)) {
	case RPIWDOG_CMD_ARM:
		rpiwdogHwArm(sc->regs, timerTicks);
		atomic_store_32(&sc->timeoutMs, rpiwdogTicksToMs(timerTicks));
		atomic_store_32(&sc->armedCount, sc->armedCount + 1);
		*error = 0;
		break;
	case RPIWDOG_CMD_DISARM:
		rpiwdogHwDisarm(sc->regs);
		atomic_store_32(&sc->timeoutMs, 0);
		*error = 0;
		break;
	case RPIWDOG_CMD_RANGE:
		/*
		 * Out of range: another handler may still serve the
		 * request, so *error stays as it is.  The timer is
		 * stopped as watchdog(9) asks of a failed (re)arm.
		 */
		rpiwdogHwDisarm(sc->regs);
		atomic_store_32(&sc->timeoutMs, 0);
		break;
	}
	mtx_unlock(&sc->mtx);
}

static int
rpiwdogLoad(void)
{
	struct rpiwdogSoftc *sc = &rpiwdog;
	const struct rpisocProfile *profile;

	profile = rpisocDetect();
	if (profile == NULL) {
		printf("rpiwdog: not a supported Raspberry Pi\n");
		return (ENXIO);
	}
	if (profile->wdogBase == 0) {
		printf("rpiwdog: %s: the tree's bcmwd covers the watchdog\n",
		    profile->name);
		return (ENXIO);
	}

	sc->base = profile->wdogBase;
	sc->regs = rpisocMap(sc->base);
	if (sc->regs == NULL) {
		printf("rpiwdog: cannot map the registers\n");
		return (ENOMEM);
	}

	sc->stopping = false;
	sc->timeoutMs = 0;
	sc->armedCount = 0;
	sc->tag = EVENTHANDLER_REGISTER(watchdog_list, rpiwdogHandler, sc, 0);
	printf("rpiwdog: %s, block at 0x%jx, %s\n", profile->name,
	    (uintmax_t)sc->base,
	    rpiwdogHwIsArmed(sc->regs) ? "already armed" : "idle");
	return (0);
}

/* Mirror of rpiwdogLoad(), in reverse. */
static int
rpiwdogUnload(void)
{
	struct rpiwdogSoftc *sc = &rpiwdog;

	if (sc->regs == NULL)
		return (0);

	mtx_lock(&sc->mtx);
	if (sc->timeoutMs != 0) {
		mtx_unlock(&sc->mtx);
		return (EBUSY);
	}
	sc->stopping = true;	/* no handler arms from here on */
	mtx_unlock(&sc->mtx);

	/* Waits for handlers already running. */
	EVENTHANDLER_DEREGISTER(watchdog_list, sc->tag);
	sc->tag = NULL;

	/*
	 * Load never arms the timer and every disarm path above has
	 * already stopped it (timeoutMs is 0), so there is nothing of
	 * ours left to stop.  A timer that was running before load
	 * belongs to whoever started it and is left alone.
	 */
	mtx_lock(&sc->mtx);
	rpisocUnmap(sc->regs, sc->base);
	sc->regs = NULL;	/* hw.rpiwdog.ticks_left reads 0 from here */
	mtx_unlock(&sc->mtx);
	return (0);
}

static int
rpiwdogModEvent(module_t mod __unused, int event, void *arg __unused)
{

	switch (event) {
	case MOD_LOAD:
		return (rpiwdogLoad());
	case MOD_UNLOAD:
		return (rpiwdogUnload());
	case MOD_SHUTDOWN:
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t rpiwdogMod = {
	"rpiwdog",
	rpiwdogModEvent,
	NULL
};

DECLARE_MODULE(rpiwdog, rpiwdogMod, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(rpiwdog, 1);
