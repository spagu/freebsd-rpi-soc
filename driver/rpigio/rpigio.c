/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpigio: GIO bank 0 of the Raspberry Pi 5 (BCM2712) as a gpio(4)
 * controller, so that other modules drive WL_ON (pin 28) and BT_ON
 * (pin 29) through gpiobus and /dev/gpiocN instead of each mapping the
 * bank on its own.
 *
 * Under UEFI and ACPI FreeBSD attaches nothing to this block and the
 * tables do not list it, so the device is made here: identify() adds a
 * child of nexus0 with the bank's memory range set by bus_set_resource()
 * (nexus hands that range to its direct child on a default allocation),
 * as other ACPI-booted Pi 5 modules do.  The bank's address and register
 * offsets come from the board profile (rpisoc_board.h); on any other
 * board no child is added and probe refuses.
 *
 *  - One owner: attach reserves the range with bus_alloc_resource() and
 *    keeps it until detach, so a second owner of the range fails.
 *  - Every store is read, store, read back under a spin mutex.  If the
 *    store did not take, or an output other than the pin moved, both
 *    words are logged and this and every later store fails with EIO.
 *    Inputs are left out: the power button changes on its own.
 *  - Only pins 28 and 29 can be set.  The firmware leaves BT_ON (29) an
 *    input; the first request to make it an output (gpio_pin_setflags
 *    OUTPUT, or the first store while it is still an input) sets its data
 *    bit to 0, so the radio stays off, then clears bit 29 of the
 *    direction word and reads it back: it must show only that bit
 *    changed, else the fault is latched like a failed store.  No other
 *    direction bit is ever written; WL_ON (28) and PWR_GPIO (20) keep
 *    their direction and PWR_GPIO is never written.
 *  - Two modes, chosen by the loader tunable hw.rpigio.write: 0 (the
 *    default) is check mode, which reads the layout and logs it and
 *    writes nothing; 1 is use mode, which allows the stores above.
 *  - The layout (data word, direction word, 1 = input) is not public
 *    [U].  Before any write attach checks that the direction word shows
 *    pin 20 as an input and pin 28 as an output; pin 29 may be either.  If not, the
 *    device attaches read-only: stores fail with EIO, the reason is in
 *    dmesg and in dev.gpio.<unit>.state.
 *
 * Detach leaves the pins as they are: it switches neither WL_ON nor
 * BT_ON and leaves BT_ON an output if it was made one (there is no
 * start-up state to restore: the firmware's was an input).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/gpio.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include <dev/gpio/gpiobusvar.h>

#include "gpio_if.h"

#include "rpisoc_detect.h"
#include "rpigio_rule.h"
#include "rpigio_var.h"

/*
 * The devclass is "gpio": gpiobus attaches only under a parent of that
 * class, and cywfm tells this module from other owners by it.  The module
 * is still rpigio, so the state is dev.gpio.<unit>.state.
 */
#define	RPIGIO_NAME	"gpio"

static int rpigioWrite = 0;		/* hw.rpigio.write, loader tunable */

static SYSCTL_NODE(_hw, OID_AUTO, rpigio, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "Raspberry Pi 5 GIO bank 0 as gpio(4)");
SYSCTL_INT(_hw_rpigio, OID_AUTO, write, CTLFLAG_RDTUN, &rpigioWrite, 0,
    "Allow stores to WL_ON and BT_ON (0: check mode, nothing is written)");

static device_t	rpigioChild;		/* of nexus0, ours */

/* dev.gpio.<unit>.state: the text of rpigioStateText(), read under the mutex. */
static int
rpigioSysctlState(SYSCTL_HANDLER_ARGS)
{
	struct rpigioSoftc *sc = arg1;
	char text[RPIGIO_TEXT_LEN];
	enum rpigioState state;
	uint32_t word1, word2;

	mtx_lock_spin(&sc->mtx);
	state = sc->state;
	word1 = sc->word1;
	word2 = sc->word2;
	mtx_unlock_spin(&sc->mtx);
	rpigioStateText(text, sizeof(text), state, word1, word2);
	return (sysctl_handle_string(oidp, text, sizeof(text), req));
}

static void
rpigioIdentify(driver_t *driver, device_t parent)
{
	const struct rpisocProfile *profile;

	if (rpigioChild != NULL || device_get_unit(parent) != 0)
		return;
	profile = rpisocDetect();
	if (profile == NULL || profile->gio.base == 0)
		return;
	bus_topo_lock();
	rpigioChild = BUS_ADD_CHILD(parent, 0, RPIGIO_NAME, DEVICE_UNIT_ANY);
	if (rpigioChild != NULL)
		(void)bus_set_resource(rpigioChild, SYS_RES_MEMORY, 0,
		    profile->gio.base, profile->gio.bankSize);
	bus_topo_unlock();
}

static int
rpigioProbe(device_t dev)
{
	const struct rpisocProfile *profile;

	if (dev != rpigioChild)
		return (ENXIO);
	profile = rpisocDetect();
	if (profile == NULL || profile->gio.base == 0)
		return (ENXIO);
	device_set_desc(dev, "Raspberry Pi 5 GIO bank 0");
	return (BUS_PROBE_NOWILDCARD);
}

/* Mirror of rpigioAttach(), in reverse; also its failure path. */
static int
rpigioDetach(device_t dev)
{
	struct rpigioSoftc *sc = device_get_softc(dev);
	int error;

	if (sc->busdev != NULL) {
		error = gpiobus_detach_bus(dev);
		if (error != 0)
			return (error);
		sc->busdev = NULL;
	}
	if (mtx_initialized(&sc->mtx))
		mtx_destroy(&sc->mtx);
	if (sc->res != NULL)
		(void)bus_release_resource(dev, SYS_RES_MEMORY, 0, sc->res);
	sc->res = NULL;
	return (0);
}

static int
rpigioAttach(device_t dev)
{
	struct rpigioSoftc *sc = device_get_softc(dev);
	const struct rpisocProfile *profile = rpisocDetect();
	uint32_t data;
	int rid = 0;

	if (profile == NULL || profile->gio.base == 0)
		return (ENXIO);
	sc->dev = dev;
	sc->gio = profile->gio;
	sc->res = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid, RF_ACTIVE);
	if (sc->res == NULL) {
		device_printf(dev, "bank 0 at 0x%jx is reserved by another "
		    "owner\n", (uintmax_t)sc->gio.base);
		return (ENXIO);
	}
	data = bus_read_4(sc->res, sc->gio.dataOff);
	sc->dir = bus_read_4(sc->res, sc->gio.dirOff);
	sc->word1 = data;
	sc->word2 = sc->dir;
	if (rpigioLayoutOk(sc->dir)) {
		sc->state = rpigioWrite != 0 ? RPIGIO_STATE_OK :
		    RPIGIO_STATE_CHECK;
	} else {
		sc->state = RPIGIO_STATE_READONLY;
		device_printf(dev, "direction word 0x%08x does not show pin %d "
		    "as input and pin %d as output: read-only, "
		    "nothing is written\n", sc->dir, RPIGIO_PIN_PWR,
		    RPIGIO_PIN_WL_ON);
	}
	mtx_init(&sc->mtx, device_get_nameunit(dev), "rpigio", MTX_SPIN);
	sc->busdev = gpiobus_add_bus(dev);
	if (sc->busdev == NULL) {
		device_printf(dev, "cannot add gpiobus\n");
		rpigioDetach(dev);
		return (ENXIO);
	}
	bus_attach_children(dev);
	SYSCTL_ADD_PROC(device_get_sysctl_ctx(dev),
	    SYSCTL_CHILDREN(device_get_sysctl_tree(dev)), OID_AUTO, "state",
	    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    rpigioSysctlState, "A", "Bank state: attached, check mode, read-only or failed");
	device_printf(dev, "WL_ON is pin %d, BT_ON pin %d; data 0x%08x dir "
	    "0x%08x%s\n", RPIGIO_PIN_WL_ON, RPIGIO_PIN_BT_ON, data, sc->dir,
	    sc->state == RPIGIO_STATE_OK ? "" : sc->state ==
	    RPIGIO_STATE_CHECK ? " (check mode)" : " (read-only)");
	return (0);
}

static int
rpigioEvent(module_t mod, int what, void *arg)
{

	if (what == MOD_UNLOAD && rpigioChild != NULL) {
		bus_topo_lock();
		(void)device_delete_child(device_get_parent(rpigioChild),
		    rpigioChild);
		bus_topo_unlock();
		rpigioChild = NULL;
	}
	return (0);
}

static device_method_t rpigioMethods[] = {
	DEVMETHOD(device_identify,	rpigioIdentify),
	DEVMETHOD(device_probe,		rpigioProbe),
	DEVMETHOD(device_attach,	rpigioAttach),
	DEVMETHOD(device_detach,	rpigioDetach),

	DEVMETHOD(gpio_get_bus,		rpigioGetBus),
	DEVMETHOD(gpio_pin_max,		rpigioPinMax),
	DEVMETHOD(gpio_pin_getname,	rpigioPinGetName),
	DEVMETHOD(gpio_pin_getcaps,	rpigioPinGetCaps),
	DEVMETHOD(gpio_pin_getflags,	rpigioPinGetFlags),
	DEVMETHOD(gpio_pin_setflags,	rpigioPinSetFlags),
	DEVMETHOD(gpio_pin_get,		rpigioPinGet),
	DEVMETHOD(gpio_pin_set,		rpigioPinSet),
	DEVMETHOD(gpio_pin_toggle,	rpigioPinToggle),
	DEVMETHOD_END
};

static driver_t rpigioDriver = {
	RPIGIO_NAME,
	rpigioMethods,
	sizeof(struct rpigioSoftc),
};

DRIVER_MODULE(rpigio, nexus, rpigioDriver, rpigioEvent, NULL);
MODULE_DEPEND(rpigio, gpiobus, 1, 1, 1);
MODULE_VERSION(rpigio, 1);
