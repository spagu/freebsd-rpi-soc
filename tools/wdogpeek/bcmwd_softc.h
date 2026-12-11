/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Layout of the tree's `struct bcmwd_softc`, copied from
 * sys/arm/broadcom/bcm2835/bcm2835_wdog.c of FreeBSD 15.1 [R], where it is
 * private to that file.  wdogpeek reads `bst`, `bsh` and `regs_offset`
 * through it, so it refuses to attach unless the driver's name is "bcmwd"
 * and its softc size equals sizeof() of this copy.  Re-check against the
 * file for every new kernel branch.
 */

#ifndef _BCMWD_SOFTC_H_
#define	_BCMWD_SOFTC_H_

#include <sys/param.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/bus.h>
#include <sys/rman.h>
#include <machine/bus.h>

struct bcmwd_softc {
	device_t		dev;
	struct resource *	res;
	bus_space_tag_t		bst;
	bus_space_handle_t	bsh;
	int			wdog_armed;
	int			wdog_period;
	char			wdog_passwd;
	struct mtx		mtx;
	int			regs_offset;
};

/* WDOG: the timer, at 0x08 from the driver's register base [R] same file. */
#define	BCMWD_WDOG_REG		0x08
#define	BCMWD_TICKS_MASK	0x000fffff

#endif /* _BCMWD_SOFTC_H_ */
