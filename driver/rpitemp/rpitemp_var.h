/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The state shared by the parts of the module (kernel only).  There is
 * one sensor per machine, so one instance.
 */

#ifndef _RPITEMP_VAR_H_
#define	_RPITEMP_VAR_H_

#include <sys/param.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include "rpisoc_board.h"
#include "rpitemp_conv.h"

/* Reads the register at byte offset `reg`; `ctx` belongs to the source. */
typedef uint32_t rpitempReadFn(void *ctx, uint32_t reg);

struct rpitempSoftc {
	volatile u_int		active;		/* claimed by rpitempStart() */
	struct mtx		mtx;		/* raw, invalid, the read */
	const struct rpisocProfile *profile;
	struct rpitempCoeff	coeff;
	enum rpitempCoeffSource	coeffSource;
	rpitempReadFn		*readReg;
	void			*readCtx;
	uint32_t		raw;		/* last raw register value */
	uint32_t		invalid;	/* readings refused */
	struct sysctl_ctx_list	sysctlCtx;	/* hw.rpitemp */
	struct sysctl_ctx_list	cpuCtx;		/* dev.cpu.0.temperature */
	int			sysctlUp;
	int			cpuUp;
};

extern struct rpitempSoftc rpitemp;

/*
 * Start reading: claim the instance, choose the coefficients, publish
 * the sysctls.  EBUSY if a sensor is already running, otherwise 0 or
 * the error of the sysctl tree.  The source must stay valid until
 * rpitempStop() succeeds.
 */
int	rpitempStart(const struct rpisocProfile *profile, rpitempReadFn *readFn,
	    void *readCtx);

/*
 * Mirror of rpitempStart(): remove the sysctls (waiting for running
 * handlers) and release the instance.  Safe when not started and after
 * a failed start.  A non-zero return (a sysctl is still in use) leaves
 * the instance running; call it again later.
 */
int	rpitempStop(void);

/*
 * One reading, in decikelvin.  Counts and refuses a bad reading with
 * EIO.  Reads the register; never writes it.
 */
int	rpitempQuery(int *deciKelvin);

/* hw.rpitemp and dev.cpu.0.temperature (rpitemp_sysctl.c). */
int	rpitempSysctlAttach(struct rpitempSoftc *sc);
int	rpitempSysctlDetach(struct rpitempSoftc *sc);
void	rpitempCpuAttach(struct rpitempSoftc *sc);

#endif /* _RPITEMP_VAR_H_ */
