/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The hw.rpirng sysctl tree: the mode, and when the module reads the
 * block itself bytes delivered, restarts and empty reads.
 * Created after the source is registered and removed before it is
 * deregistered.  The counters are 64-bit and aligned, read without the
 * mutex.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include "rpirng_var.h"

void
rpirngSysctlAttach(struct rpirngSoftc *sc)
{
	static char modeOwn[] = "own", modeBcmrng[] = "bcmrng";
	struct sysctl_oid *node;

	sysctl_ctx_init(&sc->sysctlCtx);
	sc->sysctlReady = 1;
	node = SYSCTL_ADD_NODE(&sc->sysctlCtx, SYSCTL_STATIC_CHILDREN(_hw),
	    OID_AUTO, "rpirng", CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    "Raspberry Pi hardware random number generator");
	if (node == NULL)
		return;
	SYSCTL_ADD_STRING(&sc->sysctlCtx, SYSCTL_CHILDREN(node), OID_AUTO,
	    "mode", CTLFLAG_RD, sc->regs != NULL ? modeOwn : modeBcmrng, 0,
	    "Who reads the block: own (this module) or bcmrng (the kernel)");
	if (sc->regs == NULL)
		return;
	SYSCTL_ADD_U64(&sc->sysctlCtx, SYSCTL_CHILDREN(node), OID_AUTO,
	    "bytes", CTLFLAG_RD, &sc->stat.bytes, 0,
	    "Bytes delivered to random(4)");
	SYSCTL_ADD_U64(&sc->sysctlCtx, SYSCTL_CHILDREN(node), OID_AUTO,
	    "resets", CTLFLAG_RD, &sc->stat.resets, 0,
	    "Stops and restarts after a stall");
	SYSCTL_ADD_U64(&sc->sysctlCtx, SYSCTL_CHILDREN(node), OID_AUTO,
	    "empty", CTLFLAG_RD, &sc->stat.empty, 0,
	    "Reads that found no data");
}

void
rpirngSysctlDetach(struct rpirngSoftc *sc)
{

	if (!sc->sysctlReady)
		return;
	sysctl_ctx_free(&sc->sysctlCtx);
	sc->sysctlReady = 0;
}
