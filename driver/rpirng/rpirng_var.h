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

struct rpirngSoftc {
	struct mtx		mtx;		/* spin: rs_read runs in an epoch */
	volatile uint32_t	*regs;		/* NULL until mapped */
	uint64_t		paddr;		/* what `regs` maps */
	uint32_t		savedCtrl;	/* control register before load */
	struct rpirngStat	stat;
	int			mtxReady;
	int			started;	/* block initialised */
	int			registered;	/* known to random(4) */
	struct sysctl_ctx_list	sysctlCtx;
	int			sysctlReady;
};

extern struct rpirngSoftc rpirng;

/* hw.rpirng.{bytes,resets,empty}; rpirngSysctlDetach() undoes Attach. */
void	rpirngSysctlAttach(struct rpirngSoftc *sc);
void	rpirngSysctlDetach(struct rpirngSoftc *sc);

#endif /* _RPIRNG_VAR_H_ */
