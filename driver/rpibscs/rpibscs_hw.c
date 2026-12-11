/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* BSC slave register sequences; see rpibscs_hw.h. */

#include "rpibscs_hw.h"
#include "rpibscs_reg.h"

uint32_t
rpibscsCtrlWord(void)
{

	return (RPIBSCS_CR_EN | RPIBSCS_CR_I2C | RPIBSCS_CR_RXE |
	    RPIBSCS_CR_TXE);
}

bool
rpibscsAddrValid(unsigned int addr)
{

	return (addr >= RPIBSCS_ADDR_MIN && addr <= RPIBSCS_ADDR_MAX);
}

void
rpibscsFlagsDecode(uint32_t fr, struct rpibscsFlags *f)
{

	f->rxEmpty = (fr & RPIBSCS_FR_RXFE) != 0;
	f->rxFull = (fr & RPIBSCS_FR_RXFF) != 0;
	f->txEmpty = (fr & RPIBSCS_FR_TXFE) != 0;
	f->txFull = (fr & RPIBSCS_FR_TXFF) != 0;
	f->rxBusy = (fr & RPIBSCS_FR_RXBUSY) != 0;
	f->txBusy = (fr & RPIBSCS_FR_TXBUSY) != 0;
	f->rxLevel = (fr >> RPIBSCS_FR_RXLEVEL_SHIFT) &
	    RPIBSCS_FR_LEVEL_MASK;
	f->txLevel = (fr >> RPIBSCS_FR_TXLEVEL_SHIFT) &
	    RPIBSCS_FR_LEVEL_MASK;
}

bool
rpibscsHwFree(volatile uint32_t *regs)
{

	return ((regs[RPIBSCS_CR] & RPIBSCS_CR_EN) == 0);
}

void
rpibscsHwSave(volatile uint32_t *regs, struct rpibscsSaved *saved)
{

	saved->cr = regs[RPIBSCS_CR];
	saved->slv = regs[RPIBSCS_SLV];
}

void
rpibscsHwSetAddr(volatile uint32_t *regs, unsigned int addr)
{

	regs[RPIBSCS_SLV] = addr & RPIBSCS_SLV_ADDR;
}

void
rpibscsHwStart(volatile uint32_t *regs, unsigned int addr)
{

	regs[RPIBSCS_CR] = 0;
	regs[RPIBSCS_CR] = RPIBSCS_CR_BRK;
	regs[RPIBSCS_CR] = 0;
	regs[RPIBSCS_RSR] = 0;
	regs[RPIBSCS_IMSC] = 0;
	rpibscsHwSetAddr(regs, addr);
	regs[RPIBSCS_CR] = rpibscsCtrlWord();
}

void
rpibscsHwStop(volatile uint32_t *regs, const struct rpibscsSaved *saved)
{

	regs[RPIBSCS_CR] = 0;
	regs[RPIBSCS_SLV] = saved->slv;
	regs[RPIBSCS_CR] = saved->cr & ~RPIBSCS_CR_EN;
}

void
rpibscsHwPoll(volatile uint32_t *regs, struct rpibscsRing *rx,
    struct rpibscsRing *tx, struct rpibscsStat *stat)
{
	uint32_t rsr;
	uint8_t byte;
	int n;

	for (n = 0; n < RPIBSCS_BURST; n++) {
		if ((regs[RPIBSCS_FR] & RPIBSCS_FR_RXFE) != 0)
			break;
		if (rpibscsRingFree(rx) == 0) {
			stat->rxStalls++;
			break;
		}
		byte = regs[RPIBSCS_DR] & RPIBSCS_DR_DATA;
		(void)rpibscsRingPut(rx, byte);
		stat->rxBytes++;
	}
	for (n = 0; n < RPIBSCS_BURST; n++) {
		if ((regs[RPIBSCS_FR] & RPIBSCS_FR_TXFF) != 0)
			break;
		if (!rpibscsRingGet(tx, &byte))
			break;
		regs[RPIBSCS_DR] = byte;
		stat->txBytes++;
	}
	rsr = regs[RPIBSCS_RSR];
	if ((rsr & RPIBSCS_RSR_OE) != 0)
		stat->overruns++;
	if ((rsr & RPIBSCS_RSR_UE) != 0)
		stat->underruns++;
	if ((rsr & (RPIBSCS_RSR_OE | RPIBSCS_RSR_UE)) != 0)
		regs[RPIBSCS_RSR] = 0;
}
