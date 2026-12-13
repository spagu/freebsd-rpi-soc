/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpirng: the hardware random number generator of the Raspberry Pi as a
 * source for random(4).  It works in one of two ways, chosen at load:
 *
 * bcmrng	The kernel's bcm2835_rng driver (bcmrng, in the arm64 GENERIC)
 *		is attached: Pi 4, Pi 3 B, Zero 2 W.  It reads the block and
 *		queues the data, but never registers a source, so random(4)
 *		drops all of it [R: random_harvest_queue() in sys/random.h].
 *		The module registers the source in its place and touches no
 *		register; from then on the driver's data is used.  A kernel
 *		whose driver registers itself is left alone.
 * own		No driver is attached and the profile gives the block's
 *		address: the Pi 5 (RNG200; started through ACPI, so there is
 *		no device tree node to attach to [M]) and the Pi 2 B (BCM2835
 *		block; the armv7 GENERIC has no driver [M]).  The module reads
 *		the registers itself, with the few accesses of bcm2835_rng.c
 *		[R] (rpirng_hw.c), whose own code is static.
 *
 * With own registers the source has an rs_read: random(4) calls it at its
 * own pace, so there is no callout to start and stop.  rs_read must not
 * sleep: it runs inside an epoch section, so it takes a spin mutex and
 * returns what the FIFO holds now.
 *
 * Unload reverses the load (rpirngTeardown), safe after a partial load.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/bus.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/random.h>
#include <sys/sysctl.h>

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
	got = rpirngHwRead(sc->regs, sc->lay, buf, count, &sc->stat);
	mtx_unlock_spin(&sc->mtx);
	return (got);
}

static const struct random_source rpirngSourceRng200 = {
	.rs_ident = "Raspberry Pi 5 RNG200",
	.rs_source = RANDOM_PURE_BROADCOM,
	.rs_read = rpirngRead,
};

static const struct random_source rpirngSourceBcm2835 = {
	.rs_ident = "Raspberry Pi 2 hardware RNG",
	.rs_source = RANDOM_PURE_BROADCOM,
	.rs_read = rpirngRead,
};

/* No rs_read: bcmrng queues its data from a callout. */
static const struct random_source rpirngSourceBcmrng = {
	.rs_ident = "Raspberry Pi hardware RNG, read by bcmrng",
	.rs_source = RANDOM_PURE_BROADCOM,
};

/* The kernel's own driver is attached. */
static bool
rpirngBcmrngAttached(void)
{
	devclass_t dc;
	device_t dev;

	dc = devclass_find("bcmrng");
	dev = dc != NULL ? devclass_get_device(dc, 0) : NULL;
	return (dev != NULL && device_is_attached(dev));
}

/*
 * That driver registers its source itself, as patches/0005 makes it do, and
 * the list of sources names it.
 */
static bool
rpirngBcmrngRegistered(void)
{
	char *list;
	size_t len = 256;
	bool found = false;

	list = malloc(len, M_TEMP, M_WAITOK | M_ZERO);
	len--;
	if (kernel_sysctlbyname(curthread, "kern.random.random_sources", list,
	    &len, NULL, 0, NULL, 0) == 0)
		found = strstr(list, "BCM2835") != NULL;
	free(list, M_TEMP);
	return (found);
}

/* Undo whatever rpirngLoad() did, in reverse order. */
static void
rpirngTeardown(struct rpirngSoftc *sc)
{

	rpirngSysctlDetach(sc);
	if (sc->source != NULL) {
		/* Returns after the last rs_read has finished. */
		random_source_deregister(sc->source);
		sc->source = NULL;
	}
	if (sc->started) {
		rpirngHwRestore(sc->regs, sc->lay, &sc->saved);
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

static void
rpirngRegister(struct rpirngSoftc *sc, const struct random_source *source)
{

	random_source_register(source);
	sc->source = source;
	rpirngSysctlAttach(sc);
}

/* Mode "own": map, save, start, register. */
static int
rpirngLoadOwn(struct rpirngSoftc *sc, const struct rpisocProfile *profile)
{

	mtx_init(&sc->mtx, "rpirng", NULL, MTX_SPIN);
	sc->mtxReady = 1;
	memset(&sc->stat, 0, sizeof(sc->stat));	/* counters of an earlier load */

	sc->lay = profile->rngBcm2835 ? &rpirngBcm2835 : &rpirngRng200;
	sc->paddr = profile->rngBase;
	sc->regs = rpisocMap(sc->paddr);
	if (sc->regs == NULL) {
		printf("rpirng: cannot map the RNG block\n");
		rpirngTeardown(sc);
		return (ENOMEM);
	}
	rpirngHwSave(sc->regs, sc->lay, &sc->saved);
	rpirngHwStart(sc->regs, sc->lay);
	sc->started = 1;
	rpirngRegister(sc, profile->rngBcm2835 ? &rpirngSourceBcm2835 :
	    &rpirngSourceRng200);
	return (0);
}

static int
rpirngLoad(struct rpirngSoftc *sc)
{
	const struct rpisocProfile *profile;

	profile = rpisocDetect();
	if (profile == NULL) {
		printf("rpirng: not a board this module knows\n");
		return (ENXIO);
	}
	if (rpirngBcmrngAttached()) {
		if (rpirngBcmrngRegistered()) {
			printf("rpirng: the kernel's bcmrng registers its "
			    "source itself, nothing to do\n");
			return (EEXIST);
		}
		rpirngRegister(sc, &rpirngSourceBcmrng);
		return (0);
	}
	if (profile->rngBase == 0) {
		printf("rpirng: the kernel's bcmrng is not attached; load the "
		    "module after the boot, from kld_list in rc.conf\n");
		return (ENXIO);
	}
	return (rpirngLoadOwn(sc, profile));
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
