/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The hw.rpibscs sysctl tree: enable, address, poll_us, the pin check
 * and register views, the counters.  Created after the device exists and
 * removed before it is destroyed.  The counters are 64-bit and aligned,
 * read without the mutex.  Reading `regs` and `pins` only reads
 * registers: CR, SLV, FR, RSR of the block and GPFSEL of the GPIO block.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sbuf.h>
#include <sys/sysctl.h>

#include "rpibscs_pin.h"
#include "rpibscs_reg.h"
#include "rpibscs_var.h"

static int
rpibscsSysctlEnable(SYSCTL_HANDLER_ARGS)
{
	struct rpibscsSoftc *sc = arg1;
	int value, error;

	value = sc->enabled;
	error = sysctl_handle_int(oidp, &value, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (value != 0)
		return (rpibscsEnable(sc));
	rpibscsDisable(sc);
	return (0);
}

static int
rpibscsSysctlAddress(SYSCTL_HANDLER_ARGS)
{
	struct rpibscsSoftc *sc = arg1;
	int value, error;

	value = sc->address;
	error = sysctl_handle_int(oidp, &value, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	return (rpibscsSetAddress(sc, value));
}

static int
rpibscsSysctlPollUs(SYSCTL_HANDLER_ARGS)
{
	struct rpibscsSoftc *sc = arg1;
	int value, error;

	value = sc->pollUs;
	error = sysctl_handle_int(oidp, &value, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	return (rpibscsSetPollUs(sc, value));
}

/* "gpio18=alt3 gpio19=alt3 ..." in profile order (SDA, SCL, MISO, CE_N). */
static int
rpibscsSysctlPins(SYSCTL_HANDLER_ARGS)
{
	struct rpibscsSoftc *sc = arg1;
	struct sbuf sb;
	int i, error;

	sbuf_new_for_sysctl(&sb, NULL, 128, req);
	for (i = 0; i < RPISOC_BSCS_NPINS; i++)
		sbuf_printf(&sb, "%sgpio%u=%s", i == 0 ? "" : " ",
		    sc->bscs.pin[i],
		    rpibscsFuncName(rpibscsPinFunc(sc->gpio, sc->bscs.pin[i])));
	error = sbuf_finish(&sb);
	sbuf_delete(&sb);
	return (error);
}

static int
rpibscsSysctlRegs(SYSCTL_HANDLER_ARGS)
{
	struct rpibscsSoftc *sc = arg1;
	struct sbuf sb;
	uint32_t cr, slv, fr, rsr;
	int error;

	mtx_lock(&sc->mtx);
	cr = sc->regs[RPIBSCS_CR];
	slv = sc->regs[RPIBSCS_SLV];
	fr = sc->regs[RPIBSCS_FR];
	rsr = sc->regs[RPIBSCS_RSR];
	mtx_unlock(&sc->mtx);
	sbuf_new_for_sysctl(&sb, NULL, 128, req);
	sbuf_printf(&sb, "cr=0x%08x slv=0x%08x fr=0x%08x rsr=0x%08x",
	    cr, slv, fr, rsr);
	error = sbuf_finish(&sb);
	sbuf_delete(&sb);
	return (error);
}

void
rpibscsSysctlAttach(struct rpibscsSoftc *sc)
{
	struct sysctl_oid_list *list;
	struct sysctl_oid *node;

	sysctl_ctx_init(&sc->sysctlCtx);
	sc->sysctlReady = 1;
	node = SYSCTL_ADD_NODE(&sc->sysctlCtx, SYSCTL_STATIC_CHILDREN(_hw),
	    OID_AUTO, "rpibscs", CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    "BSC/SPI slave as I2C peripheral");
	if (node == NULL)
		return;
	list = SYSCTL_CHILDREN(node);
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "enable",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    rpibscsSysctlEnable, "I",
	    "1 enables the block (pins and address checked), 0 disables it");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "address",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    rpibscsSysctlAddress, "I", "7-bit I2C slave address, 8 to 119");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "poll_us",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    rpibscsSysctlPollUs, "I", "Microseconds between polls of the FIFOs");
	SYSCTL_ADD_STRING(&sc->sysctlCtx, list, OID_AUTO, "board",
	    CTLFLAG_RD, __DECONST(char *, sc->board), 0, "Board profile");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "pins",
	    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    rpibscsSysctlPins, "A",
	    "Function of the block's GPIO pins (read only)");
	SYSCTL_ADD_PROC(&sc->sysctlCtx, list, OID_AUTO, "regs",
	    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    rpibscsSysctlRegs, "A", "CR, SLV, FR and RSR of the block");
	SYSCTL_ADD_U64(&sc->sysctlCtx, list, OID_AUTO, "rx_bytes",
	    CTLFLAG_RD, &sc->stat.rxBytes, 0, "Bytes received from the master");
	SYSCTL_ADD_U64(&sc->sysctlCtx, list, OID_AUTO, "tx_bytes",
	    CTLFLAG_RD, &sc->stat.txBytes, 0, "Bytes queued for the master");
	SYSCTL_ADD_U64(&sc->sysctlCtx, list, OID_AUTO, "overruns",
	    CTLFLAG_RD, &sc->stat.overruns, 0, "RX FIFO overruns (RSR.OE)");
	SYSCTL_ADD_U64(&sc->sysctlCtx, list, OID_AUTO, "underruns",
	    CTLFLAG_RD, &sc->stat.underruns,  0,
	    "TX FIFO underruns (RSR.UE): the master read with nothing queued");
	SYSCTL_ADD_U64(&sc->sysctlCtx, list, OID_AUTO, "rx_stalls",
	    CTLFLAG_RD, &sc->stat.rxStalls, 0,
	    "Polls that left bytes in the FIFO because the RX ring was full");
}

void
rpibscsSysctlDetach(struct rpibscsSoftc *sc)
{

	if (!sc->sysctlReady)
		return;
	sysctl_ctx_free(&sc->sysctlCtx);
	sc->sysctlReady = 0;
}
