/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpiauxspi: the auxiliary SPI masters SPI1 and SPI2 of the BCM2835
 * family (Pi 3 B, Zero 2 W, Pi 4) as spibus(4) controllers.  GENERIC has
 * bcm2835_spi for SPI0 only [R: sys/arm/broadcom/bcm2835].
 *
 * Attachment.  The device tree has a node per controller ("brcm,bcm2835-
 * aux-spi", `reg` of 0x40 bytes at the controller's window, status
 * "disabled" by default [R: the Pi 4's device tree]); simplebus creates
 * a device for it even when it is disabled, so this driver matches the
 * compatible string and does not require status "okay": loading the
 * module is the opt-in.  Nothing else in FreeBSD claims these nodes [R:
 * no driver in the tree matches "brcm,bcm2835-aux-spi" or
 * "brcm,bcm2835-aux"].  The board must be one whose profile has an aux
 * SPI clock (rpisoc_board.h).
 *
 * Sharing the auxiliary block with the mini UART.  The block's enable
 * word AUX_ENABLES (offset 4) holds the mini UART's bit as well, and
 * freebsd-rpi-bt uses that UART.  The module maps only its own 0x40-byte
 * window (the device tree gives the mini UART the window at 0x40 and the
 * controllers 0x80 and 0xc0, so the windows are disjoint [R]) and, for
 * AUX_ENABLES, a separate four-byte range that it allocates shareable.
 * It never writes anything but a read-modify-write of its own bit under
 * a module-wide lock, and clears that bit at detach only when it was the
 * one that set it.  AUX_IRQ (offset 0) is never touched and the shared
 * interrupt is not claimed: transfers are polled.
 *
 * Pins.  The module does not change pin muxing.  Attach fails unless
 * SCLK, MOSI and MISO are on alt4 as the gpio driver reports
 * (dev.gpio.0.pin.P.function), and each chip select pin is checked at
 * its first transfer; the message gives the sysctl to set.  After
 * setting the pins, unload and load the module again.
 *
 * Clock.  The controller divides the system clock [R: datasheet 2.3.1].
 * Its rate is the firmware's CORE clock, asked at each transfer that may
 * sleep, or hw.rpiauxspi.coreHz when set; whether CORE is the system
 * clock is [U] and the loop-back test shows it.
 *
 * Load: probe, map, enable bit, stop state, spibus child.
 * Unload: the reverse (rpiauxspiTeardown), safe after a partial attach.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>

#include <dev/spibus/spi.h>
#include <dev/spibus/spibusvar.h>

#include "spibus_if.h"

#include "rpisoc_detect.h"
#include "rpiauxspi_reg.h"
#include "rpiauxspi_var.h"

static struct ofw_compat_data rpiauxspiCompat[] = {
	{ "brcm,bcm2835-aux-spi",	1 },
	{ NULL,				0 }
};

/* Serialises the read-modify-write of AUX_ENABLES between controllers. */
static struct mtx rpiauxspiEnablesMtx;
MTX_SYSINIT(rpiauxspiEnables, &rpiauxspiEnablesMtx, "rpiauxspi enables",
    MTX_DEF);

static int
rpiauxspiProbe(device_t dev)
{
	const struct rpisocProfile *profile;

	if (ofw_bus_search_compatible(dev, rpiauxspiCompat)->ocd_data == 0)
		return (ENXIO);
	profile = rpisocDetect();
	if (profile == NULL || profile->auxSpiClockId == 0)
		return (ENXIO);
	device_set_desc(dev, "BCM2835 auxiliary SPI controller");
	return (BUS_PROBE_DEFAULT);
}

/* Set our bit in AUX_ENABLES, remembering whether it was clear. */
static void
rpiauxspiEnable(struct rpiauxspiSoftc *sc)
{
	uint32_t cur, next;

	mtx_lock(&rpiauxspiEnablesMtx);
	cur = bus_read_4(sc->enRes, 0);
	next = rpiauxspiEnablesSet(cur, sc->loc.enableBit, &sc->weSetEnable);
	if (next != cur)
		bus_write_4(sc->enRes, 0, next);
	mtx_unlock(&rpiauxspiEnablesMtx);
	sc->enabled = true;
}

/* Clear our bit in AUX_ENABLES if we were the one that set it. */
static void
rpiauxspiDisable(struct rpiauxspiSoftc *sc)
{
	uint32_t cur, next;

	mtx_lock(&rpiauxspiEnablesMtx);
	cur = bus_read_4(sc->enRes, 0);
	next = rpiauxspiEnablesClear(cur, sc->loc.enableBit,
	    sc->weSetEnable);
	if (next != cur)
		bus_write_4(sc->enRes, 0, next);
	mtx_unlock(&rpiauxspiEnablesMtx);
	sc->enabled = false;
	sc->weSetEnable = false;
}

/* Undo whatever rpiauxspiAttach() did, in reverse order. */
static void
rpiauxspiTeardown(struct rpiauxspiSoftc *sc)
{

	if (sc->enabled) {
		rpiauxspiHwStop(sc);
		rpiauxspiDisable(sc);
	}
	if (sc->enRes != NULL) {
		bus_release_resource(sc->dev, SYS_RES_MEMORY, 1, sc->enRes);
		sc->enRes = NULL;
	}
	if (sc->mem != NULL) {
		bus_release_resource(sc->dev, SYS_RES_MEMORY, 0, sc->mem);
		sc->mem = NULL;
	}
}

/* Windows, pins, clock: everything that can be refused before a write. */
static int
rpiauxspiMap(struct rpiauxspiSoftc *sc)
{
	device_t dev = sc->dev;
	rman_res_t start, count, enStart;
	int rid;

	if (bus_get_resource(dev, SYS_RES_MEMORY, 0, &start, &count) != 0 ||
	    rpiauxspiLocate(start, count, &sc->loc) != 0) {
		device_printf(dev, "not a SPI1 or SPI2 window\n");
		return (ENXIO);
	}
	rid = 0;
	sc->mem = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid,
	    RF_ACTIVE);
	if (sc->mem == NULL) {
		device_printf(dev, "cannot allocate the register window\n");
		return (ENXIO);
	}
	enStart = sc->loc.auxBase + RPIAUXSPI_ENABLES_OFF;
	rid = 1;
	sc->enRes = bus_alloc_resource(dev, SYS_RES_MEMORY, &rid, enStart,
	    enStart + sizeof(uint32_t) - 1, sizeof(uint32_t),
	    RF_ACTIVE | RF_SHAREABLE);
	if (sc->enRes == NULL) {
		device_printf(dev, "cannot allocate AUX_ENABLES\n");
		return (ENXIO);
	}
	return (0);
}

static int
rpiauxspiCheckPins(struct rpiauxspiSoftc *sc)
{
	static const enum rpiauxspiPinRole roles[] = {
		RPIAUXSPI_PIN_SCLK, RPIAUXSPI_PIN_MOSI, RPIAUXSPI_PIN_MISO,
	};
	size_t i;

	for (i = 0; i < nitems(roles); i++)
		if (rpiauxspiPinCheck(sc->dev, sc->loc.ctrl, roles[i], 0) != 0)
			return (ENXIO);
	return (0);
}

static int
rpiauxspiAttach(device_t dev)
{
	struct rpiauxspiSoftc *sc = device_get_softc(dev);
	const struct rpisocProfile *profile;
	uint32_t hz;
	int error;

	sc->dev = dev;
	sc->cntl0 = RPIAUXSPI_NO_CNTL0;
	sx_init(&sc->lock, "rpiauxspi");
	profile = rpisocDetect();
	sc->clockId = profile->auxSpiClockId;

	error = rpiauxspiMap(sc);
	if (error == 0)
		error = rpiauxspiCheckPins(sc);
	if (error == 0 && rpiauxspiSysHz(sc, true, &hz) != 0) {
		device_printf(dev, "no system clock rate: the firmware gave "
		    "none; set hw.rpiauxspi.coreHz\n");
		error = ENXIO;
	}
	if (error != 0) {
		rpiauxspiTeardown(sc);
		sx_destroy(&sc->lock);
		return (error);
	}

	rpiauxspiEnable(sc);
	rpiauxspiHwStop(sc);
	device_add_child(dev, "spibus", DEVICE_UNIT_ANY);
	bus_attach_children(dev);
	device_printf(dev, "SPI%u, system clock %u Hz%s\n", sc->loc.ctrl + 1,
	    hz, sc->weSetEnable ? "" : ", already enabled");
	return (0);
}

static int
rpiauxspiDetach(device_t dev)
{
	struct rpiauxspiSoftc *sc = device_get_softc(dev);
	int error;

	error = bus_generic_detach(dev);
	if (error != 0)
		return (error);
	rpiauxspiTeardown(sc);
	sx_destroy(&sc->lock);
	return (0);
}

/* The one child, spibus, needs the controller's own node for its children. */
static phandle_t
rpiauxspiGetNode(device_t bus, device_t dev)
{

	return (ofw_bus_get_node(bus));
}

static device_method_t rpiauxspiMethods[] = {
	DEVMETHOD(device_probe,		rpiauxspiProbe),
	DEVMETHOD(device_attach,	rpiauxspiAttach),
	DEVMETHOD(device_detach,	rpiauxspiDetach),

	DEVMETHOD(spibus_transfer,	rpiauxspiTransfer),

	DEVMETHOD(ofw_bus_get_node,	rpiauxspiGetNode),

	DEVMETHOD_END
};

/* The devclass is "spi": spibus and ofw_spibus attach under that name. */
static driver_t rpiauxspiDriver = {
	"spi",
	rpiauxspiMethods,
	sizeof(struct rpiauxspiSoftc),
};

DRIVER_MODULE(rpiauxspi, simplebus, rpiauxspiDriver, 0, 0);
MODULE_VERSION(rpiauxspi, 1);
MODULE_DEPEND(rpiauxspi, spibus, 1, 1, 1);
