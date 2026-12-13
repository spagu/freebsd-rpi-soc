/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * pciepeek: a test-only, read-only view of the registers of the Pi 5's
 * BCM2712 PCIe host controllers that the board's firmware itself reads
 * (pciedump_regs.c).  It publishes hw.pciepeek.rc1 (external connector)
 * and hw.pciepeek.rc2 (RP1) as "0xOFF=0xVAL ..." for tools/pciedump.
 *
 * Safety, by design:
 *  - it loads only on the Pi 5 (board profile by SMBIOS product);
 *  - it never writes a register;
 *  - it reads only the table's registers, and the link status only after
 *    the status register shows the link up, the firmware's own order;
 *  - a controller is offered only when the firmware exposed it in the
 *    ACPI tables (controller 1: a PCI host bridge; controller 2: the RP1
 *    container, its own host bridge entry being disabled), which it does
 *    only for a controller it has set up; controller 0, which the firmware
 *    leaves alone, is never mapped;
 *  - the block is mapped as device memory; /dev/mem would map it as
 *    ordinary cached memory on arm64.
 * Not in MODULES, `make install` or `make modules`; build it here with
 * `make`.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/bus.h>
#include <sys/sbuf.h>
#include <sys/sysctl.h>

#include "pciedump_regs.h"
#include "rpisoc_detect.h"

#define	PEEK_TEXT	512

static volatile uint32_t *peekPage[PCIEDUMP_NCTRL][2];	/* 0x0000, 0x4000 */
static bool peekOn[PCIEDUMP_NCTRL];
/* Static: MOD_UNLOAD also follows a MOD_LOAD that failed early. */
static struct sysctl_ctx_list peekCtx = TAILQ_HEAD_INITIALIZER(peekCtx);

/*
 * True when an attached device of class `devclass` has the ACPI pnpinfo
 * text `needle` (the string devinfo(8) shows, e.g. "_HID=PNP0A08 _UID=1 ").
 * The firmware exposes controller 1 as a PCI host bridge of that kind and
 * controller 2 only through the RP1 container, and patches either one in
 * only when it has set the controller up.
 */
static bool
peekPresent(const char *className, const char *needle)
{
	struct sbuf sb;
	char text[128];
	devclass_t dc;
	device_t dev;
	bool found = false;
	int i, max;

	dc = devclass_find(className);
	if (dc == NULL)
		return (false);
	max = devclass_get_maxunit(dc);
	for (i = 0; i < max && !found; i++) {
		dev = devclass_get_device(dc, i);
		if (dev == NULL || !device_is_attached(dev))
			continue;
		sbuf_new(&sb, text, sizeof(text), SBUF_FIXEDLEN);
		(void)bus_child_pnpinfo(dev, &sb);
		sbuf_finish(&sb);
		found = strstr(sbuf_data(&sb), needle) != NULL;
		sbuf_delete(&sb);
	}
	return (found);
}

/* Whether the firmware exposed controller `ctrl` (1 or 2). */
static bool
peekExposed(int ctrl)
{

	if (ctrl == PCIEDUMP_CTRL_EXT)
		return (peekPresent("pcib", "_HID=PNP0A08 _UID=1 "));
	return (peekPresent("acpi_syscontainer", "_HID=ACPI0004 _UID=1 "));
}

/* One register, read with its own width from the page that holds it. */
static uint32_t
peekRead(int ctrl, const struct pcieDumpReg *reg)
{
	volatile char *base;

	base = (volatile char *)peekPage[ctrl][reg->off >= 0x4000 ? 1 : 0];
	base += reg->off & 0x3fff;
	if (reg->width == 2)
		return (*(volatile uint16_t *)(uintptr_t)base);
	return (*(volatile uint32_t *)(uintptr_t)base);
}

static int
peekSysctl(SYSCTL_HANDLER_ARGS)
{
	struct sbuf sb;
	char text[PEEK_TEXT];
	const struct pcieDumpReg *reg;
	int ctrl = arg2;
	uint32_t status = 0;
	bool up, haveStatus = false;
	size_t i;

	if (!peekOn[ctrl])
		return (ENXIO);
	sbuf_new(&sb, text, sizeof(text), SBUF_FIXEDLEN);
	critical_enter();
	/* The status register first: it decides about the link status. */
	i = (size_t)pcieDumpRegIndex(PCIEDUMP_PCIE_STATUS);
	status = peekRead(ctrl, &pcieDumpRegs[i]);
	haveStatus = true;
	up = (status & (PCIEDUMP_ST_PHYLINKUP | PCIEDUMP_ST_DL_ACTIVE)) != 0;
	for (i = 0; i < pcieDumpNRegs; i++) {
		reg = &pcieDumpRegs[i];
		if (reg->off == PCIEDUMP_PCIE_STATUS && haveStatus) {
			sbuf_printf(&sb, "%s0x%x=0x%x", i ? " " : "",
			    reg->off, status);
		} else if (reg->needLink && !up) {
			sbuf_printf(&sb, "%s0x%x=-", i ? " " : "", reg->off);
		} else {
			sbuf_printf(&sb, "%s0x%x=0x%x", i ? " " : "",
			    reg->off, peekRead(ctrl, reg));
		}
	}
	critical_exit();
	sbuf_finish(&sb);
	return (sysctl_handle_string(oidp, sbuf_data(&sb), PEEK_TEXT, req));
}

static SYSCTL_NODE(_hw, OID_AUTO, pciepeek, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "Read-only view of the Pi 5 PCIe host controllers");

static int
peekStart(int ctrl)
{
	uint64_t base = PCIEDUMP_CTRL_BASE(ctrl);
	char name[8];

	if (!peekExposed(ctrl))
		return (0);
	peekPage[ctrl][0] = rpisocMap(base);
	peekPage[ctrl][1] = rpisocMap(base + 0x4000);
	if (peekPage[ctrl][0] == NULL || peekPage[ctrl][1] == NULL)
		return (ENOMEM);
	peekOn[ctrl] = true;
	snprintf(name, sizeof(name), "rc%d", ctrl);
	(void)SYSCTL_ADD_PROC(&peekCtx, SYSCTL_STATIC_CHILDREN(_hw_pciepeek),
	    OID_AUTO, name, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    ctrl, peekSysctl, "A", "Register words the firmware itself reads");
	return (0);
}

static void
peekStop(void)
{
	int ctrl;

	/* First the nodes: this waits for a read in progress. */
	(void)sysctl_ctx_free(&peekCtx);
	for (ctrl = 0; ctrl < PCIEDUMP_NCTRL; ctrl++) {
		peekOn[ctrl] = false;
		rpisocUnmap(peekPage[ctrl][0], PCIEDUMP_CTRL_BASE(ctrl));
		rpisocUnmap(peekPage[ctrl][1], PCIEDUMP_CTRL_BASE(ctrl) + 0x4000);
		peekPage[ctrl][0] = peekPage[ctrl][1] = NULL;
	}
}

static int
peekEvent(module_t mod, int what, void *arg)
{
	const struct rpisocProfile *profile;
	int ctrl, error;

	switch (what) {
	case MOD_LOAD:
		profile = rpisocDetect();
		if (profile == NULL || profile->board != RPISOC_BOARD_PI5)
			return (ENXIO);
		/* Controller 0 is never mapped: the firmware leaves it alone. */
		for (ctrl = PCIEDUMP_CTRL_EXT; ctrl < PCIEDUMP_NCTRL; ctrl++) {
			error = peekStart(ctrl);
			if (error != 0) {
				peekStop();
				return (error);
			}
		}
		return (0);
	case MOD_UNLOAD:
		peekStop();
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t peekMod = {
	"pciepeek", peekEvent, NULL
};
DECLARE_MODULE(pciepeek, peekMod, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(pciepeek, 1);
