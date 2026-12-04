/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The hw.rpifreq sysctl tree.
 *
 *	hw.rpifreq.step_mhz	level spacing, loader tunable, read only
 *	hw.rpifreq.mailbox	own mailbox client, loader tunable, read only
 *	hw.rpifreq.route	"firmware" or "mailbox"; empty when not attached
 *
 * Static nodes: the kernel removes them when the module unloads.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/sysctl.h>

#include "rpifreq_var.h"

#define	RPIFREQ_ROUTE_NAME_LEN	16

uint32_t rpifreqStepMhz = RPIFREQ_STEP_DEFAULT;
static char rpifreqRouteName[RPIFREQ_ROUTE_NAME_LEN];

static SYSCTL_NODE(_hw, OID_AUTO, rpifreq, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "CPU frequency through the VideoCore firmware");

SYSCTL_UINT(_hw_rpifreq, OID_AUTO, step_mhz, CTLFLAG_RDTUN,
    &rpifreqStepMhz, 0, "Spacing of the frequency levels, MHz");

/* -1 until attach: the board profile decides; then 0 or 1 in use. */
int rpifreqMailboxAllowed = -1;
SYSCTL_INT(_hw_rpifreq, OID_AUTO, mailbox, CTLFLAG_RDTUN,
    &rpifreqMailboxAllowed, 0,
    "Own mailbox client when no firmware device is attached: "
    "-1 board default, 0 off, 1 on");

SYSCTL_STRING(_hw_rpifreq, OID_AUTO, route, CTLFLAG_RD, rpifreqRouteName,
    sizeof(rpifreqRouteName), "Firmware route in use: firmware or mailbox");

void
rpifreqSysctlSetRoute(const char *name)
{

	strlcpy(rpifreqRouteName, name, sizeof(rpifreqRouteName));
}
