/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * softwire: a test-only module that replaces jumper wires by the SoC's
 * internal pull resistors.  A pin that keeps its alternate function sees
 * the level its pull gives, so
 *   - the mirror copies one pin's level to another pin's pull (SPI1 MOSI
 *     to MISO for rpiauxspi), and
 *   - a bit-banged I2C master drives SDA only through its pull (for
 *     the BSC slave of rpibscs).
 * See softwire_pull.h and softwire_run.c.  Not in MODULES, not installed;
 * `make softwire` at the top builds it.
 *
 * Load: detect the board, translate and map the GPIO block, save the
 * pull state, task queue, sysctls.  Unload is the reverse
 * (softwireTeardown), safe after a partial load: the mirror is stopped
 * first, the pulls of the pins used are put back last.  /dev/mem is never
 * used.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/smp.h>
#include <sys/taskqueue.h>

#include "rpisoc_detect.h"
#include "softwire.h"

struct softwireSoftc softwire;

/* Undo whatever softwireLoad() did, in reverse order. */
static void
softwireTeardown(struct softwireSoftc *sc)
{

	softwireSysctlDetach(sc);
	if (sc->tqReady) {
		softwireMirrorStop(sc);
		taskqueue_drain(sc->tq, &sc->task);
		taskqueue_free(sc->tq);
		sc->tqReady = 0;
	}
	if (sc->gpio != NULL) {
		softwirePullRelease(&sc->pull);
		rpisocUnmap(sc->gpio, sc->gpioPaddr);
		sc->gpio = NULL;
	}
	if (sc->mtxReady) {
		mtx_destroy(&sc->mtx);
		sc->mtxReady = 0;
	}
}

static int
softwireLoad(struct softwireSoftc *sc)
{
	const struct softwireBoard *board;

	memset(sc, 0, sizeof(*sc));
	sc->profile = rpisocDetect();
	board = sc->profile != NULL ?
	    softwireBoardFind(sc->profile->board) : NULL;
	if (board == NULL || sc->profile->bscs.busBase == 0) {
		printf("softwire: no pull table for this board\n");
		return (ENXIO);
	}
	sc->sda = sc->profile->bscs.pin[0];
	sc->scl = sc->profile->bscs.pin[1];
	sc->halfUs = SOFTWIRE_HALF_US_DEFAULT;
	snprintf(sc->pinsText, sizeof(sc->pinsText), "sda=%u scl=%u",
	    sc->sda, sc->scl);
	if (rpibscsFdtPhys(SOFTWIRE_GPIO_BUS, &sc->gpioPaddr) != 0) {
		printf("softwire: cannot translate the GPIO block's bus "
		    "address through the device tree /soc ranges\n");
		return (ENXIO);
	}
	sc->gpio = rpisocMap(sc->gpioPaddr);
	if (sc->gpio == NULL) {
		printf("softwire: cannot map the GPIO block\n");
		return (ENOMEM);
	}
	mtx_init(&sc->mtx, "softwire", NULL, MTX_DEF);
	sc->mtxReady = 1;
	softwireRunInit(sc, board);
	sc->tq = taskqueue_create("softwire", M_WAITOK,
	    taskqueue_thread_enqueue, &sc->tq);
	taskqueue_start_threads(&sc->tq, 1, PRI_MIN_KERN, "softwire");
	sc->tqReady = 1;
	softwireSysctlAttach(sc);
	printf("softwire: %s, GPIO block at 0x%jx, I2C %s, %d CPUs\n",
	    sc->profile->name, (uintmax_t)sc->gpioPaddr, sc->pinsText,
	    mp_ncpus);
	return (0);
}

static int
softwireModevent(module_t mod, int type, void *arg)
{

	switch (type) {
	case MOD_LOAD:
		return (softwireLoad(&softwire));
	case MOD_UNLOAD:
		softwireTeardown(&softwire);
		return (0);
	case MOD_SHUTDOWN:
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t softwireMod = {
	"softwire",
	softwireModevent,
	NULL
};

DECLARE_MODULE(softwire, softwireMod, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(softwire, 1);
