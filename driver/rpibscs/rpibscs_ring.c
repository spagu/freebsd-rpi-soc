/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Byte ring buffer; see rpibscs_ring.h. */

#include "rpibscs_ring.h"

void
rpibscsRingInit(struct rpibscsRing *r, uint8_t *buf, size_t size)
{

	r->buf = buf;
	r->size = size;
	r->head = 0;
	r->count = 0;
}

void
rpibscsRingClear(struct rpibscsRing *r)
{

	r->head = 0;
	r->count = 0;
}

size_t
rpibscsRingUsed(const struct rpibscsRing *r)
{

	return (r->count);
}

size_t
rpibscsRingFree(const struct rpibscsRing *r)
{

	return (r->size - r->count);
}

bool
rpibscsRingPut(struct rpibscsRing *r, uint8_t byte)
{

	if (r->count == r->size)
		return (false);
	r->buf[(r->head + r->count) % r->size] = byte;
	r->count++;
	return (true);
}

bool
rpibscsRingGet(struct rpibscsRing *r, uint8_t *byte)
{

	if (r->count == 0)
		return (false);
	*byte = r->buf[r->head];
	r->head = (r->head + 1) % r->size;
	r->count--;
	return (true);
}

size_t
rpibscsRingPutMany(struct rpibscsRing *r, const uint8_t *src, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (!rpibscsRingPut(r, src[i]))
			break;
	return (i);
}

size_t
rpibscsRingGetMany(struct rpibscsRing *r, uint8_t *dst, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (!rpibscsRingGet(r, &dst[i]))
			break;
	return (i);
}
