/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* State of one controller, shared by the files of rpiauxspi. */

#ifndef _RPIAUXSPI_VAR_H_
#define	_RPIAUXSPI_VAR_H_

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/rman.h>
#include <sys/sx.h>

#include "rpiauxspi_hw.h"

struct spi_command;	/* dev/spibus/spi.h has no include guard */

struct rpiauxspiSoftc {
	device_t		dev;
	struct resource		*mem;		/* the controller's window */
	struct resource		*enRes;		/* AUX_ENABLES, 4 bytes, shared */
	struct sx		lock;		/* one transfer at a time */
	struct rpiauxspiLoc	loc;
	uint32_t		clockId;	/* firmware clock, from the profile */
	uint32_t		sysHz;		/* last system clock rate known */
	uint32_t		cntl0;		/* CNTL0 as written, or NO_CNTL0 */
	uint32_t		csChecked;	/* bit n: CS n pin verified */
	bool			weSetEnable;	/* AUX_ENABLES bit set by us */
	bool			enabled;	/* we ran the enable step */
};

/* hw.rpiauxspi.coreHz: system clock rate in Hz; 0 asks the firmware. */
extern int rpiauxspiCoreHz;

/* spibus_transfer of the controller (rpiauxspi_xfer.c). */
int	rpiauxspiTransfer(device_t dev, device_t child,
	    struct spi_command *cmd);

/* Put the controller in reset state: FIFOs cleared, block disabled. */
void	rpiauxspiHwStop(struct rpiauxspiSoftc *sc);

/* The firmware's rate of clock `id` in Hz (rpiauxspi_fw.c). */
int	rpiauxspiFwClockHz(uint32_t id, uint32_t *hz);

/*
 * The system clock rate: hw.rpiauxspi.coreHz when set, else the firmware's
 * (when `mayAsk`; it sleeps), else the last one known.  EIO when none.
 */
int	rpiauxspiSysHz(struct rpiauxspiSoftc *sc, bool mayAsk, uint32_t *hz);

/*
 * 0 when the controller's pin `role` (and chip select `cs`) is on
 * function alt4 as the gpio driver reports it; otherwise an errno after a
 * message that says how to set it (rpiauxspi_pin.c).
 */
int	rpiauxspiPinCheck(device_t dev, uint32_t ctrl,
	    enum rpiauxspiPinRole role, uint32_t cs);

#endif /* _RPIAUXSPI_VAR_H_ */
