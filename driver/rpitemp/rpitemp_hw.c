/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Register read.  See rpitemp_hw.h. */

#include "rpitemp_hw.h"

uint32_t
rpitempHwRead(const volatile uint32_t *regs, uint32_t reg)
{

	return (regs[reg / sizeof(uint32_t)]);
}
