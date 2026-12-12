/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpipower: the power domains of the Raspberry Pi 4 and Zero 2 W.
 *
 * Their device trees have a "raspberrypi,bcm2835-power" node that no
 * driver in the FreeBSD 15.1 tree names, and the tree has no power
 * domain provider or consumer framework (nothing under sys/dev matches
 * "power domain": checked by search [R]).  So this is a standalone
 * provider: it reads the state of each firmware power device and, only
 * when hw.rpipower.allow_control=1, lets root switch one, through the
 * sysctls in rpipower_sysctl.c.  The firmware calls are in
 * rpipower_fw.c, the domain table and rules in rpipower_dom.c, the
 * message words in rpipower_prop.c.
 *
 * The Pi 5 is not supported: it boots through ACPI with no firmware
 * device, and its profile has no power ids; the module does not attach.
 *
 * Unload puts back every domain the module switched (rpipowerRestore),
 * so a module that was asked to change a domain never leaves it changed
 * behind it.  Domains the user switched by hand stay switched until
 * unload, then return to what attach found.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus_subr.h>

#include "rpipower_dom.h"
#include "rpipower_var.h"
#include "rpisoc_detect.h"

#define	RPIPOWER_NAME		"rpipower"
#define	RPIPOWER_DT_COMPAT	"raspberrypi,bcm2835-power"

/* The profile of a board this module supports, or NULL. */
static const struct rpisocProfile *
rpipowerProfile(void)
{
	const struct rpisocProfile *profile = rpisocDetect();

	/* No power ids: the Pi 5, or a machine this repository does not know. */
	if (profile == NULL || profile->powerIdMask == 0)
		return (NULL);
	return (profile);
}

static void
rpipowerIdentify(driver_t *driver, device_t parent)
{

	if (device_get_unit(parent) != 0 || rpipowerProfile() == NULL)
		return;
	if (ofw_bus_find_compatible(OF_peer(0), RPIPOWER_DT_COMPAT) == 0)
		return;
	if (device_find_child(parent, RPIPOWER_NAME, DEVICE_UNIT_ANY) != NULL)
		return;
	if (BUS_ADD_CHILD(parent, 0, RPIPOWER_NAME, DEVICE_UNIT_ANY) == NULL)
		device_printf(parent, "rpipower: add child failed\n");
}

static int
rpipowerProbe(device_t dev)
{

	if (device_get_unit(dev) != 0 || rpipowerProfile() == NULL)
		return (ENXIO);
	device_set_desc(dev, "Power domains (VideoCore firmware)");
	return (BUS_PROBE_DEFAULT);
}

/*
 * Ask the firmware about every domain of the profile and keep those it
 * knows.  A device the firmware says does not exist is left out; any
 * other error stops the attach.
 */
static int
rpipowerScan(struct rpipowerSoftc *sc, const struct rpisocProfile *profile)
{
	const struct rpipowerDom *dom;
	struct rpipowerDomSc *d;
	bool on;
	size_t i;
	int error;

	for (i = 0; (dom = rpipowerDomAt(i)) != NULL; i++) {
		if (!rpipowerDomInMask(profile->powerIdMask, dom->id))
			continue;
		error = rpipowerFwGetState(sc->fwDev, dom->id, &on);
		if (error == ENODEV)
			continue;
		if (error != 0)
			return (error);
		d = &sc->doms[sc->nDoms++];
		d->sc = sc;
		d->dom = dom;
		d->memo.initialOn = on;
		d->memo.changed = false;
		/* Only informative: an unknown timing reads as 0. */
		if (rpipowerFwGetTiming(sc->fwDev, dom->id,
		    &d->settleUs) != 0)
			d->settleUs = 0;
	}
	return (sc->nDoms == 0 ? ENXIO : 0);
}

/*
 * Put back each domain the module switched.  Caller holds the lock.
 * Returns the first error and still tries the others.
 */
static int
rpipowerRestore(struct rpipowerSoftc *sc)
{
	struct rpipowerDomSc *d;
	bool on;
	size_t i;
	int error, first = 0;

	for (i = 0; i < sc->nDoms; i++) {
		d = &sc->doms[i];
		if (!d->memo.changed)
			continue;
		error = rpipowerFwGetState(sc->fwDev, d->dom->id, &on);
		if (error == 0 && rpipowerDomNeedsRestore(&d->memo, on))
			error = rpipowerFwSetState(sc->fwDev, d->dom->id,
			    d->memo.initialOn);
		if (error != 0) {
			device_printf(sc->dev, "cannot restore %s: %d\n",
			    d->dom->name, error);
			if (first == 0)
				first = error;
			continue;
		}
		d->memo.changed = false;
	}
	return (first);
}

/* Mirror of rpipowerAttach(); safe after a failed attach. */
static int
rpipowerDetach(device_t dev)
{
	struct rpipowerSoftc *sc = device_get_softc(dev);
	int error;

	if (!sc->lockInit)
		return (0);
	sx_xlock(&sc->lock);
	error = rpipowerRestore(sc);
	if (error == 0) {
		sc->detaching = true;
		sc->fwqBus.closed = true;
	}
	sx_xunlock(&sc->lock);
	if (error != 0)
		return (error);
	error = rpipowerSysctlDetach(sc);
	if (error != 0) {
		sx_xlock(&sc->lock);
		sc->detaching = false;
		sc->fwqBus.closed = false;
		sx_xunlock(&sc->lock);
		return (error);
	}
	rpipowerThrottledDetach(sc);
	sx_destroy(&sc->lock);
	sc->lockInit = false;
	return (0);
}

static int
rpipowerAttach(device_t dev)
{
	struct rpipowerSoftc *sc = device_get_softc(dev);
	const struct rpisocProfile *profile;
	int error;

	sc->dev = dev;
	profile = rpipowerProfile();
	if (profile == NULL)
		return (ENXIO);
	sc->board = profile->name;
	sc->fwDev = rpipowerFwFind();
	if (sc->fwDev == NULL) {
		device_printf(dev, "no attached bcm2835_firmware device\n");
		return (ENXIO);
	}
	sx_init(&sc->lock, "rpipower");
	sc->lockInit = true;

	error = rpipowerScan(sc, profile);
	if (error == 0)
		error = rpipowerSysctlAttach(sc);
	if (error != 0) {
		/* Nothing was switched yet: detach only closes. */
		(void)rpipowerDetach(dev);
		return (error);
	}
	device_printf(dev, "%zu domains, control %s\n", sc->nDoms,
	    rpipowerAllowControl != 0 ? "allowed" : "off");
	return (0);
}

static device_method_t rpipowerMethods[] = {
	DEVMETHOD(device_identify,	rpipowerIdentify),
	DEVMETHOD(device_probe,		rpipowerProbe),
	DEVMETHOD(device_attach,	rpipowerAttach),
	DEVMETHOD(device_detach,	rpipowerDetach),

	DEVMETHOD_END
};

static driver_t rpipowerDriver = {
	RPIPOWER_NAME,
	rpipowerMethods,
	sizeof(struct rpipowerSoftc)
};

DRIVER_MODULE(rpipower, simplebus, rpipowerDriver, 0, 0);
MODULE_VERSION(rpipower, 1);
