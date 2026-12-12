/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * vcprop: one read-only firmware property tag through /dev/vcio.  The
 * parts that do not need the device: the tag table, the arguments, the
 * reply check and its printed form, and the flow of one run.  Host tests
 * in tests/test_vcprop.c; tools/vcprop.c adds main() and the ioctl.
 *
 * The request is built by rpifreqPropBuild() (driver/rpifreq), the same
 * one-tag layout the modules send:
 *	0 size in bytes, 1 code, 2 tag, 3 value buffer bytes,
 *	4 request length (response: length, bit 31 cleared by the kernel),
 *	5.. value buffer, then a zero end tag.
 * The kernel's bcm2835_mbox_property() returns EIO and copies nothing
 * back when the reply code is not success or a tag lacks its response
 * bit, and it clears that bit in the copy it returns [R:
 * bcm2835_mbox.c, bcm2835_mbox_err(); bcm2835_vcio.c].
 *
 * Only tags that read are accepted: the table below.  A tag with side
 * effects cannot be sent, whatever its number.  One exception, the
 * `unknown` probe: VCPROP_UNKNOWN_TAG, a number outside every range the
 * vendor's "Mailbox property interface" page lists (tags 0x00000001 to
 * about 0x0006xxxx).  The firmware ignores a tag it does not know, so
 * the probe changes nothing and is not a SET.  It tells whether the
 * firmware sets the response bit for such a tag: if not, the device
 * returns EIO (exit 3); if so, the reply comes back (exit 0).  The
 * Zero 2 W answers EIO, the kernel logging "mbox response error"
 * [M].  Bit 15 is clear: in the vendor's numbering set tags carry
 * 0x8000.
 */

#ifndef _VCPROP_MSG_H_
#define	_VCPROP_MSG_H_

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "rpifreq_prop.h"

/* The probe tag: a tag number no firmware documents. */
#define	VCPROP_UNKNOWN_TAG	0x000f0001u

/*
 * Value buffer: {id, value} (2 words) for every tag but the customer OTP
 * read, whose buffer is {start, rows, rows words}: at most 10 words.
 */
#define	VCPROP_FIXED_WORDS	2
#define	VCPROP_OTP_ROWS		RPIFREQ_OTP_ROWS
#define	VCPROP_VAL_WORDS	(2 + VCPROP_OTP_ROWS)
#define	VCPROP_MSG_WORDS	(RPIFREQ_HDR_WORDS + VCPROP_VAL_WORDS + 1)

/*
 * Hardware tags, the vendor's "Mailbox property interface" page [R], and
 * the customer OTP read, the vendor's raspiotp(7) and "industrial use"
 * documentation [R].  The OTP write tag (0x00038021) is not in the table.
 */
#define	VCPROP_TAG_GET_BOARD_MODEL	RPIFREQ_TAG_GET_BOARD_MODEL
#define	VCPROP_TAG_GET_BOARD_REVISION	RPIFREQ_TAG_GET_BOARD_REVISION
#define	VCPROP_TAG_GET_BOARD_MAC	RPIFREQ_TAG_GET_BOARD_MAC
#define	VCPROP_TAG_GET_BOARD_SERIAL	RPIFREQ_TAG_GET_BOARD_SERIAL
#define	VCPROP_TAG_GET_CUSTOMER_OTP	RPIFREQ_TAG_GET_CUSTOMER_OTP

struct vcpropTag {
	const char	*name;
	uint32_t	tag;
	uint32_t	valWords;	/* value buffer words, 0: from the request */
};

struct vcpropRequest {
	uint32_t	tag;
	uint32_t	req[VCPROP_FIXED_WORDS];
	uint32_t	reqWords;
	uint32_t	valWords;	/* value buffer words to send */
};

struct vcpropReply {
	uint32_t	tag;
	uint32_t	code;
	uint32_t	valBytes;	/* value buffer size, word 3 */
	uint32_t	len;		/* word 4 as returned */
	uint32_t	val[VCPROP_VAL_WORDS];
	uint32_t	valWords;	/* words of val[] filled */
};

/* Sends buf (a built message) to the firmware; 0 or an errno. */
typedef int vcpropXfer(void *ctx, uint32_t *buf);

/* The table entry for a name or number, or NULL when not a read tag. */
const struct vcpropTag *vcpropTagFind(const char *arg);

/* The index-th table entry, or NULL past the end. */
const struct vcpropTag *vcpropTagAt(size_t index);

/*
 * argv[0] is the tag (name or number), argv[1..] request words.
 *	0	*rq filled
 *	ENOENT	tag not in the table
 *	EINVAL	a word is not a 32-bit number, or no tag
 *	E2BIG	more than VCPROP_FIXED_WORDS words
 * The customer OTP read takes exactly two words, start and rows, with
 * rows 1 to 8 and start + rows <= 8 (else EINVAL); its value buffer is
 * 2 + rows words.
 */
int vcpropParseArgs(int argc, char *const argv[], struct vcpropRequest *rq);

/*
 * Check the reply in buf (capWords words) and copy it to *rp.
 *	EINVAL	sizes in the reply do not fit the buffer
 */
int vcpropDecode(const uint32_t *buf, size_t capWords,
	    struct vcpropReply *rp);

/* One line, without newline: "tag=0x... code=0x... ... val=0x... ...". */
int vcpropFormat(const struct vcpropReply *rp, char *out, size_t outLen);

/*
 * For the board MAC and serial replies, the value in the form a label
 * or ifconfig shows ("mac=aa:bb:cc:dd:ee:ff", "serial=0000000012345678");
 * 0 and *out set, ENOENT for any other tag or a reply too short.
 */
int vcpropDescribe(const struct vcpropReply *rp, char *out, size_t outLen);

/*
 * The whole run for `vcprop [-l | unknown | gencmd command | tag [word
 * ...]]` (argv without the program name; gencmd: vcprop_gencmd.h).  Prints the reply to out, errors to err.
 * Returns the exit status: 0 done, 1 transfer or reply failed, 2 usage,
 * 3 `unknown` refused by the device with EIO.
 */
int vcpropRun(int argc, char *const argv[], FILE *out, FILE *err,
	    vcpropXfer *xfer, void *ctx);

#endif /* _VCPROP_MSG_H_ */
