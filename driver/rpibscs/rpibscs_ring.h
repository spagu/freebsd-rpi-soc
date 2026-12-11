/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * A byte ring buffer over caller-owned storage.  It does no locking and
 * allocates nothing; the caller serialises.
 */

#ifndef _RPIBSCS_RING_H_
#define	_RPIBSCS_RING_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

struct rpibscsRing {
	uint8_t	*buf;
	size_t	size;
	size_t	head;		/* next byte to take */
	size_t	count;
};

/* Empty ring over `size` bytes at `buf`. */
void	rpibscsRingInit(struct rpibscsRing *r, uint8_t *buf, size_t size);
void	rpibscsRingClear(struct rpibscsRing *r);
size_t	rpibscsRingUsed(const struct rpibscsRing *r);
size_t	rpibscsRingFree(const struct rpibscsRing *r);

/* One byte; false (nothing changed) when full or empty. */
bool	rpibscsRingPut(struct rpibscsRing *r, uint8_t byte);
bool	rpibscsRingGet(struct rpibscsRing *r, uint8_t *byte);

/* Up to `n` bytes; returns how many were moved. */
size_t	rpibscsRingPutMany(struct rpibscsRing *r, const uint8_t *src,
	    size_t n);
size_t	rpibscsRingGetMany(struct rpibscsRing *r, uint8_t *dst, size_t n);

#endif /* _RPIBSCS_RING_H_ */
