/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The hw.softwire sysctl tree:
 *   mirror    rw string  write "SRC DST MS" to start (returns at once, the
 *                        copy runs in the background), "stop" to end it;
 *                        read: state=idle|running|done and, when done, the
 *                        counters of the last run
 *   i2c       rw string  write "ADDR [w HEXBYTES] [r N]" to run one
 *                        transfer (returns when it is over); read: the
 *                        result of the last one, key=value words
 *   half_us   rw int     half period of the I2C clock, 5 to 1000
 *   pins      ro string  "sda=N scl=N", the BSC slave's pins on this board
 *   board     ro string  board profile name
 * Created after everything they use exists and removed first.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include "softwire.h"

static int
softwireSysctlMirror(SYSCTL_HANDLER_ARGS)
{
	struct softwireSoftc *sc = arg1;
	struct softwireMirrorArgs a;
	char text[192];
	int error;

	softwireMirrorText(sc, text, sizeof(text));
	error = sysctl_handle_string(oidp, text, sizeof(text), req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	switch (softwireParseMirror(text, &a)) {
	case SOFTWIRE_CMD_START:
		return (softwireMirrorStart(sc, &a));
	case SOFTWIRE_CMD_STOP:
		softwireMirrorStop(sc);
		return (0);
	default:
		return (EINVAL);
	}
}

static int
softwireSysctlI2c(SYSCTL_HANDLER_ARGS)
{
	struct softwireSoftc *sc = arg1;
	char text[SOFTWIRE_TEXT_LEN];
	int error;

	mtx_lock(&sc->mtx);
	strlcpy(text, sc->i2cText, sizeof(text));
	mtx_unlock(&sc->mtx);
	error = sysctl_handle_string(oidp, text, sizeof(text), req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	return (softwireI2cExec(sc, text));
}

static int
softwireSysctlHalfUs(SYSCTL_HANDLER_ARGS)
{
	struct softwireSoftc *sc = arg1;
	int value, error;

	value = sc->halfUs;
	error = sysctl_handle_int(oidp, &value, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (value < SOFTWIRE_HALF_US_MIN || value > SOFTWIRE_HALF_US_MAX)
		return (EINVAL);
	sc->halfUs = value;
	return (0);
}

void
softwireSysctlAttach(struct softwireSoftc *sc)
{
	struct sysctl_oid_list *list;
	struct sysctl_oid *node;

	sysctl_ctx_init(&sc->sysctlCtx);
	sc->sysctlReady = 1;
	node = SYSCTL_ADD_NODE(&sc->sysctlCtx, SYSCTL_STATIC_CHILDREN(_hw),
	    OID_AUTO, "softwire", CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    "Software wires through the SoC's internal pulls (test only)");
	if (node == NULL)
		return;
	list = SYSCTL_CHILDREN(node);
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "mirror",
	    CTLTYPE_STRING | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    softwireSysctlMirror, "A",
	    "Write \"SRC DST MS\" to copy SRC's level to DST's pull for up "
	    "to 5000 ms, \"stop\" to end; reads the state and counters");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "i2c",
	    CTLTYPE_STRING | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    softwireSysctlI2c, "A",
	    "Write \"ADDR [w HEXBYTES] [r N]\" to run an I2C transfer; reads "
	    "the result of the last one");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "half_us",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    softwireSysctlHalfUs, "I",
	    "Half period of the I2C clock in microseconds, 5 to 1000");
	SYSCTL_ADD_STRING(&sc->sysctlCtx, list, OID_AUTO, "pins",
	    CTLFLAG_RD, sc->pinsText, 0, "The BSC slave pins of the board");
	SYSCTL_ADD_STRING(&sc->sysctlCtx, list, OID_AUTO, "board",
	    CTLFLAG_RD, __DECONST(char *, sc->profile->name), 0,
	    "Board profile");
}

void
softwireSysctlDetach(struct softwireSoftc *sc)
{

	if (!sc->sysctlReady)
		return;
	sysctl_ctx_free(&sc->sysctlCtx);
	sc->sysctlReady = 0;
}
