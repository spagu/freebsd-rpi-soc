/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpiclk: the general-purpose clocks GPCLK0-2 of the BCM2835 family
 * (Raspberry Pi 3 B, Zero 2 W, Pi 4).
 *
 * FreeBSD 15.1 has no driver for them: bcm2835_clkman drives the PWM
 * clock only and refuses every other unit [R: bcm2835_clkman.c,
 * bcm2835_clkman_set_frequency].  This module touches only CM_GP0..2
 * CTL and DIV (0x70 to 0x87 of the clock manager) and never the PWM
 * clock at 0xa0.  It is attached on simplebus when the device tree has
 * the clock manager node; the registers are mapped by physical address
 * (rpiclk_fdt.c), because bcm2835_clkman owns the range as a bus
 * resource.  The register sequences are in rpiclk_hw.c, the maths and
 * rules in rpiclk_calc.c, the sysctls in rpiclk_sysctl.c.
 *
 * The module does not set pin functions: that is dev.gpio.N.pin.P.
 * function from userland.
 *
 * Attach reads the three clocks and writes nothing.  Unload puts back
 * every clock the module changed to what attach found (rpiclkRestore),
 * so a clock the module enabled is disabled again; a clock it did not
 * touch is never written.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus_subr.h>

#include "rpiclk_var.h"
#include "rpisoc_detect.h"

#define	RPICLK_NAME	"rpiclk"

static const char *const rpiclkCompat[] = {
	"brcm,bcm2711-cprman",
	"brcm,bcm2835-cprman",
	"broadcom,bcm2835-cprman",
	NULL
};

/* The profile of a board with GPCLKs, or NULL. */
static const struct rpisocProfile *
rpiclkProfile(void)
{
	const struct rpisocProfile *profile = rpisocDetect();

	if (profile == NULL || profile->gpclk.oscHz == 0)
		return (NULL);
	return (profile);
}

/* The clock manager node of the device tree, or 0. */
static phandle_t
rpiclkNode(void)
{
	phandle_t node;
	int i;

	for (i = 0; rpiclkCompat[i] != NULL; i++) {
		node = ofw_bus_find_compatible(OF_peer(0), rpiclkCompat[i]);
		if (node != 0)
			return (node);
	}
	return (0);
}

static uint32_t
rpiclkRegRead(void *ctx, uint32_t off)
{
	struct rpiclkSoftc *sc = ctx;

	return (sc->regs[(off - RPICLK_CTL_BASE) / 4]);
}

static void
rpiclkRegWrite(void *ctx, uint32_t off, uint32_t val)
{
	struct rpiclkSoftc *sc = ctx;

	sc->regs[(off - RPICLK_CTL_BASE) / 4] = val;
}

static void
rpiclkDelay(void *ctx, unsigned us)
{

	(void)ctx;
	DELAY(us);
}

static void
rpiclkIdentify(driver_t *driver, device_t parent)
{

	if (device_get_unit(parent) != 0 || rpiclkProfile() == NULL ||
	    rpiclkNode() == 0)
		return;
	if (device_find_child(parent, RPICLK_NAME, DEVICE_UNIT_ANY) != NULL)
		return;
	if (BUS_ADD_CHILD(parent, 0, RPICLK_NAME, DEVICE_UNIT_ANY) == NULL)
		device_printf(parent, "rpiclk: add child failed\n");
}

static int
rpiclkProbe(device_t dev)
{

	if (device_get_unit(dev) != 0 || rpiclkProfile() == NULL)
		return (ENXIO);
	device_set_desc(dev, "General-purpose clocks GPCLK0-2");
	return (BUS_PROBE_DEFAULT);
}

/*
 * Put back each clock the module changed.  Caller holds the lock.
 * Returns the first error and still tries the others.
 */
static int
rpiclkRestore(struct rpiclkSoftc *sc)
{
	struct rpiclkUnitSc *u;
	struct rpiclkCfg now;
	int error, first = 0, i;

	for (i = 0; i < RPICLK_UNITS; i++) {
		u = &sc->units[i];
		if (!u->changed)
			continue;
		error = rpiclkHwRead(&sc->ops, u->unit, &now, NULL);
		if (error == 0 && rpiclkNeedsRestore(u->changed, &u->found,
		    &now))
			error = rpiclkHwApply(&sc->ops, u->unit, &u->found);
		if (error != 0) {
			device_printf(sc->dev, "cannot restore gp%u: %d\n",
			    u->unit, error);
			if (first == 0)
				first = error;
			continue;
		}
		u->changed = false;
	}
	return (first);
}

/* Mirror of rpiclkAttach(); safe after a failed attach. */
static int
rpiclkDetach(device_t dev)
{
	struct rpiclkSoftc *sc = device_get_softc(dev);
	int error;

	if (sc->lockInit) {
		sx_xlock(&sc->lock);
		error = rpiclkRestore(sc);
		if (error == 0)
			sc->detaching = true;
		sx_xunlock(&sc->lock);
		if (error != 0)
			return (error);
		error = rpiclkSysctlDetach(sc);
		if (error != 0) {
			sx_xlock(&sc->lock);
			sc->detaching = false;
			sx_xunlock(&sc->lock);
			return (error);
		}
		sx_destroy(&sc->lock);
		sc->lockInit = false;
	}
	if (sc->regs != NULL) {
		rpisocUnmap(sc->regs, sc->paddr);
		sc->regs = NULL;
	}
	return (0);
}

static int
rpiclkAttach(device_t dev)
{
	struct rpiclkSoftc *sc = device_get_softc(dev);
	phandle_t node;
	int error, i;

	sc->dev = dev;
	sc->profile = rpiclkProfile();
	node = rpiclkNode();
	if (sc->profile == NULL || node == 0)
		return (ENXIO);
	if (rpiclkFdtPhys(node, &sc->paddr) != 0) {
		device_printf(dev, "cannot find the clock manager registers\n");
		return (ENXIO);
	}
	sc->regs = rpisocMap(sc->paddr);
	if (sc->regs == NULL) {
		device_printf(dev, "cannot map the clock manager\n");
		return (ENOMEM);
	}
	sc->ops.read = rpiclkRegRead;
	sc->ops.write = rpiclkRegWrite;
	sc->ops.delayUs = rpiclkDelay;
	sc->ops.ctx = sc;
	sx_init(&sc->lock, "rpiclk");
	sc->lockInit = true;

	error = 0;
	for (i = 0; i < RPICLK_UNITS && error == 0; i++) {
		sc->units[i].sc = sc;
		sc->units[i].unit = i;
		error = rpiclkHwRead(&sc->ops, i, &sc->units[i].found, NULL);
	}
	if (error == 0)
		error = rpiclkSysctlAttach(sc);
	if (error != 0) {
		/* Nothing was written yet: detach only closes. */
		(void)rpiclkDetach(dev);
		return (error);
	}
	device_printf(dev, "GPCLK0-2, control %s\n",
	    rpiclkAllowControl != 0 ? "allowed" : "off");
	return (0);
}

static device_method_t rpiclkMethods[] = {
	DEVMETHOD(device_identify,	rpiclkIdentify),
	DEVMETHOD(device_probe,		rpiclkProbe),
	DEVMETHOD(device_attach,	rpiclkAttach),
	DEVMETHOD(device_detach,	rpiclkDetach),

	DEVMETHOD_END
};

static driver_t rpiclkDriver = {
	RPICLK_NAME,
	rpiclkMethods,
	sizeof(struct rpiclkSoftc)
};

DRIVER_MODULE(rpiclk, simplebus, rpiclkDriver, 0, 0);
MODULE_VERSION(rpiclk, 1);
