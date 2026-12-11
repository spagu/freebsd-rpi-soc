/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * dev.rpipmic.N: temperature (decikelvin, "IK"), tempRaw, an0 and an1
 * (the raw 8-bit codes).  All read-only; each read asks the PMIC unless
 * the same register was read less than a second ago.
 *
 * The handlers run only between rpipmicSysctlAttach() and
 * rpipmicSysctlDetach(); sysctl_ctx_free() waits for running ones, so the
 * softc is never used after it.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include "rpipmic_var.h"

/* arg2 is the register: the raw code, as an unsigned. */
static int
rpipmicSysctlRaw(SYSCTL_HANDLER_ARGS)
{
	struct rpipmicSoftc *sc = arg1;
	uint8_t code;
	u_int value;
	int error;

	error = rpipmicRead(sc, (uint8_t)arg2, false, &code);
	if (error != 0)
		return (error);
	value = code;
	return (sysctl_handle_int(oidp, &value, 0, req));
}

/* Decikelvin; EIO for a code that is not a plausible temperature. */
static int
rpipmicSysctlTemp(SYSCTL_HANDLER_ARGS)
{
	struct rpipmicSoftc *sc = arg1;
	uint8_t code;
	int32_t milliC;
	int deciKelvin, error;

	error = rpipmicRead(sc, RPIPMIC_REG_TEMP, false, &code);
	if (error != 0)
		return (error);
	if (rpipmicCodeToMilliC(code, &milliC) != RPIPMIC_OK)
		return (EIO);
	deciKelvin = rpipmicMilliCToDeciKelvin(milliC);
	return (sysctl_handle_int(oidp, &deciKelvin, 0, req));
}

int
rpipmicSysctlAttach(struct rpipmicSoftc *sc)
{
	struct sysctl_oid_list *list;
	struct sysctl_oid *tree;

	tree = device_get_sysctl_tree(sc->dev);
	if (tree == NULL)
		return (ENOMEM);
	list = SYSCTL_CHILDREN(tree);
	sysctl_ctx_init(&sc->sysctlCtx);
	sc->sysctlUp = true;

	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "temperature",
	    CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    rpipmicSysctlTemp, "IK", "PMIC temperature (decikelvin)");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "tempRaw",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, RPIPMIC_REG_TEMP,
	    rpipmicSysctlRaw, "IU", "Temperature code, register 0x1b");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "an0",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, RPIPMIC_REG_AN0,
	    rpipmicSysctlRaw, "IU", "AN0 ADC code, register 0x1c");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "an1",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, RPIPMIC_REG_AN1,
	    rpipmicSysctlRaw, "IU", "AN1 ADC code, register 0x1d");
	return (0);
}

int
rpipmicSysctlDetach(struct rpipmicSoftc *sc)
{
	int error;

	if (!sc->sysctlUp)
		return (0);
	error = sysctl_ctx_free(&sc->sysctlCtx);
	if (error != 0)
		return (error);
	sc->sysctlUp = false;
	return (0);
}
