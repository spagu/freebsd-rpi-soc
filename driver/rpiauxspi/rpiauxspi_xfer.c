/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * spibus_transfer, polled.  Bytes go out in beats of 8 bits, up to the
 * FIFO depth at a time; after each load the same number of bytes is read
 * back, which also paces the loop.  Chip select stays asserted between
 * loads because all but the last byte are written to TXHOLD, and after
 * the last when SPI_FLAG_KEEP_CS is set.  The shared interrupt of the
 * auxiliary block is not claimed: the mini UART owns it.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>

#include <machine/bus.h>

#include <dev/spibus/spi.h>
#include <dev/spibus/spibusvar.h>

#include "rpiauxspi_reg.h"
#include "rpiauxspi_var.h"

CTASSERT(RPIAUXSPI_CS_HIGH == SPIBUS_CS_HIGH);

#define	RPIAUXSPI_RD(sc, reg)		bus_read_4((sc)->mem, (reg))
#define	RPIAUXSPI_WR(sc, reg, val)	bus_write_4((sc)->mem, (reg), (val))

/* Reset state: FIFOs flushed, block off.  Caller holds the lock or owns it. */
void
rpiauxspiHwStop(struct rpiauxspiSoftc *sc)
{

	RPIAUXSPI_WR(sc, RPIAUXSPI_CNTL0, RPIAUXSPI_CNTL0_CLEARFIFOS);
	RPIAUXSPI_WR(sc, RPIAUXSPI_CNTL0, 0);
	sc->cntl0 = RPIAUXSPI_NO_CNTL0;
}

/* Write the control word when it is not the one in force. */
static void
rpiauxspiConfigure(struct rpiauxspiSoftc *sc, uint32_t cntl0)
{

	if (sc->cntl0 == cntl0)
		return;
	RPIAUXSPI_WR(sc, RPIAUXSPI_CNTL0, cntl0 | RPIAUXSPI_CNTL0_CLEARFIFOS);
	RPIAUXSPI_WR(sc, RPIAUXSPI_CNTL1, RPIAUXSPI_CNTL1_MSBIN);
	RPIAUXSPI_WR(sc, RPIAUXSPI_CNTL0, cntl0);
	sc->cntl0 = cntl0;
}

/* Wait for `n` receive entries; false after `timeoutUs`. */
static bool
rpiauxspiWaitRx(struct rpiauxspiSoftc *sc, uint32_t n, uint32_t timeoutUs)
{
	uint32_t us;

	for (us = 0; us < timeoutUs; us++) {
		if (rpiauxspiStatRxLevel(RPIAUXSPI_RD(sc, RPIAUXSPI_STAT)) >= n)
			return (true);
		DELAY(1);
	}
	return (false);
}

/* Wait until the block has finished, chip select high time included. */
static bool
rpiauxspiWaitIdle(struct rpiauxspiSoftc *sc, uint32_t timeoutUs)
{
	uint32_t us;

	for (us = 0; us < timeoutUs; us++) {
		if (!rpiauxspiStatBusy(RPIAUXSPI_RD(sc, RPIAUXSPI_STAT)))
			return (true);
		DELAY(1);
	}
	return (false);
}

/* The bytes of `b`, in loads of at most one FIFO. */
static int
rpiauxspiRun(struct rpiauxspiSoftc *sc, const struct rpiauxspiBuf *b,
    bool keepCs, uint32_t hz)
{
	uint32_t total, done, n, j, i;

	total = rpiauxspiBufTotal(b);
	for (done = 0; done < total; done += n) {
		n = rpiauxspiChunk(total - done);
		for (j = 0; j < n; j++) {
			i = done + j;
			RPIAUXSPI_WR(sc, rpiauxspiIoReg(i == total - 1, keepCs),
			    rpiauxspiTxWord(rpiauxspiBufTx(b, i)));
		}
		if (!rpiauxspiWaitRx(sc, n, rpiauxspiTimeoutUs(hz, n)))
			return (EIO);
		for (j = 0; j < n; j++)
			rpiauxspiBufRx(b, done + j, rpiauxspiRxByte(
			    RPIAUXSPI_RD(sc, RPIAUXSPI_IO)));
	}
	if (!keepCs && !rpiauxspiWaitIdle(sc, rpiauxspiTimeoutUs(hz, 1)))
		return (EIO);
	return (0);
}

/* Clock, mode and chip select of the child as one control word. */
static int
rpiauxspiSetup(struct rpiauxspiSoftc *sc, device_t child, uint32_t flags,
    uint32_t *cntl0, uint32_t *hz, uint32_t *cs)
{
	uint32_t csField, mode, want, sysHz, speed;
	int error;

	spibus_get_cs(child, &csField);
	spibus_get_mode(child, &mode);
	spibus_get_clock(child, &want);
	error = rpiauxspiCsIndex(csField, cs);
	if (error != 0)
		return (error);
	error = rpiauxspiSysHz(sc, (flags & SPI_FLAG_NO_SLEEP) == 0, &sysHz);
	if (error != 0)
		return (error);
	error = rpiauxspiDivider(sysHz, want, &speed, hz);
	if (error != 0)
		return (error);
	return (rpiauxspiCntl0(speed, mode, *cs, cntl0));
}

int
rpiauxspiTransfer(device_t dev, device_t child, struct spi_command *cmd)
{
	struct rpiauxspiSoftc *sc = device_get_softc(dev);
	struct rpiauxspiBuf b = {
		.txCmd = cmd->tx_cmd, .rxCmd = cmd->rx_cmd,
		.txCmdSz = cmd->tx_cmd_sz, .rxCmdSz = cmd->rx_cmd_sz,
		.txData = cmd->tx_data, .rxData = cmd->rx_data,
		.txDataSz = cmd->tx_data_sz, .rxDataSz = cmd->rx_data_sz,
	};
	uint32_t cntl0, hz, cs;
	int error;

	error = rpiauxspiBufCheck(&b);
	if (error != 0 || rpiauxspiBufTotal(&b) == 0)
		return (error);

	sx_xlock(&sc->lock);
	error = rpiauxspiSetup(sc, child, cmd->flags, &cntl0, &hz, &cs);
	if (error == 0 && (sc->csChecked & (1u << cs)) == 0) {
		error = rpiauxspiPinCheck(dev, sc->loc.ctrl, RPIAUXSPI_PIN_CS,
		    cs);
		if (error == 0)
			sc->csChecked |= 1u << cs;
	}
	if (error == 0) {
		rpiauxspiConfigure(sc, cntl0);
		error = rpiauxspiRun(sc, &b,
		    (cmd->flags & SPI_FLAG_KEEP_CS) != 0, hz);
		if (error != 0) {
			device_printf(dev, "transfer timed out\n");
			rpiauxspiHwStop(sc);
		}
	}
	sx_xunlock(&sc->lock);
	return (error);
}
