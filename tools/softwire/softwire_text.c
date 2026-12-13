/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Bounded text buffer; see softwire_text.h. */

#include "softwire_text.h"

void
softwireTextInit(struct softwireText *t, char *buf, size_t len)
{

	t->buf = buf;
	t->len = len;
	t->pos = 0;
	buf[0] = '\0';
}

static void
softwireTextChar(struct softwireText *t, char c)
{

	if (t->pos + 1 < t->len) {
		t->buf[t->pos++] = c;
		t->buf[t->pos] = '\0';
	}
}

void
softwireTextStr(struct softwireText *t, const char *s)
{

	for (; *s != '\0'; s++)
		softwireTextChar(t, *s);
}

void
softwireTextNum(struct softwireText *t, uint64_t v)
{
	char digits[20];
	unsigned int n = 0;

	do {
		digits[n++] = (char)('0' + v % 10);
		v /= 10;
	} while (v != 0);
	while (n > 0)
		softwireTextChar(t, digits[--n]);
}

void
softwireTextHex(struct softwireText *t, unsigned int byte)
{
	static const char hex[] = "0123456789abcdef";

	softwireTextChar(t, hex[(byte >> 4) & 15]);
	softwireTextChar(t, hex[byte & 15]);
}
