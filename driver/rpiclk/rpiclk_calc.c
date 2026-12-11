/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * GPCLK register words, divider maths and rules.  See rpiclk_calc.h.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <string.h>
#endif

#include "rpiclk_calc.h"

uint32_t
rpiclkCtlOff(uint32_t unit)
{

	if (unit >= RPICLK_UNITS)
		return (0);
	return (RPICLK_CTL_BASE + unit * RPICLK_UNIT_STRIDE);
}

uint32_t
rpiclkDivOff(uint32_t unit)
{

	if (unit >= RPICLK_UNITS)
		return (0);
	return (RPICLK_CTL_BASE + unit * RPICLK_UNIT_STRIDE + 4);
}

uint32_t
rpiclkCtlWord(const struct rpiclkCfg *cfg, bool withEnab)
{
	uint32_t word = RPICLK_PASSWD | (cfg->src & RPICLK_CTL_SRC_MASK) |
	    ((cfg->mash & RPICLK_MASH_MAX) << RPICLK_CTL_MASH_SHIFT);

	if (cfg->flip)
		word |= RPICLK_CTL_FLIP;
	if (withEnab)
		word |= RPICLK_CTL_ENAB;
	return (word);
}

uint32_t
rpiclkDivWord(const struct rpiclkCfg *cfg)
{

	return (RPICLK_PASSWD | ((cfg->divi & RPICLK_DIVI_MAX) <<
	    RPICLK_DIVI_SHIFT) | (cfg->divf & 0xfffu));
}

void
rpiclkParse(uint32_t ctl, uint32_t div, struct rpiclkCfg *cfg)
{

	cfg->src = ctl & RPICLK_CTL_SRC_MASK;
	cfg->mash = (ctl >> RPICLK_CTL_MASH_SHIFT) & RPICLK_MASH_MAX;
	cfg->flip = (ctl & RPICLK_CTL_FLIP) != 0;
	cfg->enable = (ctl & RPICLK_CTL_ENAB) != 0;
	cfg->divi = (div >> RPICLK_DIVI_SHIFT) & RPICLK_DIVI_MAX;
	cfg->divf = div & 0xfffu;
}

bool
rpiclkBusy(uint32_t ctl)
{

	return ((ctl & RPICLK_CTL_BUSY) != 0);
}

static const char *const rpiclkSrcNames[] = {
	"gnd", "osc", "testdebug0", "testdebug1", "plla", "pllc", "plld",
	"hdmi", "gnd", "gnd", "gnd", "gnd", "gnd", "gnd", "gnd", "gnd",
};

const char *
rpiclkSrcName(uint32_t src)
{

	if (src >= sizeof(rpiclkSrcNames) / sizeof(rpiclkSrcNames[0]))
		return ("unknown");
	return (rpiclkSrcNames[src]);
}

int
rpiclkSrcParse(const char *name, uint32_t *src)
{

	if (strcmp(name, "osc") == 0)
		*src = RPICLK_SRC_OSC;
	else if (strcmp(name, "plld") == 0)
		*src = RPICLK_SRC_PLLD;
	else
		return (EINVAL);
	return (0);
}

uint32_t
rpiclkSrcHz(const struct rpisocGpclkProfile *p, uint32_t src)
{

	if (src == RPICLK_SRC_OSC)
		return (p->oscHz);
	if (src == RPICLK_SRC_PLLD)
		return (p->plldHz);
	return (0);
}

/* Table "Effect of MASH Filter on Frequency": min DIVI and DIVI drop. */
static const uint32_t rpiclkMinDiviTab[] = { 1, 2, 3, 5 };
static const uint32_t rpiclkDropTab[] = { 0, 0, 1, 3 };

uint32_t
rpiclkMinDivi(uint32_t mash)
{

	return (mash > RPICLK_MASH_MAX ? 0 : rpiclkMinDiviTab[mash]);
}

uint32_t
rpiclkAvgHz(uint32_t srcHz, const struct rpiclkCfg *cfg)
{
	uint64_t divFrac;

	if (cfg->divi == 0)
		return (0);
	if (cfg->mash == 0)
		return (srcHz / cfg->divi);
	divFrac = ((uint64_t)cfg->divi << RPICLK_DIVF_SHIFT) + cfg->divf;
	return ((uint32_t)(((uint64_t)srcHz << RPICLK_DIVF_SHIFT) / divFrac));
}

uint32_t
rpiclkMaxHz(uint32_t srcHz, const struct rpiclkCfg *cfg)
{
	uint32_t drop;

	drop = cfg->mash > RPICLK_MASH_MAX ? 0 : rpiclkDropTab[cfg->mash];
	if (cfg->divi <= drop)
		return (0);
	return (srcHz / (cfg->divi - drop));
}

int
rpiclkCheck(uint32_t srcHz, const struct rpiclkCfg *cfg)
{

	if (srcHz == 0 || cfg->mash > RPICLK_MASH_MAX)
		return (EINVAL);
	if (cfg->divi > RPICLK_DIVI_MAX)
		return (ERANGE);
	if (cfg->divf > RPICLK_DIVF_MAX || cfg->divi < rpiclkMinDivi(cfg->mash))
		return (EINVAL);
	if (cfg->mash != 0 && rpiclkMaxHz(srcHz, cfg) > RPICLK_MASH_MAX_HZ)
		return (ERANGE);
	return (0);
}

int
rpiclkCheckChange(uint32_t srcHz, const struct rpiclkCfg *cfg)
{

	if (cfg->enable)
		return (rpiclkCheck(srcHz, cfg));
	if (srcHz == 0 || cfg->mash > RPICLK_MASH_MAX)
		return (EINVAL);
	return (0);
}

int
rpiclkCalc(uint32_t srcHz, uint32_t targetHz, struct rpiclkCfg *cfg)
{
	uint64_t divFrac;

	if (srcHz == 0 || targetHz == 0 || cfg->mash > RPICLK_MASH_MAX)
		return (EINVAL);
	if (cfg->mash == 0) {
		cfg->divi = (uint32_t)(((uint64_t)srcHz + targetHz / 2) /
		    targetHz);
		cfg->divf = 0;
	} else {
		divFrac = (((uint64_t)srcHz << RPICLK_DIVF_SHIFT) +
		    targetHz / 2) / targetHz;
		cfg->divi = (uint32_t)(divFrac >> RPICLK_DIVF_SHIFT);
		cfg->divf = (uint32_t)(divFrac & RPICLK_DIVF_MAX);
	}
	return (rpiclkCheck(srcHz, cfg));
}

int
rpiclkCheckControl(int allowControl, const struct rpiclkCfg *found)
{

	if (allowControl == 0)
		return (EPERM);
	return (found->enable ? EBUSY : 0);
}

bool
rpiclkNeedsRestore(bool changed, const struct rpiclkCfg *found,
    const struct rpiclkCfg *now)
{

	if (!changed)
		return (false);
	return (found->src != now->src || found->mash != now->mash ||
	    found->divi != now->divi || found->divf != now->divf ||
	    found->flip != now->flip || found->enable != now->enable);
}

bool
rpiclkTranslate(uint64_t addr, uint64_t childBase, uint64_t parentBase,
    uint64_t size, uint64_t *phys)
{

	if (addr < childBase || addr - childBase >= size)
		return (false);
	*phys = parentBase + (addr - childBase);
	return (true);
}

/* `n` 32-bit cells, most significant first, as one number. */
static uint64_t
rpiclkCellsValue(const uint32_t *cells, unsigned n)
{
	uint64_t value = 0;
	unsigned i;

	for (i = 0; i < n; i++)
		value = (value << 32) | cells[i];
	return (value);
}

bool
rpiclkRangesTranslate(const uint32_t *cells, size_t nCells,
    unsigned childCells, unsigned parentCells, unsigned sizeCells,
    uint64_t addr, uint64_t *phys)
{
	size_t entry, i;

	if (nCells == 0) {
		*phys = addr;
		return (true);
	}
	if (childCells < 1 || childCells > 2 || parentCells < 1 ||
	    parentCells > 2 || sizeCells < 1 || sizeCells > 2)
		return (false);
	entry = childCells + parentCells + sizeCells;
	if (nCells % entry != 0)
		return (false);
	for (i = 0; i < nCells; i += entry)
		if (rpiclkTranslate(addr,
		    rpiclkCellsValue(cells + i, childCells),
		    rpiclkCellsValue(cells + i + childCells, parentCells),
		    rpiclkCellsValue(cells + i + childCells + parentCells,
		    sizeCells), phys))
			return (true);
	return (false);
}
