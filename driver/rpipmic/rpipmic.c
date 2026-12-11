/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpipmic: read-only view of the MxL7704 PMIC of the Raspberry Pi 4 over
 * I2C: its temperature code and the two ADC inputs AN0 and AN1.
 *
 * Which I2C bus the PMIC is on is not known [U]: every ARM I2C controller
 * in the Pi 4 device tree is disabled, so no iicbus exists until the owner
 * enables one in config.txt.  The bus may also be shared with the
 * firmware.  So the module does nothing unless the loader tunable
 * hw.rpipmic.enable is 1 (default 0), and only on a board whose profile
 * has a PMIC address (the Pi 4).  When it is on, the iicbus driver's
 * identify step adds one child per iicbus (hw.rpipmic.bus selects one
 * unit; -1, the default, is every bus), at the profile's address or
 * hw.rpipmic.addr.
 *
 * Probing the device means reading it: attach reads register 0x1b once,
 * and when that transfer fails the module does not attach (ENXIO) and
 * prints one line.  A stuck bus or another device at the address is
 * possible on a bus that is not the PMIC's; the reads only select a
 * register (the one byte written is the register number) and never write
 * data, see rpipmic_hw.c.
 *
 * Load: identify (child), probe, one read, sysctls.
 * Unload: the reverse (rpipmicDetach), safe after a partial attach.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <dev/iicbus/iiconf.h>
#include <dev/iicbus/iicbus.h>

#include "iicbus_if.h"

#include "rpisoc_detect.h"
#include "rpipmic_var.h"

static int rpipmicEnable;
static int rpipmicAddr;
static int rpipmicBus = -1;

static SYSCTL_NODE(_hw, OID_AUTO, rpipmic, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "MxL7704 PMIC of the Raspberry Pi 4 (read-only)");
SYSCTL_INT(_hw_rpipmic, OID_AUTO, enable, CTLFLAG_RDTUN, &rpipmicEnable, 0,
    "Look for the PMIC on the iicbus (1: yes; default 0)");
SYSCTL_INT(_hw_rpipmic, OID_AUTO, addr, CTLFLAG_RDTUN, &rpipmicAddr, 0,
    "7-bit I2C address of the PMIC (0: the board profile's)");
SYSCTL_INT(_hw_rpipmic, OID_AUTO, bus, CTLFLAG_RDTUN, &rpipmicBus, 0,
    "Unit of the only iicbus to look on (-1: every one)");

/* Add the PMIC as a child of an iicbus, when enabled and wanted. */
static void
rpipmicIdentify(driver_t *driver, device_t parent)
{
	const struct rpisocProfile *profile;
	device_t child;
	int addr;

	if (rpipmicEnable != 1 || !rpipmicBusMatch(rpipmicBus,
	    device_get_unit(parent)))
		return;
	profile = rpisocDetect();
	if (profile == NULL)
		return;
	addr = rpipmicAddrChoose(profile->pmicAddr, rpipmicAddr);
	if (addr == 0)
		return;
	if (device_find_child(parent, driver->name, DEVICE_UNIT_ANY) != NULL)
		return;
	child = BUS_ADD_CHILD(parent, 0, driver->name, DEVICE_UNIT_ANY);
	if (child == NULL) {
		device_printf(parent, "%s: cannot add the PMIC\n", driver->name);
		return;
	}
	iicbus_set_addr(child, RPIPMIC_BUS_ADDR(addr));
}

static int
rpipmicProbe(device_t dev)
{

	device_set_desc(dev, "MxL7704 PMIC (read-only)");
	return (BUS_PROBE_NOWILDCARD);
}

/* Undo whatever rpipmicAttach() did, in reverse order. */
static int
rpipmicDetach(device_t dev)
{
	struct rpipmicSoftc *sc = device_get_softc(dev);
	int error;

	error = rpipmicSysctlDetach(sc);
	if (error != 0)
		return (error);
	sx_destroy(&sc->lock);
	return (0);
}

static int
rpipmicAttach(device_t dev)
{
	struct rpipmicSoftc *sc = device_get_softc(dev);
	uint8_t code;
	int error;

	sc->dev = dev;
	sc->addr = iicbus_get_addr(dev);
	sx_init(&sc->lock, "rpipmic");

	error = rpipmicRead(sc, RPIPMIC_REG_TEMP, true, &code);
	if (error != 0) {
		device_printf(dev, "no answer at address 0x%02x (error %d); "
		    "not attaching\n", sc->addr >> 1, error);
		sx_destroy(&sc->lock);
		return (ENXIO);
	}
	error = rpipmicSysctlAttach(sc);
	if (error != 0) {
		(void)rpipmicDetach(dev);
		return (error);
	}
	device_printf(dev, "address 0x%02x, temperature code %u\n",
	    sc->addr >> 1, code);
	return (0);
}

static device_method_t rpipmicMethods[] = {
	DEVMETHOD(device_identify,	rpipmicIdentify),
	DEVMETHOD(device_probe,		rpipmicProbe),
	DEVMETHOD(device_attach,	rpipmicAttach),
	DEVMETHOD(device_detach,	rpipmicDetach),

	DEVMETHOD_END
};

static driver_t rpipmicDriver = {
	"rpipmic",
	rpipmicMethods,
	sizeof(struct rpipmicSoftc)
};

DRIVER_MODULE(rpipmic, iicbus, rpipmicDriver, NULL, NULL);
MODULE_DEPEND(rpipmic, iicbus, 1, 1, 1);
MODULE_VERSION(rpipmic, 1);
