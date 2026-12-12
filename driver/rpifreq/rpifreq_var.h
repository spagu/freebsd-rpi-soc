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
#include <sys/sysctl.h>

#include "rpifreq_levels.h"
#include "rpifreq_mbox_hw.h"
#include "rpifreq_prop.h"
#include "rpisoc_board.h"
#include "rpisoc_fwq.h"
#include "rpisoc_gencmd.h"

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

/*
 * The read-only firmware measurements of the own-mailbox route
 * (rpifreq_gencmd.c): get_throttled, the PMIC temperature and the rails
 * of pmic_read_adc, each present only when the firmware answered it at
 * attach.  The lock serialises the caches and the exchanges.
 */
struct rpifreqGencmd {
	struct sx		lock;
	bool			lockInit;
	struct rpisocFwqBus	bus;
	struct rpisocFwq	thrQuery, tempQuery, adcQuery;
	bool			thrOn, tempOn, adcOn;
	struct rpisocAdcRail	*rails;		/* adcQuery's layout, heap */
	struct rpisocFwqAdc	layout;
	struct sysctl_ctx_list	ctx;
	bool			ctxInit;
};

/*
 * What the firmware says about the board (rpifreq_ident.c), read once at
 * attach; an empty string is a tag it did not answer.
 */
struct rpifreqIdent {
	char	model[9];
	char	revision[9];
	char	serial[RPIFREQ_SERIAL_TEXT];
	char	mac[RPIFREQ_MAC_TEXT];
	char	otp[RPIFREQ_OTP_TEXT];
};

struct rpifreqSoftc {
	device_t		dev;
	struct rpifreqFw	fw;
	struct rpifreqGencmd	gc;
	struct rpifreqIdent	ident;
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
int	rpifreqMboxGencmd(struct rpifreqMbox *m, const char *cmd,
	    struct rpisocGencmdReply *rp);

/* rpifreq_fw.c: route selection and one-tag calls. */
int	rpifreqFwOpen(struct rpifreqFw *fw, device_t dev, bool mboxOn,
	    uint64_t mboxBase, const struct rpisocDmaWindow *mboxDma);
void	rpifreqFwClose(struct rpifreqFw *fw);
const char *rpifreqFwRouteName(const struct rpifreqFw *fw);
int	rpifreqFwCall(struct rpifreqFw *fw, uint32_t tag, uint32_t *val,
	    uint32_t reqWords, uint32_t valWords, uint32_t respWords);
/* One firmware command string; ENXIO unless the route is the own client. */
int	rpifreqFwGencmd(struct rpifreqFw *fw, const char *cmd,
	    struct rpisocGencmdReply *rp);
int	rpifreqFwClockRate(struct rpifreqFw *fw, uint32_t tag, uint32_t *hz);
int	rpifreqFwSetClockRate(struct rpifreqFw *fw, uint32_t hz,
	    uint32_t *gotHz);

/* rpifreq_gencmd.c: dev.rpifreq.N.throttled and .pmic, own client only. */
void	rpifreqGencmdAttach(struct rpifreqSoftc *sc);
int	rpifreqGencmdDetach(struct rpifreqSoftc *sc);

/* rpifreq_ident.c: dev.rpifreq.N.board under list, in ctx; own client only. */
void	rpifreqIdentAttach(struct rpifreqSoftc *sc,
	    struct sysctl_ctx_list *ctx, struct sysctl_oid_list *list);

/* rpifreq_sysctl.c: hw.rpifreq. */
extern uint32_t rpifreqStepMhz;		/* hw.rpifreq.step_mhz, tunable */
extern int rpifreqMailboxAllowed;	/* hw.rpifreq.mailbox, tunable;
					   -1: board profile decides */
void	rpifreqSysctlSetRoute(const char *name);

#endif /* _RPIFREQ_VAR_H_ */
