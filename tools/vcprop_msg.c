/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * vcprop without the device.  See vcprop_msg.h.
 */

#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "rpipower_prop.h"
#include "vcprop_gencmd.h"
#include "vcprop_msg.h"

/*
 * Tags that only read.  Numbers from the tree's bcm2835_firmware.h and
 * bcm2835_mbox_prop.h, GET_TIMING from the vendor's "Mailbox property
 * interface" page via rpipower_prop.h, the board tags from the same page,
 * the customer OTP read from the vendor's raspiotp(7) [R].  Each answers
 * {id, value} or less (VCPROP_FIXED_WORDS), except the customer OTP read.
 */

#define	F	VCPROP_FIXED_WORDS
static const struct vcpropTag vcpropTags[] = {
	{ "get_firmware_revision",	0x00000001u, F },
	{ "get_power_state",		RPIPOWER_TAG_GET_POWER_STATE, F },
	{ "get_timing",			RPIPOWER_TAG_GET_TIMING, F },
	{ "get_clock_rate",		RPIFREQ_TAG_GET_CLOCK_RATE, F },
	{ "get_voltage",		0x00030003u, F },
	{ "get_max_clock_rate",		RPIFREQ_TAG_GET_MAX_CLOCK_RATE, F },
	{ "get_max_voltage",		0x00030005u, F },
	{ "get_temperature",		0x00030006u, F },
	{ "get_min_clock_rate",		RPIFREQ_TAG_GET_MIN_CLOCK_RATE, F },
	{ "get_min_voltage",		0x00030008u, F },
	{ "get_turbo",			0x00030009u, F },
	{ "get_max_temperature",	0x0003000au, F },
	{ "get_board_model",		VCPROP_TAG_GET_BOARD_MODEL, F },
	{ "get_board_revision",		VCPROP_TAG_GET_BOARD_REVISION, F },
	{ "get_board_mac",		VCPROP_TAG_GET_BOARD_MAC, F },
	{ "get_board_serial",		VCPROP_TAG_GET_BOARD_SERIAL, F },
	{ "get_customer_otp",		VCPROP_TAG_GET_CUSTOMER_OTP, 0 },
};

#undef	F

#define	VCPROP_NTAGS	(sizeof(vcpropTags) / sizeof(vcpropTags[0]))

/* A whole-string unsigned 32-bit number, decimal, hex or octal. */
static int
vcpropWord(const char *s, uint32_t *w)
{
	unsigned long long v;
	char *end;

	if (*s == '\0' || *s == '-' || *s == '+')
		return (EINVAL);
	errno = 0;
	v = strtoull(s, &end, 0);
	if (errno != 0 || *end != '\0' || v > UINT32_MAX)
		return (EINVAL);
	*w = (uint32_t)v;
	return (0);
}

const struct vcpropTag *
vcpropTagAt(size_t index)
{

	return (index < VCPROP_NTAGS ? &vcpropTags[index] : NULL);
}

const struct vcpropTag *
vcpropTagFind(const char *arg)
{
	uint32_t tag;
	size_t i;
	bool byNumber;

	byNumber = vcpropWord(arg, &tag) == 0;
	for (i = 0; i < VCPROP_NTAGS; i++) {
		if (byNumber ? vcpropTags[i].tag == tag :
		    strcmp(vcpropTags[i].name, arg) == 0)
			return (&vcpropTags[i]);
	}
	return (NULL);
}

int
vcpropParseArgs(int argc, char *const argv[], struct vcpropRequest *rq)
{
	const struct vcpropTag *t;
	int i;

	if (argc < 1)
		return (EINVAL);
	if ((t = vcpropTagFind(argv[0])) == NULL)
		return (ENOENT);
	if (argc - 1 > VCPROP_FIXED_WORDS)
		return (E2BIG);
	memset(rq, 0, sizeof(*rq));
	rq->tag = t->tag;
	for (i = 1; i < argc; i++)
		if (vcpropWord(argv[i], &rq->req[i - 1]) != 0)
			return (EINVAL);
	rq->reqWords = (uint32_t)(argc - 1);
	rq->valWords = t->valWords;
	if (t->valWords == 0) {
		/* Customer OTP read: {start, rows}, rows words come back. */
		if (rq->reqWords != 2 || rq->req[1] < 1 ||
		    rq->req[1] > VCPROP_OTP_ROWS ||
		    rq->req[0] > VCPROP_OTP_ROWS - rq->req[1])
			return (EINVAL);
		rq->valWords = 2 + rq->req[1];
	}
	return (0);
}

int
vcpropDecode(const uint32_t *buf, size_t capWords, struct vcpropReply *rp)
{
	const uint32_t minBytes = (RPIFREQ_HDR_WORDS + 1) * sizeof(uint32_t);
	uint32_t i;

	if (capWords < RPIFREQ_HDR_WORDS + 1 ||
	    buf[0] % sizeof(uint32_t) != 0 || buf[0] < minBytes ||
	    buf[0] > capWords * sizeof(uint32_t) || buf[3] > buf[0] - minBytes)
		return (EINVAL);
	memset(rp, 0, sizeof(*rp));
	rp->code = buf[1];
	rp->tag = buf[2];
	rp->valBytes = buf[3];
	rp->len = buf[4];
	rp->valWords = buf[3] / sizeof(uint32_t);
	if (rp->valWords > VCPROP_VAL_WORDS)
		rp->valWords = VCPROP_VAL_WORDS;
	for (i = 0; i < rp->valWords; i++)
		rp->val[i] = buf[RPIFREQ_HDR_WORDS + i];
	return (0);
}

int
vcpropFormat(const struct vcpropReply *rp, char *out, size_t outLen)
{
	size_t used;
	uint32_t i;

	/* A negative snprintf() result turns into a huge size_t: ENOSPC. */
	used = (size_t)snprintf(out, outLen,
	    "tag=0x%08x code=0x%08x size=%u len=0x%08x val=",
	    rp->tag, rp->code, rp->valBytes, rp->len);
	for (i = 0; i < rp->valWords && used < outLen; i++)
		used += (size_t)snprintf(out + used, outLen - used, "%s0x%08x",
		    i == 0 ? "" : " ", rp->val[i]);
	return (used < outLen ? 0 : ENOSPC);
}

int
vcpropDescribe(const struct vcpropReply *rp, char *out, size_t outLen)
{
	uint8_t b[VCPROP_FIXED_WORDS * sizeof(uint32_t)];

	if (rp->valWords < VCPROP_FIXED_WORDS)
		return (ENOENT);
	memcpy(b, rp->val, sizeof(b));
	if (rp->tag == VCPROP_TAG_GET_BOARD_MAC)
		snprintf(out, outLen, "mac=%02x:%02x:%02x:%02x:%02x:%02x",
		    b[0], b[1], b[2], b[3], b[4], b[5]);
	else if (rp->tag == VCPROP_TAG_GET_BOARD_SERIAL)
		/* A u64 in host order; the high word is 0 on every board. */
		snprintf(out, outLen, "serial=%08x%08x", rp->val[1],
		    rp->val[0]);
	else
		return (ENOENT);
	return (0);
}

static int
vcpropUsage(FILE *err)
{

	fprintf(err, "usage: vcprop -l\n"
	    "       vcprop tag [word ...]\n"
	    "       vcprop unknown\n"
	    "       vcprop gencmd command\n"
	    "tag: a name from -l or its number; at most %d words\n"
	    "get_customer_otp: start rows, rows 1 to %d, start + rows <= %d\n"
	    "unknown: send tag 0x%08x, which no firmware documents; exit 0 "
	    "when the reply\ncomes back (response bit set), 3 when the "
	    "device refuses it (EIO)\n"
	    "gencmd: a read-only firmware command through tag 0x%08x, "
	    "see vcprop gencmd\n",
	    VCPROP_FIXED_WORDS, VCPROP_OTP_ROWS, VCPROP_OTP_ROWS,
	    VCPROP_UNKNOWN_TAG, VCPROP_GENCMD_TAG);
	return (2);
}

int
vcpropRun(int argc, char *const argv[], FILE *out, FILE *err,
    vcpropXfer *xfer, void *ctx)
{
	uint32_t buf[VCPROP_MSG_WORDS];
	struct vcpropRequest rq;
	struct vcpropReply rp;
	const struct vcpropTag *t;
	char line[256];
	size_t i;
	int error;
	bool probe;

	if (argc == 1 && strcmp(argv[0], "-l") == 0) {
		for (i = 0; (t = vcpropTagAt(i)) != NULL; i++)
			fprintf(out, "%s 0x%08x\n", t->name, t->tag);
		fprintf(out, "unknown 0x%08x\n", VCPROP_UNKNOWN_TAG);
		fprintf(out, "gencmd 0x%08x\n", VCPROP_GENCMD_TAG);
		return (0);
	}
	if (argc < 1 || argv[0][0] == '-')
		return (vcpropUsage(err));
	if (strcmp(argv[0], "gencmd") == 0)
		return (vcpropGencmdRun(argc - 1, argv + 1, out, err, xfer,
		    ctx));
	probe = argc == 1 && strcmp(argv[0], "unknown") == 0;
	if (probe) {
		memset(&rq, 0, sizeof(rq));
		rq.tag = VCPROP_UNKNOWN_TAG;
		rq.valWords = VCPROP_FIXED_WORDS;
		error = 0;
	} else
		error = vcpropParseArgs(argc, argv, &rq);
	if (error != 0) {
		fprintf(err, "vcprop: %s\n", error == ENOENT ?
		    "not a read tag (see -l)" : "bad or too many words");
		return (vcpropUsage(err));
	}
	/* Cannot fail: reqWords <= valWords <= VCPROP_VAL_WORDS, buf fits. */
	(void)rpifreqPropBuild(buf, VCPROP_MSG_WORDS, rq.tag, rq.req,
	    rq.reqWords, rq.valWords);
	if ((error = xfer(ctx, buf)) != 0) {
		if (probe && error == EIO) {
			fprintf(err, "vcprop: unknown tag 0x%08x: EIO, the "
			    "firmware did not answer it (see dmesg)\n",
			    rq.tag);
			return (3);
		}
		fprintf(err, "vcprop: tag 0x%08x: %s\n", rq.tag,
		    strerror(error));
		return (1);
	}
	if (vcpropDecode(buf, VCPROP_MSG_WORDS, &rp) != 0) {
		fprintf(err, "vcprop: reply sizes do not fit the buffer\n");
		return (1);
	}
	/* Cannot fail: the longest line is under 180 bytes. */
	(void)vcpropFormat(&rp, line, sizeof(line));
	fprintf(out, "%s\n", line);
	if (vcpropDescribe(&rp, line, sizeof(line)) == 0)
		fprintf(out, "%s\n", line);
	if (rp.code != RPIFREQ_CODE_RESPONSE_OK || rp.tag != rq.tag) {
		fprintf(err, "vcprop: reply code or tag differs\n");
		return (1);
	}
	if (probe)
		fprintf(out, "vcprop: unknown tag 0x%08x: reply came back, "
		    "response bit set\n", rq.tag);
	return (0);
}
