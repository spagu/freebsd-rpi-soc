/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpirng: the Raspberry Pi 5 hardware random number generator (RNG200,
 * node rng@7d208000, "brcm,bcm2711-rng200") as a source for random(4).
 * Every register fact comes from the bcm2838 configuration of FreeBSD
 * bcm2835_rng.c (bcmrng) [R]: control 0x00 with RBGEN in bit 0, data
 * 0x20, count 0x24 (mask 0xff); start sets RBGEN, stop clears it, and
 * ten empty reads in a row mean a stall that is answered by a stop and
 * a start.  See rpirng_reg.h and rpirng_hw.c.
 *
 * Why this is not an attachment of bcmrng (in GENERIC): that driver
 * already matches this compatible string, but it attaches only through
 * the device tree, and its register code and configuration tables are
 * static.  The Pi 5 starts through ACPI, so no device tree node exists
 * and nothing attaches [M].  A module cannot reuse static code without
 * a change in the tree, so this module carries the same few register
 * accesses (rpirng_hw.c).
 *
 * Why a pure source (random_source_register, RANDOM_PURE_BROADCOM) and
 * not bcmrng's callout with random_harvest_queue: random(4) calls
 * rs_read itself at its own pace (random_kthread, several times a
 * second, more often until seeded), so the module needs no callout to
 * start and stop, and data goes in directly with the pure-source health
 * test.  rs_read must not sleep: it runs inside an epoch section, so it
 * takes a spin mutex and returns what the FIFO holds now.  The source
 * id is the one bcmrng uses; the two are never loaded together because
 * this module refuses boards whose profile has no rngBase.
 *
 * Load: detect, map, save control, start, register, sysctls.
 * Unload: the reverse (rpirngTeardown), safe after a partial load.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/random.h>

#include <dev/random/randomdev.h>

#include "rpisoc_detect.h"
#include "rpirng_var.h"

struct rpirngSoftc rpirng;

/* random(4) asks for `count` bytes; rpirngHwRead() never waits. */
static u_int
rpirngRead(void *buf, u_int count)
{
	struct rpirngSoftc *sc = &rpirng;
	u_int got;

	mtx_lock_spin(&sc->mtx);
	got = rpirngHwRead(sc->regs, buf, count, &sc->stat);
	mtx_unlock_spin(&sc->mtx);
	return (got);
}

static const struct random_source rpirngSource = {
	.rs_ident = "Raspberry Pi 5 RNG200",
	.rs_source = RANDOM_PURE_BROADCOM,
	.rs_read = rpirngRead,
};

/* Undo whatever rpirngLoad() did, in reverse order. */
static void
rpirngTeardown(struct rpirngSoftc *sc)
{

	rpirngSysctlDetach(sc);
	if (sc->registered) {
		/* Returns after the last rs_read has finished. */
		random_source_deregister(&rpirngSource);
		sc->registered = 0;
	}
	if (sc->started) {
		rpirngHwRestore(sc->regs, sc->savedCtrl);
		sc->started = 0;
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

static int
rpirngLoad(struct rpirngSoftc *sc)
{
	const struct rpisocProfile *profile;

	profile = rpisocDetect();
	if (profile == NULL || profile->rngBase == 0) {
		printf("rpirng: no RNG200 block to start on this board; "
		    "on Pi 4 and Zero 2 W bcmrng covers it\n");
		return (ENXIO);
	}
	mtx_init(&sc->mtx, "rpirng", NULL, MTX_SPIN);
	sc->mtxReady = 1;
	memset(&sc->stat, 0, sizeof(sc->stat));	/* counters of an earlier load */

	sc->paddr = profile->rngBase;
	sc->regs = rpisocMap(sc->paddr);
	if (sc->regs == NULL) {
		printf("rpirng: cannot map the RNG200 block\n");
		rpirngTeardown(sc);
		return (ENOMEM);
	}
	sc->savedCtrl = rpirngHwCtrl(sc->regs);
	rpirngHwStart(sc->regs);
	sc->started = 1;

	random_source_register(&rpirngSource);
	sc->registered = 1;
	rpirngSysctlAttach(sc);
	return (0);
}

static int
rpirngModevent(module_t mod, int type, void *arg)
{

	switch (type) {
	case MOD_LOAD:
		return (rpirngLoad(&rpirng));
	case MOD_UNLOAD:
		rpirngTeardown(&rpirng);
		return (0);
	case MOD_SHUTDOWN:
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t rpirngMod = {
	"rpirng",
	rpirngModevent,
	NULL
};

DECLARE_MODULE(rpirng, rpirngMod, SI_SUB_RANDOM, SI_ORDER_FOURTH);
MODULE_VERSION(rpirng, 1);
MODULE_DEPEND(rpirng, random_harvestq, 1, 1, 1);
