/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpifreq/rpifreq_prop.c. */

#include <stddef.h>
#include <stdint.h>

#include <string.h>

#include "check.h"
#include "rpifreq_prop.h"

#define	CAP	9		/* room for 3 value words */
#define	GUARD	0xa5a5a5a5u

/* A firmware reply to a GET_CLOCK_RATE for the ARM clock. */
static void
makeReply(uint32_t *m, uint32_t hz)
{

	m[0] = 8 * 4;
	m[1] = RPIFREQ_CODE_RESPONSE_OK;
	m[2] = RPIFREQ_TAG_GET_CLOCK_RATE;
	m[3] = 8;
	m[4] = RPIFREQ_TAG_RESPONSE | 8;
	m[5] = RPIFREQ_CLOCK_ARM;
	m[6] = hz;
	m[7] = 0;
}

static void
testBuild(void)
{
	uint32_t buf[CAP], req[3], i;
	size_t n;

	/* GET_CLOCK_RATE, ARM clock: one request word, two value words. */
	req[0] = RPIFREQ_CLOCK_ARM;
	n = rpifreqPropBuild(buf, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, req, 1, 2);
	CHECK(n == 32);
	CHECK(buf[0] == 32 && buf[1] == RPIFREQ_CODE_REQUEST);
	CHECK(buf[2] == 0x00030002u && buf[3] == 8 && buf[4] == 4);
	CHECK(buf[5] == 3 && buf[6] == 0 && buf[7] == 0);

	/* SET_CLOCK_RATE: clock, Hz, skip-turbo flag. */
	req[0] = RPIFREQ_CLOCK_ARM;
	req[1] = 1800000000u;
	req[2] = 0;
	n = rpifreqPropBuild(buf, CAP, RPIFREQ_TAG_SET_CLOCK_RATE, req, 3, 3);
	CHECK(n == 36);
	CHECK(buf[0] == 36 && buf[1] == 0);
	CHECK(buf[2] == 0x00038002u && buf[3] == 12 && buf[4] == 12);
	CHECK(buf[5] == 3 && buf[6] == 1800000000u && buf[7] == 0);
	CHECK(buf[8] == 0);

	/* No request values: zeroed value buffer, header only. */
	for (i = 0; i < CAP; i++)
		buf[i] = GUARD;
	n = rpifreqPropBuild(buf, CAP, RPIFREQ_TAG_GET_MAX_CLOCK_RATE,
	    NULL, 0, 1);
	CHECK(n == 28 && buf[4] == 0 && buf[5] == 0 && buf[6] == 0);
	CHECK(buf[7] == GUARD);

	/* Exactly fitting capacity. */
	n = rpifreqPropBuild(buf, 7, RPIFREQ_TAG_GET_MIN_CLOCK_RATE, NULL,
	    0, 1);
	CHECK(n == 28);

	/* The userland probe's customer OTP read: 10 value words, no more. */
	{
		uint32_t big[RPIFREQ_HDR_WORDS + RPIFREQ_PROP_LIMIT_WORDS + 2];

		n = rpifreqPropBuild(big, 16, 0x00030021u, req, 2,
		    RPIFREQ_PROP_LIMIT_WORDS);
		CHECK(n == 64 && big[0] == 64 && big[3] == 40 && big[4] == 8);
		CHECK(rpifreqPropBuild(big, 17, 1, req, 1,
		    RPIFREQ_PROP_LIMIT_WORDS + 1) == 0);
	}

	/* Rejections leave the buffer untouched. */
	for (i = 0; i < CAP; i++)
		buf[i] = GUARD;
	req[0] = RPIFREQ_CLOCK_ARM;
	CHECK(rpifreqPropBuild(NULL, CAP, 1, req, 1, 2) == 0);
	CHECK(rpifreqPropBuild(buf, CAP, 1, req, 1, 4) == 0);
	CHECK(rpifreqPropBuild(buf, CAP, 1, req, 3, 2) == 0);
	CHECK(rpifreqPropBuild(buf, CAP, 1, NULL, 1, 2) == 0);
	CHECK(rpifreqPropBuild(buf, 7, 1, req, 1, 2) == 0);
	for (i = 0; i < CAP; i++)
		CHECK(buf[i] == GUARD);
}

static void
testParse(void)
{
	uint32_t m[CAP], resp[2] = { 0, 0 };

	/* A good reply: both value words copied. */
	makeReply(m, 1500000000u);
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == 0);
	CHECK(resp[0] == 3 && resp[1] == 1500000000u);

	/* respWords 0: nothing copied. */
	resp[0] = GUARD;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    0) == 0);
	CHECK(resp[0] == GUARD);

	/* EINVAL: buffer unusable for the size it declares. */
	CHECK(rpifreqPropParse(NULL, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EINVAL);
	CHECK(rpifreqPropParse(m, 4, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EINVAL);
	makeReply(m, 1);
	m[0] = 33;			/* more than 8 words * 4 */
	CHECK(rpifreqPropParse(m, 8, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EINVAL);
	makeReply(m, 1);
	m[0] = 20;			/* no room for the end tag */
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EINVAL);
	makeReply(m, 1);
	m[3] = 12;			/* value buffer larger than message */
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EINVAL);

	/* EIO: firmware refused (code is not 0x80000000). */
	makeReply(m, 1);
	m[1] = 0x80000001u;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EIO);
	m[1] = RPIFREQ_CODE_REQUEST;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EIO);

	/* EPROTO: wrong tag, response bit clear, too few values. */
	makeReply(m, 1);
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_SET_CLOCK_RATE, resp,
	    2) == EPROTO);
	m[4] = 8;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EPROTO);
	m[4] = RPIFREQ_TAG_RESPONSE | 4;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EPROTO);
	/* Length claims 8 but the value buffer is only 4 bytes. */
	makeReply(m, 1);
	m[3] = 4;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == EPROTO);

	/* The MAC reply is 6 bytes: a part of a word counts as one. */
	makeReply(m, 1);
	m[4] = RPIFREQ_TAG_RESPONSE | 6;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == 0);
	/* The largest length does not wrap. */
	m[4] = 0xffffffffu;
	CHECK(rpifreqPropParse(m, CAP, RPIFREQ_TAG_GET_CLOCK_RATE, resp,
	    2) == 0);
}

static void
testFormat(void)
{
	const uint8_t macBytes[8] = { 0x02, 0x00, 0x5e, 0x10, 0xff, 0x0a, 0, 0 };
	const uint32_t serial[2] = { 0x1234abcdu, 0x10000000u };
	const uint32_t rows[RPIFREQ_OTP_ROWS] = { 1, 0, 0xffffffffu, 0, 0, 0, 0,
	    0xdeadbeefu };
	char mac[RPIFREQ_MAC_TEXT], text[RPIFREQ_SERIAL_TEXT];
	char otp[RPIFREQ_OTP_TEXT + 1];
	uint32_t val[2];

	memcpy(val, macBytes, sizeof(val));
	rpifreqPropFmtMac(val, mac);
	CHECK(strcmp(mac, "02:00:5e:10:ff:0a") == 0);
	rpifreqPropFmtSerial(serial, text);
	CHECK(strcmp(text, "100000001234abcd") == 0);
	otp[RPIFREQ_OTP_TEXT] = '#';
	rpifreqPropFmtOtp(rows, otp);
	CHECK(strcmp(otp, "00000001 00000000 ffffffff 00000000 00000000 "
	    "00000000 00000000 deadbeef") == 0);
	CHECK(otp[RPIFREQ_OTP_TEXT] == '#');
}

int
main(void)
{

	testBuild();
	testParse();
	testFormat();
	return (CHECK_DONE("test_freq_prop"));
}
