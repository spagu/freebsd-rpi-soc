/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The hw.rpiwdog sysctl tree.  Static nodes: the kernel removes them
 * when the module unloads.  They exist before the module's load handler
 * runs: the counters are aligned 32-bit words read with an atomic load;
 * the timer is read under the mutex (set up at link time), and reads 0
 * while the registers are not mapped.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/time.h>
#include <machine/atomic.h>
#include <sys/sysctl.h>

#include "rpiwdog_hw.h"
#include "rpiwdog_var.h"

static int
rpiwdogSysctlField(SYSCTL_HANDLER_ARGS)
{
	uint32_t value;

	value = atomic_load_32((volatile uint32_t *)arg1);
	return (sysctl_handle_int(oidp, &value, 0, req));
}

static int
rpiwdogSysctlTicksLeft(SYSCTL_HANDLER_ARGS)
{
	struct rpiwdogSoftc *sc = arg1;
	uint32_t value = 0;

	mtx_lock(&sc->mtx);
	if (sc->regs != NULL)
		value = rpiwdogHwTicksLeft(sc->regs);
	mtx_unlock(&sc->mtx);
	return (sysctl_handle_int(oidp, &value, 0, req));
}

/*
 * "<ticks> <ns>": the timer register and the uptime read back to back
 * inside one critical section, so the pair is one instant to within a
 * register read.  Fitting ticks against ns gives the countdown rate
 * (tools/wdograte).  "0 0" while the registers are not mapped.
 */
static int
rpiwdogSysctlSample(SYSCTL_HANDLER_ARGS)
{
	struct rpiwdogSoftc *sc = arg1;
	char text[48];
	uint32_t ticks = 0;
	sbintime_t now = 0;

	mtx_lock(&sc->mtx);
	if (sc->regs != NULL) {
		critical_enter();
		ticks = rpiwdogHwTicksLeft(sc->regs);
		now = sbinuptime();
		critical_exit();
	}
	mtx_unlock(&sc->mtx);
	snprintf(text, sizeof(text), "%u %ju", ticks,
	    (uintmax_t)sbttons(now));
	return (sysctl_handle_string(oidp, text, sizeof(text), req));
}

static SYSCTL_NODE(_hw, OID_AUTO, rpiwdog, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "Raspberry Pi 5 hardware watchdog");

/* hw.rpiwdog.timeout_ms: the armed timer in ms, 0 when off. */
SYSCTL_PROC(_hw_rpiwdog, OID_AUTO, timeout_ms,
    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, &rpiwdog.timeoutMs, 0,
    rpiwdogSysctlField, "IU", "Armed timeout in milliseconds, 0 when off");

/* hw.rpiwdog.armed_count: how many times the timer was armed. */
SYSCTL_PROC(_hw_rpiwdog, OID_AUTO, armed_count,
    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, &rpiwdog.armedCount, 0,
    rpiwdogSysctlField, "IU", "Number of times the watchdog was armed");

/* hw.rpiwdog.ticks_left: the timer register, 1/62500 s per tick. */
SYSCTL_PROC(_hw_rpiwdog, OID_AUTO, ticks_left,
    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, &rpiwdog, 0,
    rpiwdogSysctlTicksLeft, "IU",
    "Timer register, 20 bits at 62500 per s; 0 when the block is not mapped");

/* hw.rpiwdog.sample: "ticks ns", one instant; see rpiwdogSysctlSample(). */
SYSCTL_PROC(_hw_rpiwdog, OID_AUTO, sample,
    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, &rpiwdog, 0,
    rpiwdogSysctlSample, "A",
    "Timer register and uptime in ns, read together: \"ticks ns\"");
