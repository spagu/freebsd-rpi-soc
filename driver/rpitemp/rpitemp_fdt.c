/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The device tree way in, for the Pi 4 and the Zero 2 W.
 *
 * Pi 4: "brcm,bcm2711-thermal" is a child of the AVS monitor
 * ("brcm,bcm2711-avs-monitor", "syscon", "simple-mfd"), which has the
 * registers and no node for the sensor to hold them: the parent's
 * simple_mfd driver publishes a syscon, and the sensor reads register
 * 0x200 through it.
 *
 * Zero 2 W: "brcm,bcm2837-thermal" has its own reg on the soc bus, and
 * the status register is at 0x04.  Pi 2 B v1.1: the same block as
 * "brcm,bcm2836-thermal".
 *
 * The control register is never written: the firmware started the
 * sensor, and an invalid reading is reported, not repaired.  Which
 * register and which valid bits come from the board profile.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/bus.h>
#include <sys/rman.h>
#include <machine/bus.h>
#include <machine/resource.h>

#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>
#include <dev/syscon/syscon.h>

#include "syscon_if.h"

#include "rpisoc_detect.h"
#include "rpitemp_var.h"

enum rpitempAccess {
	RPITEMP_VIA_SYSCON,	/* registers of the parent's syscon */
	RPITEMP_VIA_MEMORY,	/* the node's own reg */
};

static const struct ofw_compat_data rpitempCompat[] = {
	{ "brcm,bcm2711-thermal",	RPITEMP_VIA_SYSCON },
	{ "brcm,bcm2837-thermal",	RPITEMP_VIA_MEMORY },
	{ "brcm,bcm2836-thermal",	RPITEMP_VIA_MEMORY },
	{ NULL,				0 }
};

struct rpitempFdtSoftc {
	device_t		dev;
	struct syscon		*syscon;
	struct resource		*mem;
	int			memRid;
	int			started;
};

static uint32_t
rpitempReadSyscon(void *ctx, uint32_t reg)
{

	return (SYSCON_READ_4((struct syscon *)ctx, reg));
}

static uint32_t
rpitempReadMemory(void *ctx, uint32_t reg)
{

	return (bus_read_4((struct resource *)ctx, reg));
}

/* The profile of a board that reaches the sensor through its tree. */
static const struct rpisocProfile *
rpitempFdtProfile(void)
{
	const struct rpisocProfile *profile = rpisocDetect();

	if (profile == NULL || profile->temp.base != 0)
		return (NULL);
	return (profile);
}

static int
rpitempFdtProbe(device_t dev)
{
	if (!ofw_bus_status_okay(dev))
		return (ENXIO);
	if (ofw_bus_search_compatible(dev, rpitempCompat)->ocd_str == NULL)
		return (ENXIO);
	if (rpitempFdtProfile() == NULL)
		return (ENXIO);
	device_set_desc(dev, "Raspberry Pi SoC temperature sensor");
	return (BUS_PROBE_DEFAULT);
}

/* Find the register source of this node; 0 or an errno. */
static int
rpitempFdtSource(struct rpitempFdtSoftc *sc, rpitempReadFn **readFn,
    void **readCtx)
{
	device_t dev = sc->dev;

	if (ofw_bus_search_compatible(dev, rpitempCompat)->ocd_data ==
	    RPITEMP_VIA_SYSCON) {
		if (syscon_get_handle_default(dev, &sc->syscon) != 0 ||
		    sc->syscon == NULL) {
			device_printf(dev, "no syscon in the parent node\n");
			return (ENXIO);
		}
		*readFn = rpitempReadSyscon;
		*readCtx = sc->syscon;
		return (0);
	}
	sc->memRid = 0;
	sc->mem = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &sc->memRid,
	    RF_ACTIVE);
	if (sc->mem == NULL) {
		device_printf(dev, "cannot allocate the sensor registers\n");
		return (ENXIO);
	}
	*readFn = rpitempReadMemory;
	*readCtx = sc->mem;
	return (0);
}

/* Mirror of rpitempFdtSource(). */
static void
rpitempFdtRelease(struct rpitempFdtSoftc *sc)
{

	if (sc->mem != NULL)
		bus_release_resource(sc->dev, SYS_RES_MEMORY, sc->memRid,
		    sc->mem);
	sc->mem = NULL;
	sc->syscon = NULL;
}

static int
rpitempFdtAttach(device_t dev)
{
	struct rpitempFdtSoftc *sc = device_get_softc(dev);
	const struct rpisocProfile *profile = rpitempFdtProfile();
	rpitempReadFn *readFn;
	void *readCtx;
	int error;

	sc->dev = dev;
	if (profile == NULL)
		return (ENXIO);
	error = rpitempFdtSource(sc, &readFn, &readCtx);
	if (error != 0)
		return (error);
	error = rpitempStart(profile, readFn, readCtx);
	if (error != 0) {
		rpitempFdtRelease(sc);
		return (error);
	}
	sc->started = 1;
	return (0);
}

static int
rpitempFdtDetach(device_t dev)
{
	struct rpitempFdtSoftc *sc = device_get_softc(dev);
	int error;

	if (sc->started != 0) {
		error = rpitempStop();
		if (error != 0)
			return (error);
		sc->started = 0;
	}
	rpitempFdtRelease(sc);
	return (0);
}

static device_method_t rpitempFdtMethods[] = {
	DEVMETHOD(device_probe,		rpitempFdtProbe),
	DEVMETHOD(device_attach,	rpitempFdtAttach),
	DEVMETHOD(device_detach,	rpitempFdtDetach),
	DEVMETHOD_END
};

static driver_t rpitempFdtDriver = {
	"rpitemp",
	rpitempFdtMethods,
	sizeof(struct rpitempFdtSoftc)
};

/* simple_mfd: the Pi 4's AVS monitor.  simplebus: the Zero 2 W's soc. */
DRIVER_MODULE(rpitemp, simple_mfd, rpitempFdtDriver, 0, 0);
DRIVER_MODULE(rpitemp, simplebus, rpitempFdtDriver, 0, 0);
