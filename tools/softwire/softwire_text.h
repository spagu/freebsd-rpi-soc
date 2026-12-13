/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * A bounded text buffer for the result strings, with no library call so
 * the same code runs in the kernel and on the host.
 */

#ifndef _SOFTWIRE_TEXT_H_
#define	_SOFTWIRE_TEXT_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stddef.h>
#include <stdint.h>
#endif

struct softwireText {
	char	*buf;
	size_t	len;		/* size of buf */
	size_t	pos;		/* characters written, always < len */
};

/* Empty `t` over `buf` of `len` bytes (len > 0). */
void	softwireTextInit(struct softwireText *t, char *buf, size_t len);

/* Append a string, an unsigned decimal, two hex digits; cut at the end. */
void	softwireTextStr(struct softwireText *t, const char *s);
void	softwireTextNum(struct softwireText *t, uint64_t v);
void	softwireTextHex(struct softwireText *t, unsigned int byte);

#endif /* _SOFTWIRE_TEXT_H_ */
