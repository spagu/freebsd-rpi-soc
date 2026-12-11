/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * vcprop gencmd: a firmware command string through the mailbox tag
 * GET_GENCMD_RESULT, read-only commands only.  Host tests in
 * tests/test_vcgencmd.c; vcprop_msg.c dispatches `vcprop gencmd ...` here.
 *
 * [U] The tag number 0x00030080 and the 1024-byte value buffer are from
 * issue #6, whose author cites the vendor's userland source for them; the
 * tag is in neither the vendor's mailbox wiki page nor vcmailbox(7).
 * Layout used, to be settled on a board:
 *	request value buffer: the command text, NUL-terminated, rest zero;
 *		request length word = text length + 1
 *	reply value buffer: word 0 a u32 status (0 for success), then the
 *		NUL-terminated answer text
 *
 * The message is built here with its own one-tag builder: the 256-word
 * buffer is far beyond RPIFREQ_PROP_LIMIT_WORDS, which stays as the
 * kernel-shared limit.
 *
 * Allow-list, not deny-list: only these command forms are accepted, words
 * separated by one space; anything else is refused before the device is
 * opened.
 *	get_throttled
 *	measure_temp [pmic]
 *	pmic_read_adc [name]		name: [A-Za-z0-9_]+
 *	measure_volts [core|sdram_c|sdram_i|sdram_p]
 *	measure_clock name		name: [A-Za-z0-9_]+
 *	get_config int | get_config str
 *	version
 */

#ifndef _VCPROP_GENCMD_H_
#define	_VCPROP_GENCMD_H_

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "vcprop_msg.h"

#define	VCPROP_GENCMD_TAG		0x00030080u
#define	VCPROP_GENCMD_VAL_WORDS		256
#define	VCPROP_GENCMD_VAL_BYTES		(VCPROP_GENCMD_VAL_WORDS * 4)
#define	VCPROP_GENCMD_MSG_WORDS \
	(RPIFREQ_HDR_WORDS + VCPROP_GENCMD_VAL_WORDS + 1)
/* The longest command accepted, bytes; leaves room for the NUL and slack. */
#define	VCPROP_GENCMD_CMD_MAX		1000

struct vcpropGencmdReply {
	uint32_t	status;		/* value word 0 */
	int		truncated;	/* no NUL within the value buffer */
	char		text[VCPROP_GENCMD_VAL_BYTES];	/* NUL-terminated */
};

/*
 * Is cmd one of the allowed read-only forms?
 *	0	allowed
 *	EINVAL	not on the allow-list (also empty, bad characters)
 *	E2BIG	longer than VCPROP_GENCMD_CMD_MAX bytes
 */
int vcpropGencmdCheck(const char *cmd);

/*
 * Build the request for cmd in buf (capWords words): VCPROP_GENCMD_TAG,
 * 1024-byte value buffer.  Returns the message size in bytes, or 0 when
 * cmd does not fit the value buffer with its NUL or capWords is too small
 * (buf untouched).  Does not check the allow-list: call
 * vcpropGencmdCheck() first.
 */
size_t vcpropGencmdBuild(uint32_t *buf, size_t capWords, const char *cmd);

/*
 * Decode the reply in buf (capWords words) to *rp.
 *	0	rp filled (rp->truncated set when the text had no NUL)
 *	EINVAL	sizes in the reply do not fit the buffer, or the value
 *		buffer is shorter than the status word
 *	EIO	reply code is not success
 *	EPROTO	reply tag is not VCPROP_GENCMD_TAG
 * The kernel clears the response bit of the length word in the copy it
 * returns [R], so the bit is not tested; a nonzero length shorter than the
 * value buffer bounds the text.
 */
int vcpropGencmdDecode(const uint32_t *buf, size_t capWords,
	    struct vcpropGencmdReply *rp);

/*
 * `vcprop gencmd word ...` (argv after "gencmd"): the words joined by
 * single spaces are the command.  Prints the answer text, a "status=" line
 * and, for get_throttled, named flags.  Exit status: 0 a reply, 1 other
 * errors, 2 usage or command not allowed, 3 EIO from the device.
 */
int vcpropGencmdRun(int argc, char *const argv[], FILE *out, FILE *err,
	    vcpropXfer *xfer, void *ctx);

#endif /* _VCPROP_GENCMD_H_ */
