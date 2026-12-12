/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The value buffer of the firmware's command-string tag (GET_GENCMD_RESULT)
 * and the answer of its `get_throttled` command.  Kernel-independent (host
 * tests in tests/test_vcgencmd.c); shared by the kernel (rpipower_throttled.c)
 * and tools/vcprop, which wraps the buffer in its own message header.
 *
 * [U] The tag number 0x00030080 and the 1024-byte value buffer are from
 * issue #6, whose author cites the vendor's userland source; the tag is in
 * neither the vendor's mailbox wiki page nor vcmailbox(7).  Layout, as
 * measured on the Pi 3 B with tools/vcprop [M]:
 *	request value buffer: word 0 zero, then the command text,
 *		NUL-terminated, rest zero; request length word = 4 + text
 *		length + 1 (a header field, set by the caller)
 *	reply value buffer: word 0 a u32 status (0 for success), then the
 *		NUL-terminated answer text
 * With the text at word 0 the Pi 3 B firmware answers "Command not
 * registered" [M].
 *
 * get_throttled answers "throttled=0x<hex>": bits 0 to 3 say what holds
 * now, bits 16 to 19 what happened since boot: under-voltage, ARM
 * frequency capped, throttled, soft temperature limit [R: Raspberry Pi
 * vcgencmd documentation].
 */

#ifndef _RPISOC_GENCMD_H_
#define	_RPISOC_GENCMD_H_

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPISOC_GENCMD_TAG		0x00030080u
#define	RPISOC_GENCMD_VAL_WORDS	256
#define	RPISOC_GENCMD_VAL_BYTES	(RPISOC_GENCMD_VAL_WORDS * 4)
/* The only command the kernel sends. */
#define	RPISOC_GENCMD_THROTTLED	"get_throttled"

#define	RPISOC_THROTTLED_FLAGS		4	/* flags per half */
#define	RPISOC_THROTTLED_NOW_SHIFT	0
#define	RPISOC_THROTTLED_SINCE_SHIFT	16	/* "since boot" half */

/*
 * The whole property message around the value buffer, as the firmware's
 * mailbox takes it [R: FreeBSD bcm2835_mbox_prop.h]: five header words
 * (total bytes, code, tag, value buffer bytes, request length), the value
 * buffer, one zero end tag.
 */
#define	RPISOC_GENCMD_HDR_WORDS		5
#define	RPISOC_GENCMD_MSG_WORDS \
	(RPISOC_GENCMD_HDR_WORDS + RPISOC_GENCMD_VAL_WORDS + 1)
#define	RPISOC_GENCMD_CODE_REQUEST	0x00000000u
#define	RPISOC_GENCMD_CODE_OK		0x80000000u

struct rpisocGencmdReply {
	uint32_t	status;		/* value word 0 */
	int		truncated;	/* no NUL within the value buffer */
	char		text[RPISOC_GENCMD_VAL_BYTES];	/* NUL-terminated */
};

/*
 * Fill val (valWords words) with the request for cmd.  Returns the request
 * length in bytes for the length word of the tag header (4 + text length +
 * 1), or 0 when val is NULL, valWords is below RPISOC_GENCMD_VAL_WORDS or
 * cmd does not fit with its NUL (val untouched).  Does not check what cmd
 * is: the callers allow-list it.
 */
size_t rpisocGencmdValBuild(uint32_t *val, size_t valWords, const char *cmd);

/*
 * Build the whole request message for cmd in buf (capWords words, at least
 * RPISOC_GENCMD_MSG_WORDS).  Returns the message size in bytes, or 0 when
 * cmd does not fit the value buffer or capWords is too small (buf
 * untouched).  Does not check what cmd is.
 */
size_t rpisocGencmdMsgBuild(uint32_t *buf, size_t capWords, const char *cmd);

/*
 * Decode the reply message in buf (capWords words) to *rp.
 *	0	rp filled (rp->truncated set when the text had no NUL)
 *	EINVAL	sizes in the reply do not fit the buffer, or the value
 *		buffer is shorter than the status word
 *	EIO	reply code is not success
 *	EPROTO	reply tag is not RPISOC_GENCMD_TAG
 * The response bit of the length word is not tested; a value buffer
 * length below the status word or above RPISOC_GENCMD_VAL_BYTES is refused.
 */
int rpisocGencmdMsgDecode(const uint32_t *buf, size_t capWords,
	    struct rpisocGencmdReply *rp);

/*
 * Decode a reply value buffer of valBytes bytes to *rp.  0, or EINVAL when
 * valBytes is below 4 or above RPISOC_GENCMD_VAL_BYTES.  rp->truncated is
 * set when the text had no NUL.
 */
int rpisocGencmdValDecode(const uint32_t *val, size_t valBytes,
	    struct rpisocGencmdReply *rp);

/*
 * Parse "throttled=0x<hex>" (trailing white space allowed) into *bits.
 * 0, or EINVAL: no prefix, no hex digits, more than 32 bits, or junk after.
 */
int rpisocThrottledParse(const char *text, uint32_t *bits);

/* The first character of text that is not white space (C locale). */
const char *rpisocSkipSpace(const char *text);

#endif /* _RPISOC_GENCMD_H_ */
