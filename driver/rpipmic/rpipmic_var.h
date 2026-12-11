/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* State of one rpipmic instance, shared by the kernel files (kernel only). */

#ifndef _RPIPMIC_VAR_H_
#define	_RPIPMIC_VAR_H_

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#include "rpipmic_conv.h"

/* The last reading of one register is reused for this long. */
#define	RPIPMIC_MIN_INTERVAL	SBT_1S

struct rpipmicSlot {
	bool		have;
	uint8_t		code;
	sbintime_t	last;
};

struct rpipmicSoftc {
	device_t		dev;
	uint32_t		addr;		/* as iicbus(4) takes it */
	struct sx		lock;		/* transfers and the slots */
	struct rpipmicSlot	slot[RPIPMIC_NREGS];
	struct sysctl_ctx_list	sysctlCtx;
	bool			sysctlUp;
};

/*
 * rpipmic_hw.c: the only place that talks to the device.  Reads one
 * register (RPIPMIC_REG_*) or reuses the reading less than
 * RPIPMIC_MIN_INTERVAL old; EINVAL for any other register, otherwise the
 * error of the transfer.  With `force` the bus is always asked.
 */
int	rpipmicRead(struct rpipmicSoftc *sc, uint8_t reg, bool force,
	    uint8_t *code);

/* rpipmic_sysctl.c: dev.rpipmic.N.*; Detach undoes Attach. */
int	rpipmicSysctlAttach(struct rpipmicSoftc *sc);
int	rpipmicSysctlDetach(struct rpipmicSoftc *sc);

#endif /* _RPIPMIC_VAR_H_ */
