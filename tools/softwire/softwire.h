/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* State of the module, shared by the kernel files of softwire. */

#ifndef _SOFTWIRE_H_
#define	_SOFTWIRE_H_

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/taskqueue.h>

#include "rpisoc_board.h"
#include "softwire_args.h"
#include "softwire_i2c.h"
#include "softwire_mirror.h"
#include "softwire_pull.h"

/* Bus address of the GPIO block [R: BCM2835 ARM Peripherals]. */
#define	SOFTWIRE_GPIO_BUS	0x7e200000u

/* Half period of the I2C clock, microseconds. */
#define	SOFTWIRE_HALF_US_MIN	5
#define	SOFTWIRE_HALF_US_MAX	1000
#define	SOFTWIRE_HALF_US_DEFAULT	40

/* Longest result string: 64 write acks, 64 read bytes and the keys. */
#define	SOFTWIRE_TEXT_LEN	768

enum softwireState {
	SOFTWIRE_IDLE = 0,	/* no mirror has run */
	SOFTWIRE_ARMING,	/* task queued, destination not yet set */
	SOFTWIRE_RUNNING,
	SOFTWIRE_DONE		/* the last run's statistics are valid */
};

struct softwireSoftc {
	struct mtx		mtx;		/* state, busy, stopReq, results */
	struct taskqueue	*tq;		/* runs the mirror */
	struct task		task;
	volatile uint32_t	*gpio;		/* GPIO block */
	uint64_t		gpioPaddr;
	const struct rpisocProfile *profile;
	struct softwirePull	pull;
	unsigned int		sda;		/* the BSC slave's pins */
	unsigned int		scl;
	int			halfUs;		/* I2C half period */
	enum softwireState	state;
	int			busy;		/* an I2C transfer is running */
	int			stopReq;	/* end the mirror */
	struct softwireMirrorArgs margs;
	struct softwireMirrorStat stat;
	char			i2cText[SOFTWIRE_TEXT_LEN];	/* last result */
	char			pinsText[32];
	struct sysctl_ctx_list	sysctlCtx;
	int			mtxReady;
	int			tqReady;
	int			sysctlReady;
};

extern struct softwireSoftc softwire;

/* softwire_run.c: the mirror task and the I2C transfer. */
void	softwireRunInit(struct softwireSoftc *sc,
	    const struct softwireBoard *board);
int	softwireMirrorStart(struct softwireSoftc *sc,
	    const struct softwireMirrorArgs *a);
void	softwireMirrorStop(struct softwireSoftc *sc);
void	softwireMirrorText(struct softwireSoftc *sc, char *buf, size_t len);
int	softwireI2cExec(struct softwireSoftc *sc, const char *cmd);

/* softwire_sysctl.c: hw.softwire.*; Detach undoes Attach. */
void	softwireSysctlAttach(struct softwireSoftc *sc);
void	softwireSysctlDetach(struct softwireSoftc *sc);

/* rpibscs_fdt.c (shared source): physical address of a bus address. */
int	rpibscsFdtPhys(uint32_t busAddr, uint64_t *phys);

#endif /* _SOFTWIRE_H_ */
