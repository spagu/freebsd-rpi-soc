/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State shared by the kernel files of rpifreq.
 */

#ifndef _RPIFREQ_VAR_H_
#define	_RPIFREQ_VAR_H_

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/sx.h>

#include "rpifreq_levels.h"
#include "rpifreq_mbox_hw.h"
#include "rpisoc_board.h"

enum rpifreqRoute {
	RPIFREQ_ROUTE_NONE = 0,
	RPIFREQ_ROUTE_FIRMWARE,	/* the tree's bcm2835_firmware device */
	RPIFREQ_ROUTE_MAILBOX,	/* own polling client at profile mboxBase */
};

/* The own mailbox client: registers, message buffer, serialisation. */
struct rpifreqMbox {
	struct rpifreqMboxHw	hw;
	volatile uint32_t	*map;		/* NULL when not mapped */
	uint64_t		base;
	uint32_t		*buf;		/* contigmalloc, in the DMA window */
	uint32_t		busAddr;	/* buf as the firmware sees it */
	struct sx		lock;
	bool			lockInit;
};

/* A way to reach the firmware, chosen at attach. */
struct rpifreqFw {
	enum rpifreqRoute	route;
	device_t		fwDev;		/* route FIRMWARE only */
	struct rpifreqMbox	mbox;		/* route MAILBOX only */
};

struct rpifreqSoftc {
	device_t		dev;
	struct rpifreqFw	fw;
	uint32_t		minMhz;
	uint32_t		maxMhz;
	uint32_t		savedHz;	/* ARM clock at attach */
	uint32_t		levels[RPIFREQ_MAX_LEVELS];
	size_t			nLevels;
	bool			registered;	/* cpufreq_register done */
};

/* rpifreq_mbox.c: own mailbox client. */
int	rpifreqMboxOpen(struct rpifreqMbox *m, uint64_t base,
	    const struct rpisocDmaWindow *dma);
void	rpifreqMboxClose(struct rpifreqMbox *m);
int	rpifreqMboxProperty(struct rpifreqMbox *m, uint32_t tag, uint32_t *val,
	    uint32_t reqWords, uint32_t valWords, uint32_t respWords);

/* rpifreq_fw.c: route selection and one-tag calls. */
int	rpifreqFwOpen(struct rpifreqFw *fw, device_t dev, bool mboxOn,
	    uint64_t mboxBase, const struct rpisocDmaWindow *mboxDma);
void	rpifreqFwClose(struct rpifreqFw *fw);
const char *rpifreqFwRouteName(const struct rpifreqFw *fw);
int	rpifreqFwCall(struct rpifreqFw *fw, uint32_t tag, uint32_t *val,
	    uint32_t reqWords, uint32_t valWords, uint32_t respWords);
int	rpifreqFwClockRate(struct rpifreqFw *fw, uint32_t tag, uint32_t *hz);
int	rpifreqFwSetClockRate(struct rpifreqFw *fw, uint32_t hz,
	    uint32_t *gotHz);

/* rpifreq_sysctl.c: hw.rpifreq. */
extern uint32_t rpifreqStepMhz;		/* hw.rpifreq.step_mhz, tunable */
extern int rpifreqMailboxAllowed;	/* hw.rpifreq.mailbox, tunable;
					   -1: board profile decides */
void	rpifreqSysctlSetRoute(const char *name);

#endif /* _RPIFREQ_VAR_H_ */
