/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Parsing of the two command strings written to the hw.softwire sysctls.
 * No library call, so the same code runs in the kernel and on the host.
 */

#ifndef _SOFTWIRE_ARGS_H_
#define	_SOFTWIRE_ARGS_H_

#include "softwire_i2c.h"

enum softwireCmd {
	SOFTWIRE_CMD_BAD = 0,
	SOFTWIRE_CMD_START,
	SOFTWIRE_CMD_STOP
};

struct softwireMirrorArgs {
	unsigned int	src;		/* GPIO number */
	unsigned int	dst;
	unsigned int	ms;		/* 1 to SOFTWIRE_MIRROR_MS_MAX */
};

/*
 * "SRC DST MS" (decimal, one or more blanks between) starts a mirror,
 * "stop" ends it.  src and dst must differ and be below 64; whether a pin
 * may be touched is the board's rule, checked later.
 */
enum softwireCmd softwireParseMirror(const char *s,
	    struct softwireMirrorArgs *a);

/*
 * "ADDR [w HEXBYTES] [r N]": ADDR is the 7-bit address in hex (0x
 * allowed), HEXBYTES pairs of hex digits that may be separated by blanks
 * (no bytes: only the address is probed), N a decimal count.  At least one
 * of w and r, w first; with both the read follows a repeated start.
 * Fills the caller's part of `x`; returns 0, or -1 for text it refuses.
 */
int	softwireParseI2c(const char *s, struct softwireXfer *x);

#endif /* _SOFTWIRE_ARGS_H_ */
