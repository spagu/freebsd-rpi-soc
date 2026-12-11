/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * GPCLK register sequences.  See rpiclk_hw.h.
 */

#include "rpiclk_hw.h"

int
rpiclkHwRead(const struct rpiclkOps *ops, uint32_t unit,
    struct rpiclkCfg *cfg, bool *busy)
{
	uint32_t ctl;

	if (unit >= RPICLK_UNITS)
		return (EINVAL);
	ctl = ops->read(ops->ctx, rpiclkCtlOff(unit));
	rpiclkParse(ctl, ops->read(ops->ctx, rpiclkDivOff(unit)), cfg);
	if (busy != NULL)
		*busy = rpiclkBusy(ctl);
	return (0);
}

/* Wait until BUSY of `unit` equals `want`; ETIMEDOUT when it does not. */
static int
rpiclkHwWaitBusy(const struct rpiclkOps *ops, uint32_t unit, bool want)
{
	int i;

	for (i = 0; i < RPICLK_POLLS; i++) {
		if (rpiclkBusy(ops->read(ops->ctx, rpiclkCtlOff(unit))) ==
		    want)
			return (0);
		ops->delayUs(ops->ctx, RPICLK_POLL_US);
	}
	return (ETIMEDOUT);
}

int
rpiclkHwStop(const struct rpiclkOps *ops, uint32_t unit)
{
	struct rpiclkCfg cfg;
	bool busy;
	int error;

	error = rpiclkHwRead(ops, unit, &cfg, &busy);
	if (error != 0)
		return (error);
	if (cfg.enable || busy)
		ops->write(ops->ctx, rpiclkCtlOff(unit),
		    rpiclkCtlWord(&cfg, false));
	return (rpiclkHwWaitBusy(ops, unit, false));
}

int
rpiclkHwApply(const struct rpiclkOps *ops, uint32_t unit,
    const struct rpiclkCfg *cfg)
{
	int error;

	error = rpiclkHwStop(ops, unit);
	if (error != 0)
		return (error);
	ops->write(ops->ctx, rpiclkDivOff(unit), rpiclkDivWord(cfg));
	ops->write(ops->ctx, rpiclkCtlOff(unit), rpiclkCtlWord(cfg, false));
	if (!cfg->enable)
		return (0);
	ops->write(ops->ctx, rpiclkCtlOff(unit), rpiclkCtlWord(cfg, true));
	return (rpiclkHwWaitBusy(ops, unit, true));
}
