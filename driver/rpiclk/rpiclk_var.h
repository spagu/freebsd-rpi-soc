/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State shared by the kernel files of rpiclk.
 */

#ifndef _RPICLK_VAR_H_
#define	_RPICLK_VAR_H_

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <dev/ofw/openfirm.h>

#include "rpiclk_calc.h"
#include "rpiclk_hw.h"

struct rpiclkSoftc;

/* One of GPCLK0-2. */
struct rpiclkUnitSc {
	struct rpiclkSoftc	*sc;
	uint32_t		unit;
	struct rpiclkCfg	found;		/* as at attach */
	bool			changed;	/* the module wrote the clock */
};

struct rpiclkSoftc {
	device_t		dev;
	const struct rpisocProfile *profile;
	struct sx		lock;		/* register access, memos */
	bool			lockInit;
	bool			detaching;	/* set under lock; handlers stop */
	volatile uint32_t	*regs;		/* CM_GP0CTL, mapped by address */
	uint64_t		paddr;		/* of regs */
	struct rpiclkOps	ops;
	struct rpiclkUnitSc	units[RPICLK_UNITS];
	struct sysctl_ctx_list	ctx;
	bool			ctxInit;
};

/* rpiclk_fdt.c: physical address of CM_GP0CTL from the cprman node. */
int	rpiclkFdtPhys(phandle_t node, uint64_t *paddr);

/* rpiclk_sysctl.c: hw.rpiclk and dev.rpiclk.N.gp<unit>. */
extern int rpiclkAllowControl;		/* hw.rpiclk.allow_control, tunable */
int	rpiclkSysctlAttach(struct rpiclkSoftc *sc);
int	rpiclkSysctlDetach(struct rpiclkSoftc *sc);

#endif /* _RPICLK_VAR_H_ */
