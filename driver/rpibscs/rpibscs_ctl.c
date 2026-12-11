/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Switching the block on and off, and the poll.  Why polled and not
 * interrupt driven: the tree attaches nothing to this block, so there is
 * no interrupt resource to ask for; the block's line is GPU interrupt 43
 * [R: BCM2835 ARM Peripherals], whose wiring on each board is not
 * established here [U].  A callout every pollUs microseconds (1 ms by
 * default) moves bytes between the FIFOs and the rings; it runs only
 * while the block is enabled.
 *
 * Enable: pins checked (read only), block not in use by someone else,
 * address set, then CR written.  Disable is the mirror: callout stopped,
 * CR and SLV written back as found, sleepers woken.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/time.h>
#include <sys/selinfo.h>

#include "rpibscs_pin.h"
#include "rpibscs_reg.h"
#include "rpibscs_var.h"

/* The poll; the callout holds sc->mtx. */
static void
rpibscsPoll(void *arg)
{
	struct rpibscsSoftc *sc = arg;
	size_t rxBefore, txBefore;

	mtx_assert(&sc->mtx, MA_OWNED);
	if (!sc->enabled)
		return;
	rxBefore = rpibscsRingUsed(&sc->rx);
	txBefore = rpibscsRingUsed(&sc->tx);
	rpibscsHwPoll(sc->regs, &sc->rx, &sc->tx, &sc->stat);
	if (rpibscsRingUsed(&sc->rx) != rxBefore)
		wakeup(&sc->rx);
	if (rpibscsRingUsed(&sc->tx) != txBefore)
		wakeup(&sc->tx);
	if (rpibscsRingUsed(&sc->rx) != rxBefore ||
	    rpibscsRingUsed(&sc->tx) != txBefore)
		selwakeup(&sc->sel);
	callout_reset_sbt(&sc->poll, sc->pollUs * SBT_1US, 0, rpibscsPoll,
	    sc, 0);
}

/* The two I2C pins must be in alt3; nothing is written to them. */
static int
rpibscsCheckPins(struct rpibscsSoftc *sc)
{
	unsigned int got;
	int bad;

	bad = rpibscsPinsCheck(sc->gpio, sc->bscs.pin, 2, RPIBSCS_FSEL_ALT3,
	    &got);
	if (bad < 0)
		return (0);
	printf("rpibscs: GPIO%u is %s, not alt3; the module does not change "
	    "pin functions, set it first (on a board with the pins used "
	    "elsewhere, e.g. by PCM, this is not possible)\n",
	    sc->bscs.pin[bad], rpibscsFuncName(got));
	return (ENXIO);
}

int
rpibscsEnable(struct rpibscsSoftc *sc)
{
	int error;

	if (sc->enabled)
		return (0);
	if (!rpibscsAddrValid(sc->address)) {
		printf("rpibscs: set hw.rpibscs.address (0x%02x to 0x%02x) "
		    "first\n", RPIBSCS_ADDR_MIN, RPIBSCS_ADDR_MAX);
		return (EINVAL);
	}
	error = rpibscsCheckPins(sc);
	if (error != 0)
		return (error);
	mtx_lock(&sc->mtx);
	if (sc->enabled) {
		mtx_unlock(&sc->mtx);
		return (0);
	}
	if (!rpibscsHwFree(sc->regs)) {
		mtx_unlock(&sc->mtx);
		printf("rpibscs: the block is already enabled by someone "
		    "else (CR.EN set); not touching it\n");
		return (EBUSY);
	}
	rpibscsHwSave(sc->regs, &sc->saved);
	rpibscsRingClear(&sc->rx);
	rpibscsRingClear(&sc->tx);
	rpibscsHwStart(sc->regs, sc->address);
	sc->enabled = 1;
	callout_reset_sbt(&sc->poll, sc->pollUs * SBT_1US, 0, rpibscsPoll,
	    sc, 0);
	mtx_unlock(&sc->mtx);
	return (0);
}

void
rpibscsDisable(struct rpibscsSoftc *sc)
{

	mtx_lock(&sc->mtx);
	if (!sc->enabled) {
		mtx_unlock(&sc->mtx);
		return;
	}
	sc->enabled = 0;
	callout_stop(&sc->poll);
	rpibscsHwStop(sc->regs, &sc->saved);
	wakeup(&sc->rx);
	wakeup(&sc->tx);
	selwakeup(&sc->sel);
	mtx_unlock(&sc->mtx);
}

int
rpibscsSetAddress(struct rpibscsSoftc *sc, int address)
{

	if (address < 0 || !rpibscsAddrValid(address))
		return (EINVAL);
	mtx_lock(&sc->mtx);
	sc->address = address;
	if (sc->enabled)
		rpibscsHwSetAddr(sc->regs, address);
	mtx_unlock(&sc->mtx);
	return (0);
}

int
rpibscsSetPollUs(struct rpibscsSoftc *sc, int us)
{

	if (us < RPIBSCS_POLL_US_MIN || us > RPIBSCS_POLL_US_MAX)
		return (EINVAL);
	mtx_lock(&sc->mtx);
	sc->pollUs = us;
	mtx_unlock(&sc->mtx);
	return (0);
}
