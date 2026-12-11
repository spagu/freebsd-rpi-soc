/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* State of the GIO bank owner and the gpio(4) methods of rpigio_pin.c. */

#ifndef _RPIGIO_VAR_H_
#define	_RPIGIO_VAR_H_

#include <sys/types.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>

#include "rpisoc_board.h"
#include "rpigio_rule.h"

struct rpigioSoftc {
	device_t	dev;
	device_t	busdev;		/* gpiobus child */
	struct resource	*res;		/* bank 0, held while attached */
	struct mtx	mtx;		/* spin: one store at a time, state */
	struct rpisocGioProfile gio;	/* copy of the board profile's bank */
	uint32_t	dir;		/* direction word read at attach */
	enum rpigioState state;		/* guarded by mtx */
	uint32_t	word1;		/* state text words, guarded by mtx */
	uint32_t	word2;
};

device_t rpigioGetBus(device_t dev);
int	rpigioPinMax(device_t dev, int *maxpin);
int	rpigioPinGetName(device_t dev, uint32_t pin, char *name);
int	rpigioPinGetCaps(device_t dev, uint32_t pin, uint32_t *caps);
int	rpigioPinGetFlags(device_t dev, uint32_t pin, uint32_t *flags);
int	rpigioPinSetFlags(device_t dev, uint32_t pin, uint32_t flags);
int	rpigioPinGet(device_t dev, uint32_t pin, uint32_t *value);
int	rpigioPinSet(device_t dev, uint32_t pin, uint32_t value);
int	rpigioPinToggle(device_t dev, uint32_t pin);

#endif /* _RPIGIO_VAR_H_ */
