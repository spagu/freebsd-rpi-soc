/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Kernel side of the board profiles: which board this kernel runs on,
 * and the mapping of a block found by physical address.
 */

#ifndef _RPISOC_DETECT_H_
#define	_RPISOC_DETECT_H_

#include "rpisoc_board.h"

/*
 * The running board's profile: the SMBIOS product first (boards started
 * through ACPI), then the device tree root.  NULL on any other machine.
 */
const struct rpisocProfile *rpisocDetect(void);

/*
 * Map RPISOC_BLOCK_SIZE bytes of device memory holding `paddr`; the
 * pointer returned points at `paddr` itself, which need not be page
 * aligned.  NULL if the mapping fails.  Undo with rpisocUnmap().
 */
volatile uint32_t *rpisocMap(uint64_t paddr);
void		rpisocUnmap(volatile uint32_t *regs, uint64_t paddr);

#endif /* _RPISOC_DETECT_H_ */
