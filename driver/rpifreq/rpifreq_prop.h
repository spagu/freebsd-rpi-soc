/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * One-tag VideoCore property messages: building the request and
 * checking the response.  Kernel-independent (host tests).
 *
 * Layout of the message, in 32-bit words [R: bcm2835_mbox_prop.h and
 * bcm2835_firmware.h in the FreeBSD tree]:
 *	0	total size in bytes
 *	1	request/response code (0 request, 0x80000000 success)
 *	2	tag
 *	3	size of the value buffer in bytes
 *	4	request: length of the request values; response: bit 31 set
 *		and the length of the response values
 *	5..	value buffer, then one zero end tag
 */

#ifndef _RPIFREQ_PROP_H_
#define	_RPIFREQ_PROP_H_

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPIFREQ_TAG_GET_CLOCK_RATE	0x00030002u
#define	RPIFREQ_TAG_SET_CLOCK_RATE	0x00038002u
#define	RPIFREQ_TAG_GET_MAX_CLOCK_RATE	0x00030004u
#define	RPIFREQ_TAG_GET_MIN_CLOCK_RATE	0x00030007u

/*
 * Board identity [R: the vendor's "Mailbox property interface" page] and the
 * customer OTP read [R: the vendor's raspiotp(7)].
 */
#define	RPIFREQ_TAG_GET_BOARD_MODEL	0x00010001u
#define	RPIFREQ_TAG_GET_BOARD_REVISION	0x00010002u
#define	RPIFREQ_TAG_GET_BOARD_MAC	0x00010003u
#define	RPIFREQ_TAG_GET_BOARD_SERIAL	0x00010004u
#define	RPIFREQ_TAG_GET_CUSTOMER_OTP	0x00030021u
#define	RPIFREQ_OTP_ROWS		8

#define	RPIFREQ_CLOCK_ARM		3u

#define	RPIFREQ_CODE_REQUEST		0x00000000u
#define	RPIFREQ_CODE_RESPONSE_OK	0x80000000u
#define	RPIFREQ_TAG_RESPONSE		0x80000000u

#define	RPIFREQ_HDR_WORDS		5	/* words before the values */
/* The largest value buffer: the customer OTP rows and 2 words. */
#define	RPIFREQ_PROP_LIMIT_WORDS	(2 + RPIFREQ_OTP_ROWS)
#define	RPIFREQ_MSG_MAX_WORDS \
	(RPIFREQ_HDR_WORDS + RPIFREQ_PROP_LIMIT_WORDS + 1)

/*
 * Build a request for `tag` in buf (capWords words).  `req` holds
 * reqWords request values; the value buffer is valWords words long
 * (reqWords <= valWords <= RPIFREQ_PROP_LIMIT_WORDS), the rest zero.
 * Returns the message size in bytes (a multiple of 4), or 0 when the
 * arguments do not fit (the buffer is then untouched).
 */
size_t rpifreqPropBuild(uint32_t *buf, size_t capWords, uint32_t tag,
	    const uint32_t *req, uint32_t reqWords, uint32_t valWords);

/*
 * Check the response in buf (capWords words) to a request for `tag`
 * and copy respWords values to `resp`.  Returns 0, or an errno:
 *	EINVAL	buffer too small for the size it declares
 *	EIO	response code is not 0x80000000 (firmware refused it)
 *	EPROTO	tag differs, tag response bit 31 clear, or fewer than
 *		respWords values returned (a partly filled last word
 *		counts: the MAC address is 6 bytes)
 */
int rpifreqPropParse(const uint32_t *buf, size_t capWords, uint32_t tag,
	    uint32_t *resp, uint32_t respWords);

/* Room for the text of each reply below, with its NUL. */
#define	RPIFREQ_MAC_TEXT	18	/* aa:bb:cc:dd:ee:ff */
#define	RPIFREQ_SERIAL_TEXT	17	/* 16 hex digits */
#define	RPIFREQ_OTP_TEXT	(RPIFREQ_OTP_ROWS * 9)

/* The two value words of GET_BOARD_MAC: 6 bytes in network order. */
void rpifreqPropFmtMac(const uint32_t val[2], char out[RPIFREQ_MAC_TEXT]);
/* The two value words of GET_BOARD_SERIAL: a u64, low word first. */
void rpifreqPropFmtSerial(const uint32_t val[2],
	    char out[RPIFREQ_SERIAL_TEXT]);
/* The customer OTP rows, 8 hex digits each, separated by spaces. */
void rpifreqPropFmtOtp(const uint32_t rows[RPIFREQ_OTP_ROWS],
	    char out[RPIFREQ_OTP_TEXT]);

#endif /* _RPIFREQ_PROP_H_ */
