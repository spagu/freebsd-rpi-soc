/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State shared by the kernel files of rpipower.
 */

#ifndef _RPIPOWER_VAR_H_
#define	_RPIPOWER_VAR_H_

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include "rpipower_dom.h"

struct rpipowerSoftc;

/* One domain the firmware answers for. */
struct rpipowerDomSc {
	struct rpipowerSoftc	*sc;
	const struct rpipowerDom *dom;
	struct rpipowerDomMemo	memo;
	uint32_t		settleUs;	/* GET_TIMING, 0 if unknown */
};

/* get_throttled, cached so sysctl polling does not hammer the mailbox. */
struct rpipowerThrottled {
	sbintime_t		stamp;		/* of the cached answer */
	uint32_t		bits;
	int			error;		/* of the cached read */
	bool			valid;		/* an answer is cached */
};

struct rpipowerSoftc {
	device_t		dev;
	device_t		fwDev;		/* the tree's firmware device */
	const char		*board;		/* profile name, for sysctl */
	struct sx		lock;		/* firmware calls, memos */
	bool			lockInit;
	bool			detaching;	/* set under lock; handlers stop */
	struct rpipowerThrottled thr;		/* under lock */
	struct rpipowerDomSc	doms[RPIPOWER_DOM_MAX];
	size_t			nDoms;
	struct sysctl_ctx_list	ctx;
	bool			ctxInit;
};

/* rpipower_fw.c: the three tags, through bcm2835_firmware_property(). */
device_t rpipowerFwFind(void);
int	rpipowerFwGetState(device_t fw, uint32_t id, bool *on);
int	rpipowerFwGetTiming(device_t fw, uint32_t id, uint32_t *us);
/* Sets, waits for stable power, and reads back; EIO if it did not take. */
int	rpipowerFwSetState(device_t fw, uint32_t id, bool on);

/* rpipower_throttled.c: dev.rpipower.N.throttled, in the module's ctx. */
void	rpipowerThrottledAttach(struct rpipowerSoftc *sc,
	    struct sysctl_oid_list *list);

/* rpipower_sysctl.c: hw.rpipower and dev.rpipower.N.domain.<name>. */
extern int rpipowerAllowControl;	/* hw.rpipower.allow_control, tunable */
int	rpipowerSysctlAttach(struct rpipowerSoftc *sc);
int	rpipowerSysctlDetach(struct rpipowerSoftc *sc);

#endif /* _RPIPOWER_VAR_H_ */
