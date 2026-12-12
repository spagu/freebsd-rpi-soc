/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * What the firmware says about the board, through the own mailbox client,
 * as read-only strings:
 *
 *	dev.rpifreq.N.board.model	 8 hex digits
 *	dev.rpifreq.N.board.revision	 revision code, 8 hex digits
 *	dev.rpifreq.N.board.serial	 serial number, 16 hex digits
 *	dev.rpifreq.N.board.mac		 MAC address of the wired interface
 *	dev.rpifreq.N.board.customer_otp 8 rows of 8 hex digits, root only
 *
 * These are the tags tools/vcprop reads through /dev/vcio, which has no
 * mailbox device behind it on a Pi 5 booted through ACPI.  The answers do
 * not change, so each tag is sent once, at attach; only the read tag of the
 * customer OTP is used, and nothing is ever written.  A tag the firmware
 * does not answer gets no node.  [U] Not run on a Pi 5 yet.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/priv.h>
#include <sys/sysctl.h>

#include "rpifreq_var.h"

/* A one-word tag as 8 hex digits; out stays empty when it fails. */
static void
rpifreqIdentWord(struct rpifreqSoftc *sc, uint32_t tag, char *out,
    size_t outLen)
{
	uint32_t val[1] = { 0 };

	if (rpifreqFwCall(&sc->fw, tag, val, 0, 1, 1) == 0)
		snprintf(out, outLen, "%08x", val[0]);
}

static void
rpifreqIdentRead(struct rpifreqSoftc *sc)
{
	struct rpifreqIdent *id = &sc->ident;
	uint32_t val[RPIFREQ_PROP_LIMIT_WORDS];

	memset(id, 0, sizeof(*id));
	rpifreqIdentWord(sc, RPIFREQ_TAG_GET_BOARD_MODEL, id->model,
	    sizeof(id->model));
	rpifreqIdentWord(sc, RPIFREQ_TAG_GET_BOARD_REVISION, id->revision,
	    sizeof(id->revision));

	memset(val, 0, sizeof(val));
	if (rpifreqFwCall(&sc->fw, RPIFREQ_TAG_GET_BOARD_SERIAL, val, 0, 2,
	    2) == 0)
		rpifreqPropFmtSerial(val, id->serial);

	memset(val, 0, sizeof(val));
	if (rpifreqFwCall(&sc->fw, RPIFREQ_TAG_GET_BOARD_MAC, val, 0, 2,
	    2) == 0)
		rpifreqPropFmtMac(val, id->mac);

	/* Request: first row, rows; reply: the same two words, the rows. */
	memset(val, 0, sizeof(val));
	val[1] = RPIFREQ_OTP_ROWS;
	if (rpifreqFwCall(&sc->fw, RPIFREQ_TAG_GET_CUSTOMER_OTP, val, 2,
	    RPIFREQ_PROP_LIMIT_WORDS, RPIFREQ_PROP_LIMIT_WORDS) == 0)
		rpifreqPropFmtOtp(&val[2], id->otp);
}

/* The customer rows may hold a secret, so only root reads them. */
static int
rpifreqIdentOtpHandler(SYSCTL_HANDLER_ARGS)
{
	struct rpifreqIdent *id = arg1;
	int error;

	error = priv_check(req->td, PRIV_DRIVER);
	if (error != 0)
		return (error);
	return (sysctl_handle_string(oidp, id->otp, sizeof(id->otp), req));
}

static void
rpifreqIdentAddString(struct sysctl_ctx_list *ctx,
    struct sysctl_oid_list *list, const char *name, char *text,
    const char *descr)
{

	if (text[0] != '\0')
		SYSCTL_ADD_STRING(ctx, list, OID_AUTO, name, CTLFLAG_RD, text,
		    0, descr);
}

/* The strings live in the softc; the caller frees ctx before it goes. */
void
rpifreqIdentAttach(struct rpifreqSoftc *sc, struct sysctl_ctx_list *ctx,
    struct sysctl_oid_list *list)
{
	struct rpifreqIdent *id = &sc->ident;
	struct sysctl_oid *node;

	rpifreqIdentRead(sc);
	node = SYSCTL_ADD_NODE(ctx, list, OID_AUTO, "board",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "The board, from its firmware");
	if (node == NULL)
		return;
	list = SYSCTL_CHILDREN(node);
	rpifreqIdentAddString(ctx, list, "model", id->model, "Model, hex");
	rpifreqIdentAddString(ctx, list, "revision", id->revision,
	    "Revision code, hex");
	rpifreqIdentAddString(ctx, list, "serial", id->serial,
	    "Serial number, hex");
	rpifreqIdentAddString(ctx, list, "mac", id->mac,
	    "MAC address of the wired interface");
	if (id->otp[0] != '\0')
		SYSCTL_ADD_PROC(ctx, list, OID_AUTO, "customer_otp",
		    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, id, 0,
		    rpifreqIdentOtpHandler, "A",
		    "Customer OTP rows, hex, root only");
}
