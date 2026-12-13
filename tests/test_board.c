/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/common/rpisoc_board.c. */

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "check.h"
#include "rpisoc_board.h"

static bool
matchName(const char *compat, void *arg)
{

	return (strcmp(compat, (const char *)arg) == 0);
}

static bool
matchNone(const char *compat, void *arg)
{

	(void)compat;
	(void)arg;
	return (false);
}

/* rpisocDmaBusAddr: inside, at the edges, outside, and overflow. */
static void
testDmaBusAddr(void)
{
	const struct rpisocDmaWindow pi5 = { 0, 0x40000000UL, 0xc0000000u };
	const struct rpisocDmaWindow off = { 0x1000, 0x2000, 0x10 };
	const struct rpisocDmaWindow wide = { 0, 0x200000000UL, 0 };
	const struct rpisocDmaWindow none = { 0, 0, 0 };
	uint32_t bus;

	bus = 7;
	CHECK(rpisocDmaBusAddr(&pi5, 0, 64, &bus) && bus == 0xc0000000u);
	CHECK(rpisocDmaBusAddr(&pi5, 0x12345670, 64, &bus) &&
	    bus == 0xd2345670u);
	CHECK(rpisocDmaBusAddr(&pi5, 0x3fffffc0, 64, &bus) &&
	    bus == 0xffffffc0u);
	bus = 7;
	CHECK(!rpisocDmaBusAddr(&pi5, 0x3fffffc1, 64, &bus) && bus == 7);
	CHECK(!rpisocDmaBusAddr(&pi5, 0x40000000, 1, &bus) && bus == 7);
	CHECK(!rpisocDmaBusAddr(&pi5, 0x100000000UL, 16, &bus));
	CHECK(!rpisocDmaBusAddr(&pi5, 0, 0, &bus));
	CHECK(!rpisocDmaBusAddr(&pi5, 0, 0x40000001UL, &bus));
	CHECK(!rpisocDmaBusAddr(&none, 0, 16, &bus));
	/* Below the window's CPU base, and an offset window. */
	CHECK(!rpisocDmaBusAddr(&off, 0xfff, 16, &bus));
	CHECK(rpisocDmaBusAddr(&off, 0x1010, 16, &bus) && bus == 0x20);
	/* Inside the window but past 32 bits on the bus side. */
	CHECK(rpisocDmaBusAddr(&wide, 0xfffffff0UL, 16, &bus) &&
	    bus == 0xfffffff0u);
	CHECK(!rpisocDmaBusAddr(&wide, 0xfffffff0UL, 17, &bus));
}

/*
 * rpisocMboxClientOn: the profile default below 0, the tunable otherwise,
 * never without a mailbox address or DMA window.
 */
static void
testMboxClientOn(void)
{
	const struct rpisocProfile *pi5, *pi4, *zero;
	struct rpisocProfile p;

	pi5 = rpisocProfileBySmbios("Raspberry Pi 5 Model B");
	pi4 = rpisocProfileByFdt(matchName, "raspberrypi,4-model-b");
	zero = rpisocProfileByFdt(matchName, "raspberrypi,model-zero-2-w");
	CHECK(pi5 != NULL && pi4 != NULL && zero != NULL);
	if (pi5 == NULL || pi4 == NULL || zero == NULL)
		return;

	/* Pi 5: on by default, the tunable still turns it off. */
	CHECK(pi5->mboxClientOn);
	CHECK(rpisocMboxClientOn(pi5, -1));
	CHECK(!rpisocMboxClientOn(pi5, 0));
	CHECK(rpisocMboxClientOn(pi5, 1));
	CHECK(rpisocMboxClientOn(pi5, 2));

	/* Pi 4 and Zero 2 W: off, and no tunable turns it on. */
	CHECK(!pi4->mboxClientOn && !zero->mboxClientOn);
	CHECK(!rpisocMboxClientOn(pi4, -1) && !rpisocMboxClientOn(pi4, 1));
	CHECK(!rpisocMboxClientOn(zero, -1) && !rpisocMboxClientOn(zero, 1));

	/* An address without a window, and a profile default of off. */
	p = *pi5;
	p.mboxDma.size = 0;
	CHECK(!rpisocMboxClientOn(&p, -1) && !rpisocMboxClientOn(&p, 1));
	p = *pi5;
	p.mboxClientOn = false;
	CHECK(!rpisocMboxClientOn(&p, -1) && rpisocMboxClientOn(&p, 1));
}

int
main(void)
{
	const struct rpisocProfile *p;

	/* SMBIOS: the Pi 5 only, exact name. */
	p = rpisocProfileBySmbios("Raspberry Pi 5 Model B");
	CHECK(p != NULL && p->board == RPISOC_BOARD_PI5);
	CHECK(p != NULL && p->temp.base == 0x107d542000UL);
	CHECK(p != NULL && p->temp.reg == 0x200);
	CHECK(p != NULL && p->temp.slope == -550 && p->temp.offset == 450000);
	CHECK(p != NULL && p->wdogBase == 0x107d200000UL);
	CHECK(p != NULL && p->rngBase == 0x107d208000UL && !p->rngBcm2835);
	CHECK(p != NULL && p->mboxBase == 0x107c013880UL);
	CHECK(p != NULL && p->mboxDma.cpuBase == 0 &&
	    p->mboxDma.size == 0x40000000UL &&
	    p->mboxDma.busBase == 0xc0000000u);
	/* Pi 5: GIO bank 0, the first 0x20 bytes of the DTB's 0x40. */
	CHECK(p != NULL && p->gio.base == 0x107d508500UL &&
	    p->gio.bankSize == 0x20 && p->gio.dataOff == 0x04 &&
	    p->gio.dirOff == 0x08);
	/* Pi 5: no firmware power devices (rpipower does not support it). */
	CHECK(p != NULL && p->powerIdMask == 0);
	CHECK(p != NULL && p->gpclk.oscHz == 0);	/* rpiclk: not the Pi 5 */
	CHECK(p != NULL && p->bscs.busBase == 0);	/* rpibscs: no block */
	CHECK(p != NULL && p->auxSpiClockId == 0);	/* no aux SPI on the Pi 5 */
	CHECK(p != NULL && p->pmicAddr == 0);		/* rpipmic: Pi 4 only */
	CHECK(rpisocProfileBySmbios(NULL) == NULL);
	CHECK(rpisocProfileBySmbios("") == NULL);
	CHECK(rpisocProfileBySmbios("Raspberry Pi 5 Model B Rev 1.0") == NULL);
	/* An FDT match string is not an SMBIOS product. */
	CHECK(rpisocProfileBySmbios("raspberrypi,4-model-b") == NULL);

	/* Device tree: Pi 4 and Zero 2 W, blocks not by address. */
	p = rpisocProfileByFdt(matchName, "raspberrypi,4-model-b");
	CHECK(p != NULL && p->board == RPISOC_BOARD_PI4);
	CHECK(p != NULL && p->temp.base == 0 && p->wdogBase == 0 &&
	    p->rngBase == 0 && p->mboxBase == 0);
	CHECK(p != NULL && p->temp.slope == -487 && p->temp.offset == 410040);
	CHECK(p != NULL && p->temp.validMask == ((1u << 16) | (1u << 10)));
	CHECK(p != NULL && p->powerIdMask == 0x3ffu);
	CHECK(p != NULL && p->mboxDma.size == 0);
	CHECK(p != NULL && p->gio.base == 0);	/* rpigio: Pi 5 only */
	/* GPCLK: the 54 MHz oscillator only, PLLD per-clock not known [U]. */
	CHECK(p != NULL && p->gpclk.oscHz == 54000000u && p->gpclk.plldHz == 0);
	/* BSC slave: GPIO10/11 (SDA, SCL), 9 (MISO), 8 (CE_N), not 18..21. */
	CHECK(p != NULL && p->bscs.busBase == 0x7e214000u);
	CHECK(p != NULL && p->bscs.pin[0] == 10 && p->bscs.pin[1] == 11 &&
	    p->bscs.pin[2] == 9 && p->bscs.pin[3] == 8);
	CHECK(p != NULL && p->auxSpiClockId == 4);	/* firmware CORE clock */
	CHECK(p != NULL && p->pmicAddr == 0x2d);	/* MxL7704, datasheet */

	p = rpisocProfileByFdt(matchName, "raspberrypi,model-zero-2-w");
	CHECK(p != NULL && p->board == RPISOC_BOARD_ZERO2W);
	CHECK(p != NULL && p->temp.reg == 0x04 && p->temp.validMask == 1u << 10);
	CHECK(p != NULL && p->temp.slope == -538 && p->temp.offset == 412000);
	/* Ids 0..8 and the unnamed 9 and 10, which switch there [M]. */
	CHECK(p != NULL && p->powerIdMask == 0x7ffu);
	CHECK(p != NULL && p->gio.base == 0);
	CHECK(p != NULL && p->gpclk.oscHz == 19200000u &&
	    p->gpclk.plldHz == 500000000u);
	CHECK(p != NULL && p->bscs.busBase == 0x7e214000u);
	CHECK(p != NULL && p->bscs.pin[0] == 18 && p->bscs.pin[1] == 19 &&
	    p->bscs.pin[2] == 20 && p->bscs.pin[3] == 21);
	CHECK(p != NULL && p->auxSpiClockId == 4);
	CHECK(p != NULL && p->pmicAddr == 0);

	/* Pi 3 B: the Zero 2 W's BCM2837 sensor; id 9 measured, id 10 not. */
	p = rpisocProfileByFdt(matchName, "raspberrypi,3-model-b");
	CHECK(p != NULL && p->board == RPISOC_BOARD_PI3);
	CHECK(p != NULL && strcmp(p->name, "Raspberry Pi 3 Model B") == 0);
	CHECK(p != NULL && p->temp.base == 0 && p->wdogBase == 0 &&
	    p->rngBase == 0 && p->mboxBase == 0);
	CHECK(p != NULL && p->temp.reg == 0x04 && p->temp.validMask == 1u << 10);
	CHECK(p != NULL && p->temp.slope == -538 && p->temp.offset == 412000);
	CHECK(p != NULL && p->powerIdMask == 0x3ffu);
	CHECK(p != NULL && p->mboxDma.size == 0 && !p->mboxClientOn);
	CHECK(p != NULL && p->gio.base == 0);
	CHECK(p != NULL && p->gpclk.oscHz == 19200000u &&
	    p->gpclk.plldHz == 500000000u);
	CHECK(p != NULL && p->bscs.busBase == 0x7e214000u &&
	    p->bscs.pin[0] == 18 && p->bscs.pin[3] == 21);
	CHECK(p != NULL && p->auxSpiClockId == 4);
	CHECK(p != NULL && p->pmicAddr == 0);

	/* Pi 2 B v1.1 (BCM2836, armv7): its own offset; ids 0..8 only. */
	p = rpisocProfileByFdt(matchName, "raspberrypi,2-model-b");
	CHECK(p != NULL && p->board == RPISOC_BOARD_PI2);
	CHECK(p != NULL && strcmp(p->name, "Raspberry Pi 2 Model B") == 0);
	CHECK(p != NULL && p->temp.base == 0 && p->wdogBase == 0 &&
	    p->rngBase == 0x3f104000UL && p->rngBcm2835 &&
	    p->mboxBase == 0);
	CHECK(p != NULL && p->temp.reg == 0x04 && p->temp.validMask == 1u << 10);
	CHECK(p != NULL && p->temp.slope == -538 && p->temp.offset == 407000);
	CHECK(p != NULL && p->powerIdMask == 0x1ffu);
	CHECK(p != NULL && p->mboxDma.size == 0 && !p->mboxClientOn);
	CHECK(p != NULL && p->gio.base == 0);
	CHECK(p != NULL && p->gpclk.oscHz == 19200000u &&
	    p->gpclk.plldHz == 500000000u);
	CHECK(p != NULL && p->bscs.busBase == 0x7e214000u &&
	    p->bscs.pin[0] == 18 && p->bscs.pin[3] == 21);
	CHECK(p != NULL && p->auxSpiClockId == 4);
	CHECK(p != NULL && p->pmicAddr == 0);

	/* The SMBIOS name is not a device tree compatible string. */
	CHECK(rpisocProfileByFdt(matchName, "Raspberry Pi 5 Model B") == NULL);
	CHECK(rpisocProfileByFdt(matchNone, NULL) == NULL);

	testDmaBusAddr();
	testMboxClientOn();
	return (CHECK_DONE("test_board"));
}
