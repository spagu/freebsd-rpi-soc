/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpigio: the gpio(4) methods.  Pins 28 (WL_ON) and 29 (BT_ON) are the
 * only ones with an output capability and PWR_GPIO (20) is an input;
 * every store is the checked read-modify-write described in rpigio.c.
 * The one direction write is BT_ON's bit, from input to output.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/gpio.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include "rpigio_rule.h"
#include "rpigio_var.h"

CTASSERT(RPIGIO_CAP_INPUT == GPIO_PIN_INPUT);
CTASSERT(RPIGIO_CAP_OUTPUT == GPIO_PIN_OUTPUT);
CTASSERT(RPIGIO_NAME_LEN == GPIOMAXNAME);

device_t
rpigioGetBus(device_t dev)
{
	struct rpigioSoftc *sc = device_get_softc(dev);

	return (sc->busdev);
}

int
rpigioPinMax(device_t dev, int *maxpin)
{

	*maxpin = RPIGIO_NPINS - 1;
	return (0);
}

int
rpigioPinGetName(device_t dev, uint32_t pin, char *name)
{

	if (pin >= RPIGIO_NPINS)
		return (EINVAL);
	rpigioPinName(pin, name, GPIOMAXNAME);
	return (0);
}

int
rpigioPinGetCaps(device_t dev, uint32_t pin, uint32_t *caps)
{

	if (pin >= RPIGIO_NPINS)
		return (EINVAL);
	*caps = rpigioPinCaps(pin);
	return (0);
}

/* The direction as last read; only BT_ON's bit is ever written (below). */
int
rpigioPinGetFlags(device_t dev, uint32_t pin, uint32_t *flags)
{
	struct rpigioSoftc *sc = device_get_softc(dev);
	uint32_t dir;

	if (pin >= RPIGIO_NPINS)
		return (EINVAL);
	mtx_lock_spin(&sc->mtx);
	dir = sc->dir;
	mtx_unlock_spin(&sc->mtx);
	if (rpigioPinCaps(pin) == 0)
		*flags = 0;
	else
		*flags = (dir & (1u << pin)) != 0 ? GPIO_PIN_INPUT :
		    GPIO_PIN_OUTPUT;
	return (0);
}

int
rpigioPinGet(device_t dev, uint32_t pin, uint32_t *value)
{
	struct rpigioSoftc *sc = device_get_softc(dev);
	uint32_t data;

	if (pin >= RPIGIO_NPINS)
		return (EINVAL);
	data = bus_read_4(sc->res, sc->gio.dataOff);
	*value = (data >> pin) & 1;
	return (0);
}

/*
 * Make `pin` (BT_ON) an output.  Caller holds sc->mtx and has seen the
 * state OK and the pin an input.  The data bit is first set to 0 so the
 * radio stays off when the pin starts driving; then the direction word is
 * read, written with only that bit cleared and read back, and the data
 * word is read back too.  True when the direction took with no other bit
 * moved and the pin reads 0.  `word1` and `word2` get the direction word
 * before and after.
 */
static bool
rpigioMakeOutput(struct rpigioSoftc *sc, uint32_t pin, uint32_t *word1,
    uint32_t *word2)
{
	uint32_t dirBefore, dirAfter, dataBefore, dataAfter;

	dirBefore = bus_read_4(sc->res, sc->gio.dirOff);
	*word1 = dirBefore;
	*word2 = dirBefore;
	if (!rpigioLayoutOk(dirBefore))
		return (false);
	dataBefore = bus_read_4(sc->res, sc->gio.dataOff);
	if ((dataBefore & (1u << pin)) != 0)
		bus_write_4(sc->res, sc->gio.dataOff,
		    rpigioWord(dataBefore, pin, false));
	bus_write_4(sc->res, sc->gio.dirOff, rpigioDirWord(dirBefore, pin));
	dirAfter = bus_read_4(sc->res, sc->gio.dirOff);
	dataAfter = bus_read_4(sc->res, sc->gio.dataOff);
	*word2 = dirAfter;
	sc->dir = dirAfter;
	return (rpigioDirOk(dirBefore, dirAfter, pin) &&
	    rpigioWriteOk(dataBefore, dataAfter, dirAfter, pin, false));
}

/*
 * One checked access under the spin mutex.  `kind` is a store of `pin`
 * (high or toggle) or only the switch to output.  In check mode, after a
 * layout mismatch and after one failed access nothing is written at all.
 * A store to BT_ON while it is still an input switches it to output first.
 */
enum rpigioKind { KIND_SET, KIND_TOGGLE, KIND_OUTPUT };

static int
rpigioDrive(struct rpigioSoftc *sc, uint32_t pin, enum rpigioKind kind,
    bool high)
{
	uint32_t before = 0, after = 0;
	bool ok = true, blocked, direction = false;

	mtx_lock_spin(&sc->mtx);
	blocked = sc->state != RPIGIO_STATE_OK;
	if (!blocked && (sc->dir & (1u << pin)) != 0) {
		direction = true;
		ok = rpigioMakeOutput(sc, pin, &before, &after);
		if (ok)
			sc->word2 = after;	/* the state text shows it */
	}
	if (!blocked && ok && kind != KIND_OUTPUT) {
		before = bus_read_4(sc->res, sc->gio.dataOff);
		if (kind == KIND_TOGGLE)
			high = (before & (1u << pin)) == 0;
		bus_write_4(sc->res, sc->gio.dataOff,
		    rpigioWord(before, pin, high));
		after = bus_read_4(sc->res, sc->gio.dataOff);
		ok = rpigioWriteOk(before, after, sc->dir, pin, high);
	}
	if (!blocked && !ok) {
		sc->state = RPIGIO_STATE_FAILED;
		sc->word1 = before;
		sc->word2 = after;
	}
	mtx_unlock_spin(&sc->mtx);
	if (blocked)
		return (EIO);
	if (!ok) {
		device_printf(sc->dev, "%s of pin %u did not take or moved "
		    "another bit: before 0x%08x after 0x%08x; no more "
		    "stores until reload\n", direction ? "direction switch" :
		    "store", pin, before, after);
		return (EIO);
	}
	return (0);
}

/*
 * Only BT_ON can change direction, and only to output: the first request
 * (here, or the first store while it is still an input) writes bit 29 of
 * the direction word.  Asking for the direction a pin has is a no-op.
 */
int
rpigioPinSetFlags(device_t dev, uint32_t pin, uint32_t flags)
{
	struct rpigioSoftc *sc = device_get_softc(dev);
	uint32_t cur;
	int error;

	if (pin >= RPIGIO_NPINS)
		return (EINVAL);
	error = rpigioSetFlags(pin, flags);
	if (error != 0)
		return (error);
	(void)rpigioPinGetFlags(dev, pin, &cur);
	if (flags == cur)
		return (0);
	if (flags == GPIO_PIN_INPUT)
		return (EINVAL);	/* an output is never put back */
	return (rpigioDrive(sc, pin, KIND_OUTPUT, false));
}

int
rpigioPinSet(device_t dev, uint32_t pin, uint32_t value)
{

	if (pin >= RPIGIO_NPINS ||
	    (rpigioPinCaps(pin) & RPIGIO_CAP_OUTPUT) == 0)
		return (EINVAL);
	return (rpigioDrive(device_get_softc(dev), pin, KIND_SET, value != 0));
}

int
rpigioPinToggle(device_t dev, uint32_t pin)
{

	if (pin >= RPIGIO_NPINS ||
	    (rpigioPinCaps(pin) & RPIGIO_CAP_OUTPUT) == 0)
		return (EINVAL);
	return (rpigioDrive(device_get_softc(dev), pin, KIND_TOGGLE, false));
}
