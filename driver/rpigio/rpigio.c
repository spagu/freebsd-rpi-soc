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
 *  - Only pins 28 and 29 can be set; the direction word and every other
 *    pin, PWR_GPIO (20) included, are never written.  A pin of the two
 *    that the direction word showed as an input at attach (BT_ON comes up
 *    so under UEFI [M]) is not settable: it is an input in the caps and
 *    a store answers EIO without touching the bank state.
 *  - The layout (data word, direction word, 1 = input) is not public
 *    [U].  Before any write attach checks that the direction word shows
 *    pin 20 as an input and pin 28 (WL_ON, driven by working Wi-Fi) as an
 *    output.  If not, the device attaches read-only: stores fail with
 *    EIO, the reason is in dmesg and in the state sysctl.
 *
 * Detach leaves the pins as they are: it switches neither WL_ON nor
 * BT_ON.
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
 * The driver and the child are named "gpio": gpiobus registers only under
 * that devclass, so another name gets no gpiobus and no gpioc.  The module
 * is still rpigio.
 */
#define	RPIGIO_NAME	"gpio"

static device_t	rpigioChild;		/* of nexus0, ours */

static const char *
rpigioPinDir(uint32_t pin, uint32_t dir)
{

	return ((rpigioPinCaps(pin, dir) & RPIGIO_CAP_OUTPUT) != 0 ?
	    "output" : "input, not settable");
}

/* dev.gpio.N.state: the text of rpigioStateText(), read under the mutex. */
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
		sc->state = RPIGIO_STATE_OK;
	} else {
		sc->state = RPIGIO_STATE_READONLY;
		device_printf(dev, "direction word 0x%08x does not show pin %d "
		    "as input and pin %d as output: read-only, nothing is "
		    "written\n", sc->dir, RPIGIO_PIN_PWR, RPIGIO_PIN_WL_ON);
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
	    rpigioSysctlState, "A", "Bank state: attached, read-only or failed");
	device_printf(dev, "WL_ON is pin %d (%s), BT_ON pin %d (%s); data "
	    "0x%08x dir 0x%08x%s\n", RPIGIO_PIN_WL_ON,
	    rpigioPinDir(RPIGIO_PIN_WL_ON, sc->dir), RPIGIO_PIN_BT_ON,
	    rpigioPinDir(RPIGIO_PIN_BT_ON, sc->dir), data, sc->dir,
	    sc->state == RPIGIO_STATE_OK ? "" : " (read-only)");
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
