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
	if (length < respWords * sizeof(uint32_t) ||
	    respWords * sizeof(uint32_t) > buf[3])
		return (EPROTO);
	if (respWords != 0)
		memcpy(resp, &buf[RPIFREQ_HDR_WORDS],
		    respWords * sizeof(uint32_t));
	return (0);
}
