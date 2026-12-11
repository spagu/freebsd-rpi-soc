/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpigio: the gpio(4) methods.  Pins 28 (WL_ON) and 29 (BT_ON) are the
 * only ones with an output capability and PWR_GPIO (20) is an input;
 * every store is the checked read-modify-write described in rpigio.c.
 * The direction word is never written.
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

/* The direction read at attach, for pins with a capability; never written. */
int
rpigioPinGetFlags(device_t dev, uint32_t pin, uint32_t *flags)
{
	struct rpigioSoftc *sc = device_get_softc(dev);

	if (pin >= RPIGIO_NPINS)
		return (EINVAL);
	if (rpigioPinCaps(pin) == 0)
		*flags = 0;
	else
		*flags = (sc->dir & (1u << pin)) != 0 ? GPIO_PIN_INPUT :
		    GPIO_PIN_OUTPUT;
	return (0);
}

int
rpigioPinSetFlags(device_t dev, uint32_t pin, uint32_t flags)
{

	if (pin >= RPIGIO_NPINS)
		return (EINVAL);
	return (rpigioSetFlags(pin, flags));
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
 * The checked store of `pin`: read, store, read back, all under the spin
 * mutex.  In check mode, after a layout mismatch and after one failed
 * store nothing is written at all.
 */
static int
rpigioDrive(struct rpigioSoftc *sc, uint32_t pin, bool toggle, bool high)
{
	uint32_t before = 0, after = 0;
	bool ok = false, blocked;

	mtx_lock_spin(&sc->mtx);
	blocked = sc->state != RPIGIO_STATE_OK;
	if (!blocked) {
		before = bus_read_4(sc->res, sc->gio.dataOff);
		if (toggle)
			high = (before & (1u << pin)) == 0;
		bus_write_4(sc->res, sc->gio.dataOff,
		    rpigioWord(before, pin, high));
		after = bus_read_4(sc->res, sc->gio.dataOff);
		ok = rpigioWriteOk(before, after, sc->dir, pin, high);
		if (!ok) {
			sc->state = RPIGIO_STATE_FAILED;
			sc->word1 = before;
			sc->word2 = after;
		}
	}
	mtx_unlock_spin(&sc->mtx);
	if (blocked)
		return (EIO);
	if (!ok) {
		device_printf(sc->dev, "store of pin %u did not take or moved "
		    "another output: before 0x%08x after 0x%08x; no more "
		    "stores until reload\n", pin, before, after);
		return (EIO);
	}
	return (0);
}

int
rpigioPinSet(device_t dev, uint32_t pin, uint32_t value)
{

	if (pin >= RPIGIO_NPINS ||
	    (rpigioPinCaps(pin) & RPIGIO_CAP_OUTPUT) == 0)
		return (EINVAL);
	return (rpigioDrive(device_get_softc(dev), pin, false, value != 0));
}

int
rpigioPinToggle(device_t dev, uint32_t pin)
{

	if (pin >= RPIGIO_NPINS ||
	    (rpigioPinCaps(pin) & RPIGIO_CAP_OUTPUT) == 0)
		return (EINVAL);
	return (rpigioDrive(device_get_softc(dev), pin, true, false));
}
