/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* State of the module, shared by the kernel files of rpibscs. */

#ifndef _RPIBSCS_VAR_H_
#define	_RPIBSCS_VAR_H_

#include <sys/param.h>
#include <sys/conf.h>
#include <sys/callout.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/selinfo.h>
#include <sys/sysctl.h>

#include "rpisoc_board.h"
#include "rpibscs_hw.h"
#include "rpibscs_ring.h"

/* Bytes of each ring (RX: from the master, TX: for the master). */
#define	RPIBSCS_RING_SIZE	4096

#define	RPIBSCS_POLL_US_MIN	100
#define	RPIBSCS_POLL_US_MAX	100000
#define	RPIBSCS_POLL_US_DEFAULT	1000

struct rpibscsSoftc {
	struct mtx		mtx;		/* rings, registers, flags */
	struct callout		poll;		/* runs with mtx held */
	struct cdev		*cdev;
	struct selinfo		sel;
	volatile uint32_t	*regs;		/* BSC slave block */
	uint64_t		paddr;
	volatile uint32_t	*gpio;		/* GPIO block, read only */
	uint64_t		gpioPaddr;
	struct rpisocBscsProfile bscs;		/* copy of the board's */
	const char		*board;
	struct rpibscsSaved	saved;		/* CR and SLV before enable */
	struct rpibscsRing	rx;
	struct rpibscsRing	tx;
	uint8_t			rxBuf[RPIBSCS_RING_SIZE];
	uint8_t			txBuf[RPIBSCS_RING_SIZE];
	struct rpibscsStat	stat;
	int			address;	/* 7-bit, 0 until set */
	int			pollUs;
	int			enabled;	/* block running, guarded by mtx */
	int			isOpen;
	int			mtxReady;
	int			callReady;
	struct sysctl_ctx_list	sysctlCtx;
	int			sysctlReady;
};

extern struct rpibscsSoftc rpibscs;

/* rpibscs_fdt.c: physical address of a bus address, from "/soc" ranges. */
int	rpibscsFdtPhys(uint32_t busAddr, uint64_t *phys);

/* rpibscs_ctl.c: switch the block on and off, the address, the poll. */
int	rpibscsEnable(struct rpibscsSoftc *sc);
void	rpibscsDisable(struct rpibscsSoftc *sc);
int	rpibscsSetAddress(struct rpibscsSoftc *sc, int address);
int	rpibscsSetPollUs(struct rpibscsSoftc *sc, int us);

/* rpibscs_dev.c: /dev/rpibscs0. */
int	rpibscsDevCreate(struct rpibscsSoftc *sc);
void	rpibscsDevDestroy(struct rpibscsSoftc *sc);

/* hw.rpibscs.*; rpibscsSysctlDetach() undoes Attach. */
void	rpibscsSysctlAttach(struct rpibscsSoftc *sc);
void	rpibscsSysctlDetach(struct rpibscsSoftc *sc);

#endif /* _RPIBSCS_VAR_H_ */
