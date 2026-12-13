/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* State of the module, shared by rpirng.c and rpirng_sysctl.c. */

#ifndef _RPIRNG_VAR_H_
#define	_RPIRNG_VAR_H_

#include <sys/param.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include "rpirng_hw.h"

struct random_source;

struct rpirngSoftc {
	struct mtx		mtx;		/* spin: rs_read runs in an epoch */
	volatile uint32_t	*regs;		/* NULL until mapped */
	uint64_t		paddr;		/* what `regs` maps */
	const struct rpirngLayout *lay;		/* of `regs` */
	struct rpirngSaved	saved;		/* registers before load */
	const struct random_source *source;	/* what we registered, or NULL */
	struct rpirngStat	stat;
	int			mtxReady;
	int			started;	/* RBGEN set by us */
	struct sysctl_ctx_list	sysctlCtx;
	int			sysctlReady;
};

extern struct rpirngSoftc rpirng;

/*
 * hw.rpirng.mode, and with own registers bytes, resets and empty;
 * rpirngSysctlDetach() undoes Attach.
 */
void	rpirngSysctlAttach(struct rpirngSoftc *sc);
void	rpirngSysctlDetach(struct rpirngSoftc *sc);

#endif /* _RPIRNG_VAR_H_ */
