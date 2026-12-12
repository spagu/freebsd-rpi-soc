/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * One-tag property messages.  See rpifreq_prop.h.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stdio.h>
#include <string.h>
#endif

#include "rpifreq_prop.h"

size_t
rpifreqPropBuild(uint32_t *buf, size_t capWords, uint32_t tag,
    const uint32_t *req, uint32_t reqWords, uint32_t valWords)
{
	size_t totalWords = RPIFREQ_HDR_WORDS + valWords + 1;

	if (buf == NULL || valWords > RPIFREQ_PROP_LIMIT_WORDS ||
	    reqWords > valWords || (reqWords != 0 && req == NULL) ||
	    totalWords > capWords)
		return (0);

	memset(buf, 0, totalWords * sizeof(uint32_t));
	buf[0] = totalWords * sizeof(uint32_t);
	buf[1] = RPIFREQ_CODE_REQUEST;
	buf[2] = tag;
	buf[3] = valWords * sizeof(uint32_t);
	buf[4] = reqWords * sizeof(uint32_t);
	if (reqWords != 0)
		memcpy(&buf[RPIFREQ_HDR_WORDS], req,
		    reqWords * sizeof(uint32_t));
	return (totalWords * sizeof(uint32_t));
}

int
rpifreqPropParse(const uint32_t *buf, size_t capWords, uint32_t tag,
    uint32_t *resp, uint32_t respWords)
{
	uint32_t length;

	if (buf == NULL || capWords < RPIFREQ_HDR_WORDS ||
	    buf[0] > capWords * sizeof(uint32_t) ||
	    buf[0] < (RPIFREQ_HDR_WORDS + 1) * sizeof(uint32_t) ||
	    buf[3] > buf[0] - (RPIFREQ_HDR_WORDS + 1) * sizeof(uint32_t))
		return (EINVAL);
	if (buf[1] != RPIFREQ_CODE_RESPONSE_OK)
		return (EIO);
	if (buf[2] != tag || (buf[4] & RPIFREQ_TAG_RESPONSE) == 0)
		return (EPROTO);
	length = buf[4] & ~RPIFREQ_TAG_RESPONSE;
	/* Whole words; cannot overflow, bit 31 is clear. */
	length = (length + sizeof(uint32_t) - 1) & ~(uint32_t)3;
	if (length < respWords * sizeof(uint32_t) ||
	    respWords * sizeof(uint32_t) > buf[3])
		return (EPROTO);
	if (respWords != 0)
		memcpy(resp, &buf[RPIFREQ_HDR_WORDS],
		    respWords * sizeof(uint32_t));
	return (0);
}

void
rpifreqPropFmtMac(const uint32_t val[2], char out[RPIFREQ_MAC_TEXT])
{
	uint8_t b[2 * sizeof(uint32_t)];

	memcpy(b, val, sizeof(b));
	snprintf(out, RPIFREQ_MAC_TEXT, "%02x:%02x:%02x:%02x:%02x:%02x",
	    b[0], b[1], b[2], b[3], b[4], b[5]);
}

void
rpifreqPropFmtSerial(const uint32_t val[2], char out[RPIFREQ_SERIAL_TEXT])
{

	snprintf(out, RPIFREQ_SERIAL_TEXT, "%08x%08x", val[1], val[0]);
}

void
rpifreqPropFmtOtp(const uint32_t rows[RPIFREQ_OTP_ROWS],
    char out[RPIFREQ_OTP_TEXT])
{
	size_t i;

	/* 9 characters a row: 8 digits and a space or the final NUL. */
	for (i = 0; i < RPIFREQ_OTP_ROWS; i++)
		snprintf(&out[i * 9], 10 - (i == RPIFREQ_OTP_ROWS - 1),
		    "%08x%s", rows[i], i == RPIFREQ_OTP_ROWS - 1 ? "" : " ");
}
