/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * hw.rpitemp and dev.cpu.0.temperature.  Names and meanings: README.md.
 *
 * The handlers run only between rpitempSysctlAttach() and
 * rpitempSysctlDetach(); sysctl_ctx_free() waits for running ones, so
 * the register source is never used after it.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>

#include "rpitemp_var.h"

#define	RPITEMP_CPU_SYSCTL	"dev.cpu.0.temperature"

/* Decikelvin, format "IK".  EIO for a reading that is not valid. */
static int
rpitempSysctlTemp(SYSCTL_HANDLER_ARGS)
{
	int deciKelvin, error;

	error = rpitempQuery(&deciKelvin);
	if (error != 0)
		return (error);
	return (sysctl_handle_int(oidp, &deciKelvin, 0, req));
}

/* A counter or value kept under the mutex; arg2 selects it. */
static int
rpitempSysctlCount(SYSCTL_HANDLER_ARGS)
{
	struct rpitempSoftc *sc = &rpitemp;
	uint32_t value;

	mtx_lock(&sc->mtx);
	value = (arg2 == 0) ? sc->raw : sc->invalid;
	mtx_unlock(&sc->mtx);
	return (sysctl_handle_int(oidp, &value, 0, req));
}

int
rpitempSysctlAttach(struct rpitempSoftc *sc)
{
	struct sysctl_oid_list *list;
	struct sysctl_oid *node;

	sysctl_ctx_init(&sc->sysctlCtx);
	sc->sysctlUp = 1;
	node = SYSCTL_ADD_NODE(&sc->sysctlCtx, SYSCTL_STATIC_CHILDREN(_hw),
	    OID_AUTO, "rpitemp", CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    "Raspberry Pi SoC temperature sensor");
	if (node == NULL)
		return (ENOMEM);
	list = SYSCTL_CHILDREN(node);

	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "temperature",
	    CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 0,
	    rpitempSysctlTemp, "IK", "SoC temperature (decikelvin)");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "raw",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 0,
	    rpitempSysctlCount, "IU", "Last raw register value");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "invalid",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 1,
	    rpitempSysctlCount, "IU",
	    "Readings that were invalid or implausible");
	SYSCTL_ADD_STRING(&sc->sysctlCtx, list, OID_AUTO, "board", CTLFLAG_RD,
	    __DECONST(char *, sc->profile->name), 0, "Board the sensor is on");
	SYSCTL_ADD_INT(&sc->sysctlCtx, list, OID_AUTO, "slope", CTLFLAG_RD,
	    &sc->coeff.slope, 0, "Milli-degrees C per count");
	SYSCTL_ADD_INT(&sc->sysctlCtx, list, OID_AUTO, "offset", CTLFLAG_RD,
	    &sc->coeff.offset, 0, "Milli-degrees C at count 0");

	rpitempCpuAttach(sc);
	return (0);
}

/*
 * dev.cpu.0.temperature, only when nobody publishes it: on the boards
 * whose firmware driver does, that value stays.  A name lookup tells;
 * ENOENT means there is no such sysctl.
 */
void
rpitempCpuAttach(struct rpitempSoftc *sc)
{
	device_t cpu;
	struct sysctl_oid *tree;
	devclass_t dc;

	if (kernel_sysctlbyname(curthread, __DECONST(char *,
	    RPITEMP_CPU_SYSCTL), NULL, NULL, NULL, 0, NULL, 0) != ENOENT)
		return;
	dc = devclass_find("cpu");
	cpu = (dc == NULL) ? NULL : devclass_get_device(dc, 0);
	if (cpu == NULL)
		return;
	tree = device_get_sysctl_tree(cpu);
	if (tree == NULL)
		return;

	sysctl_ctx_init(&sc->cpuCtx);
	if (SYSCTL_ADD_PROC(&sc->cpuCtx, SYSCTL_CHILDREN(tree), OID_AUTO,
	    "temperature", CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 0,
	    rpitempSysctlTemp, "IK", "Current SoC temperature") == NULL) {
		(void)sysctl_ctx_free(&sc->cpuCtx);
		return;
	}
	sc->cpuUp = 1;
}

int
rpitempSysctlDetach(struct rpitempSoftc *sc)
{
	int error;

	if (sc->cpuUp != 0) {
		error = sysctl_ctx_free(&sc->cpuCtx);
		if (error != 0)
			return (error);
		sc->cpuUp = 0;
	}
	if (sc->sysctlUp != 0) {
		error = sysctl_ctx_free(&sc->sysctlCtx);
		if (error != 0)
			return (error);
		sc->sysctlUp = 0;
	}
	return (0);
}
