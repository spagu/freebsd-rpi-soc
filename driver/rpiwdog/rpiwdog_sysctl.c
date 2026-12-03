/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The hw.rpiwdog sysctl tree.  Static nodes: the kernel removes them
 * when the module unloads.  They exist before the module's load handler
 * runs, so the handlers take no mutex (it is not initialised yet);
 * the fields are aligned 32-bit words, read with an atomic load.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <machine/atomic.h>
#include <sys/sysctl.h>

#include "rpiwdog_var.h"

static int
rpiwdogSysctlField(SYSCTL_HANDLER_ARGS)
{
	uint32_t value;

	value = atomic_load_32((volatile uint32_t *)arg1);
	return (sysctl_handle_int(oidp, &value, 0, req));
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
