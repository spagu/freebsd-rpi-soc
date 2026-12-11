/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpibscs: the BSC/SPI slave block of the BCM2835 family (Pi 3 B, Zero
 * 2 W, Pi 4) as an I2C peripheral, /dev/rpibscs0.  Register facts: the
 * BCM2835 ARM Peripherals chapter 11 [R]; the pins and the block's
 * presence on the BCM2711: the BCM2711 ARM Peripherals GPIO table [R].
 * See rpibscs_reg.h, rpibscs_hw.c and docs/modules.md.
 *
 * The tree has no driver and no device tree node for the block, so it is
 * mapped by address, translated from the bus address through the board's
 * own device tree (rpibscs_fdt.c).  The module never changes a pin
 * function and never touches a register until hw.rpibscs.enable is set:
 * loading only maps the block and creates the device.
 *
 * Load: detect, translate, map the block and the GPIO block, device,
 * sysctls.  Unload: the reverse (rpibscsTeardown), safe after a partial
 * load; the block is disabled first, which writes CR and SLV back.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/lock.h>
#include <sys/mutex.h>

#include "rpisoc_detect.h"
#include "rpibscs_reg.h"
#include "rpibscs_var.h"

struct rpibscsSoftc rpibscs;

/* Undo whatever rpibscsLoad() did, in reverse order. */
static void
rpibscsTeardown(struct rpibscsSoftc *sc)
{

	rpibscsSysctlDetach(sc);
	rpibscsDisable(sc);
	rpibscsDevDestroy(sc);
	if (sc->callReady) {
		callout_drain(&sc->poll);
		sc->callReady = 0;
	}
	if (sc->gpio != NULL) {
		rpisocUnmap(sc->gpio, sc->gpioPaddr);
		sc->gpio = NULL;
	}
	if (sc->regs != NULL) {
		rpisocUnmap(sc->regs, sc->paddr);
		sc->regs = NULL;
	}
	if (sc->mtxReady) {
		mtx_destroy(&sc->mtx);
		sc->mtxReady = 0;
	}
}

/* Map the block and the GPIO block at the bus addresses' translations. */
static int
rpibscsMap(struct rpibscsSoftc *sc)
{

	if (rpibscsFdtPhys(sc->bscs.busBase, &sc->paddr) != 0 ||
	    rpibscsFdtPhys(RPIBSCS_GPIO_BUS, &sc->gpioPaddr) != 0) {
		printf("rpibscs: cannot translate the block's bus address "
		    "through the device tree /soc ranges\n");
		return (ENXIO);
	}
	sc->regs = rpisocMap(sc->paddr);
	sc->gpio = rpisocMap(sc->gpioPaddr);
	if (sc->regs == NULL || sc->gpio == NULL) {
		printf("rpibscs: cannot map the block\n");
		return (ENOMEM);
	}
	return (0);
}

static int
rpibscsLoad(struct rpibscsSoftc *sc)
{
	const struct rpisocProfile *profile;
	int error;

	profile = rpisocDetect();
	if (profile == NULL || profile->bscs.busBase == 0) {
		printf("rpibscs: no BSC/SPI slave block on this board\n");
		return (ENXIO);
	}
	sc->bscs = profile->bscs;
	sc->board = profile->name;
	sc->pollUs = RPIBSCS_POLL_US_DEFAULT;
	sc->address = 0;
	memset(&sc->stat, 0, sizeof(sc->stat));	/* counters of an earlier load */
	mtx_init(&sc->mtx, "rpibscs", NULL, MTX_DEF);
	sc->mtxReady = 1;
	callout_init_mtx(&sc->poll, &sc->mtx, 0);
	sc->callReady = 1;
	rpibscsRingInit(&sc->rx, sc->rxBuf, sizeof(sc->rxBuf));
	rpibscsRingInit(&sc->tx, sc->txBuf, sizeof(sc->txBuf));

	error = rpibscsMap(sc);
	if (error == 0)
		error = rpibscsDevCreate(sc);
	if (error != 0) {
		rpibscsTeardown(sc);
		return (error);
	}
	rpibscsSysctlAttach(sc);
	printf("rpibscs: %s, block at 0x%jx, GPIO at 0x%jx, disabled; "
	    "set hw.rpibscs.address and hw.rpibscs.enable\n", sc->board,
	    (uintmax_t)sc->paddr, (uintmax_t)sc->gpioPaddr);
	return (0);
}

static int
rpibscsModevent(module_t mod, int type, void *arg)
{

	switch (type) {
	case MOD_LOAD:
		return (rpibscsLoad(&rpibscs));
	case MOD_UNLOAD:
		rpibscsTeardown(&rpibscs);
		return (0);
	case MOD_SHUTDOWN:
		rpibscsDisable(&rpibscs);
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t rpibscsMod = {
	"rpibscs",
	rpibscsModevent,
	NULL
};

DECLARE_MODULE(rpibscs, rpibscsMod, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(rpibscs, 1);
