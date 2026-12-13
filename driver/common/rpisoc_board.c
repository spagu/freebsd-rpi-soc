/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The board profiles.  The source and mark of every number is in
 * docs/modules.md.  Pi 5: the temperature block and its conversion are
 * the ones rp1fan reads on this board [M]; the other block addresses
 * and the mailbox DMA window are the device tree the firmware leaves on
 * the boot partition, the soc bus at 0x10_0000_0000 [M: dtc on the
 * board].  Pi 4 and Zero 2 W: the coefficients
 * are each board's device tree "coefficients" (rpitemp reads the
 * property itself and uses these only when it is missing).
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stddef.h>
#include <string.h>
#endif

#include "rpisoc_board.h"

/*
 * Firmware power device ids 0..8 (SD card, UART0, UART1, USB host, I2C0,
 * I2C1, I2C2, SPI, CCP2TX) [R: the vendor's "Mailbox property interface"
 * page].  Ids 9 and 10 have no name there (listed as unknown on the Pi 4);
 * on the Zero 2 W the firmware reports both and switches both off and on
 * [M], so that profile adds them.  On the Pi 4 id 9 switches on and off
 * [M] and is added; switching id 10 off stalled the firmware mailbox until
 * the next boot, 2 of 2 [M], so id 10 stays out there.  Whether each id exists on a board is asked of the
 * firmware at attach.  The Pi 5 has none: rpipower does not support it.
 */
#define	RPISOC_POWER_IDS_VENDOR	0x1ffu
#define	RPISOC_POWER_ID9		(1u << 9)
#define	RPISOC_POWER_IDS_UNNAMED	(RPISOC_POWER_ID9 | (1u << 10))

/*
 * GPCLK sources.  Oscillator: the board's clk-osc, 19.2 MHz on the BCM2835
 * family and 54 MHz on the BCM2711 [U: read clock-frequency of the board's
 * clk-osc node with ofwdump, or count the pin].  PLLD per-clock 500 MHz:
 * the figure bcm2835_clkman.c divides to get the PWM clock from source 6
 * [R]; kept for the BCM2835 family only, not known for the BCM2711 [U],
 * so the Pi 4 offers the oscillator alone.
 */
#define	RPISOC_GPCLK_OSC_2835	19200000u
#define	RPISOC_GPCLK_OSC_2711	54000000u
#define	RPISOC_GPCLK_PLLD_2835	500000000u

/*
 * BSC/SPI slave: bus address 0x7e214000 [R: BCM2835 ARM Peripherals,
 * chapter 11].  BCM2835 family (Pi 3 B, Zero 2 W): alt3 of GPIO18 (SDA /
 * MOSI), 19 (SCL / SCLK), 20 (MISO), 21 (CE_N) [R: same document, GPIO
 * alternate function table].  BCM2711 (Pi 4): alt3 of GPIO10 (SDA / MOSI),
 * 11 (SCL / SCLK), 9 (MISO), 8 (CE_N) [R: BCM2711 ARM Peripherals, GPIO
 * alternate function table]; there GPIO18 to 21 are not routed to it.
 */
#define	RPISOC_BSCS_BUS		0x7e214000u

/*
 * Firmware clock id 4, CORE [R: BCM2835_FIRMWARE_CLOCK_ID_CORE in the
 * tree's bcm2835_firmware.h], is taken for the "system clock" that the
 * BCM2835 datasheet says the auxiliary SPIs divide.  That the two are the
 * same clock is not stated in the datasheet [U]; rpiauxspi can be told
 * the rate with hw.rpiauxspi.coreHz.  The Pi 5 has no aux SPI (id 0).
 */
#define	RPISOC_AUXSPI_CLOCK_CORE	4u

/*
 * MxL7704 PMIC of the Pi 4: 7-bit I2C address 0x2D [R: MaxLinear MxL7704
 * datasheet Rev 1B, p. 26].  Which bus it is wired to is not known [U]:
 * every ARM I2C controller in the Pi 4 device tree is disabled.
 */
#define	RPISOC_PMIC_ADDR_MXL7704	0x2du

static const struct rpisocProfile rpisocProfiles[] = {
	{
		.board = RPISOC_BOARD_PI5,
		.name = "Raspberry Pi 5 Model B",
		.matchBy = RPISOC_MATCH_SMBIOS,
		.match = "Raspberry Pi 5 Model B",
		.temp = {
			.base = 0x107d542000UL,	/* AVS monitor */
			.reg = 0x200,
			.validMask = 1u << 16,
			.codeMask = 0x3ff,
			.slope = -550,
			.offset = 450000,
		},
		.wdogBase = 0x107d200000UL,
		.rngBase = 0x107d208000UL,
		.mboxBase = 0x107c013880UL,
		/* soc dma-ranges: bus 0xc0000000 = CPU 0, 1 GiB */
		.mboxDma = {
			.cpuBase = 0,
			.size = 0x40000000UL,
			.busBase = 0xc0000000u,
		},
		/*
		 * GIO bank 0: DTB /soc/gpio@7d508500, reg size 0x40, bank
		 * widths 32 and 4, so bank 0 is the first 0x20 bytes [R].
		 * The data and direction word offsets are not public [U];
		 * rpigio checks them before it writes.
		 */
		.gio = {
			.base = 0x107d508500UL,
			.bankSize = 0x20,
			.dataOff = 0x04,
			.dirOff = 0x08,
		},
		/* No firmware device attaches here; the client is the route. */
		.mboxClientOn = true,
	},
	{
		.board = RPISOC_BOARD_PI4,
		.name = "Raspberry Pi 4 Model B",
		.matchBy = RPISOC_MATCH_FDT,
		.match = "raspberrypi,4-model-b",
		.temp = {
			.reg = 0x200,		/* in the AVS monitor */
			.validMask = (1u << 16) | (1u << 10),
			.codeMask = 0x3ff,
			.slope = -487,
			.offset = 410040,
		},
		.bscs = {
			.busBase = RPISOC_BSCS_BUS,
			.pin = { 10, 11, 9, 8 },
		},
		.powerIdMask = RPISOC_POWER_IDS_VENDOR | RPISOC_POWER_ID9,
		.gpclk = {
			.oscHz = RPISOC_GPCLK_OSC_2711,
		},
		.auxSpiClockId = RPISOC_AUXSPI_CLOCK_CORE,
		.pmicAddr = RPISOC_PMIC_ADDR_MXL7704,
	},
	{
		.board = RPISOC_BOARD_ZERO2W,
		.name = "Raspberry Pi Zero 2 W",
		.matchBy = RPISOC_MATCH_FDT,
		.match = "raspberrypi,model-zero-2-w",
		.temp = {
			.reg = 0x04,		/* TSENSSTAT */
			.validMask = 1u << 10,
			.codeMask = 0x3ff,
			.slope = -538,
			.offset = 412000,
		},
		.bscs = {
			.busBase = RPISOC_BSCS_BUS,
			.pin = { 18, 19, 20, 21 },
		},
		.powerIdMask = RPISOC_POWER_IDS_VENDOR |
		    RPISOC_POWER_IDS_UNNAMED,
		.gpclk = {
			.oscHz = RPISOC_GPCLK_OSC_2835,
			.plldHz = RPISOC_GPCLK_PLLD_2835,
		},
		.auxSpiClockId = RPISOC_AUXSPI_CLOCK_CORE,
	},
	{
		/*
		 * The Zero 2 W's SoC (BCM2837): same thermal block and valid
		 * bit [R: the board's device tree, brcm,bcm2837-thermal].
		 * Id 9 switched on and off cleanly with read-back, 4 of 4,
		 * the mailbox answering after each [M]; id 10 stays out: its
		 * switch-off stalls the Pi 4 mailbox and is not tried here.
		 * Same oscillator and PLLD figures as the Zero 2 W [R].
		 */
		.board = RPISOC_BOARD_PI3,
		.name = "Raspberry Pi 3 Model B",
		.matchBy = RPISOC_MATCH_FDT,
		.match = "raspberrypi,3-model-b",
		.temp = {
			.reg = 0x04,		/* TSENSSTAT */
			.validMask = 1u << 10,
			.codeMask = 0x3ff,
			.slope = -538,
			.offset = 412000,
		},
		.bscs = {
			.busBase = RPISOC_BSCS_BUS,
			.pin = { 18, 19, 20, 21 },
		},
		.powerIdMask = RPISOC_POWER_IDS_VENDOR | RPISOC_POWER_ID9,
		.gpclk = {
			.oscHz = RPISOC_GPCLK_OSC_2835,
			.plldHz = RPISOC_GPCLK_PLLD_2835,
		},
		.auxSpiClockId = RPISOC_AUXSPI_CLOCK_CORE,
	},
	{
		/*
		 * Pi 2 Model B v1.1 (BCM2836, 32-bit: FreeBSD/armv7).  The
		 * coefficients, the 19.2 MHz oscillator and the pins of the
		 * I2C slave (i2c-slave-gpio18) are the board's device tree
		 * [M: ofwdump on the board].  Power ids above 8 are not
		 * tried here, so the vendor's list only.
		 */
		.board = RPISOC_BOARD_PI2,
		.name = "Raspberry Pi 2 Model B",
		.matchBy = RPISOC_MATCH_FDT,
		.match = "raspberrypi,2-model-b",
		.temp = {
			.reg = 0x04,		/* TSENSSTAT */
			.validMask = 1u << 10,
			.codeMask = 0x3ff,
			.slope = -538,
			.offset = 407000,
		},
		.bscs = {
			.busBase = RPISOC_BSCS_BUS,
			.pin = { 18, 19, 20, 21 },
		},
		/* rng@7e104000 [M: ofwdump]; armv7 GENERIC has no driver. */
		.rngBase = 0x3f104000UL,
		.rngBcm2835 = true,
		.powerIdMask = RPISOC_POWER_IDS_VENDOR,
		.gpclk = {
			.oscHz = RPISOC_GPCLK_OSC_2835,
			.plldHz = RPISOC_GPCLK_PLLD_2835,
		},
		.auxSpiClockId = RPISOC_AUXSPI_CLOCK_CORE,
	},
};

#define	RPISOC_NPROFILES	(sizeof(rpisocProfiles) / sizeof(rpisocProfiles[0]))

const struct rpisocProfile *
rpisocProfileBySmbios(const char *product)
{
	size_t i;

	if (product == NULL)
		return (NULL);
	for (i = 0; i < RPISOC_NPROFILES; i++)
		if (rpisocProfiles[i].matchBy == RPISOC_MATCH_SMBIOS &&
		    strcmp(rpisocProfiles[i].match, product) == 0)
			return (&rpisocProfiles[i]);
	return (NULL);
}

const struct rpisocProfile *
rpisocProfileByFdt(bool (*isCompatible)(const char *, void *), void *arg)
{
	size_t i;

	for (i = 0; i < RPISOC_NPROFILES; i++)
		if (rpisocProfiles[i].matchBy == RPISOC_MATCH_FDT &&
		    isCompatible(rpisocProfiles[i].match, arg))
			return (&rpisocProfiles[i]);
	return (NULL);
}

bool
rpisocDmaBusAddr(const struct rpisocDmaWindow *w, uint64_t phys,
    uint64_t len, uint32_t *bus)
{
	uint64_t off, addr;

	if (len == 0 || phys < w->cpuBase)
		return (false);
	off = phys - w->cpuBase;
	if (off >= w->size || len > w->size - off)
		return (false);
	addr = (uint64_t)w->busBase + off;
	if (addr + len - 1 > UINT32_MAX)
		return (false);
	*bus = (uint32_t)addr;
	return (true);
}

bool
rpisocMboxClientOn(const struct rpisocProfile *p, int tunable)
{

	if (p->mboxBase == 0 || p->mboxDma.size == 0)
		return (false);
	if (tunable < 0)
		return (p->mboxClientOn);
	return (tunable != 0);
}
