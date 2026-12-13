/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The registers of the Pi 5's BCM2712 PCIe host controllers that
 * tools/pciepeek (kernel side) reads and tools/pciedump (decoder) prints.
 * Compiles in the kernel and on any host: no system calls.
 *
 * The table holds only registers that the board's UEFI firmware itself
 * reads while the link may still be down (a plain read, or the read of a
 * read-modify-write, in edk2-platforms branch rpi5-dev,
 * Silicon/Broadcom/Bcm27xx/Library/Bcm2712PciHostBridgeLib/
 * Bcm2712PciHostBridge.c) [R].  Everything the firmware only writes, and
 * everything it never names, is left out: the sources do not say what a
 * read of such a register does, and a read of an unclocked block can stop
 * the board.  The one register read only after the link came up is marked
 * pcieDumpNeedLink and is read only when the status register shows it.
 */

#ifndef _PCIEDUMP_REGS_H_
#define	_PCIEDUMP_REGS_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

/* The controllers, as the firmware numbers them (ACPI _SEG). */
#define	PCIEDUMP_NCTRL		3
#define	PCIEDUMP_CTRL_BASE(n)	(0x1000100000ull + (uint64_t)(n) * 0x10000)
#define	PCIEDUMP_CTRL_EXT	1	/* the external connector */
#define	PCIEDUMP_CTRL_RP1	2	/* the RP1 chip */

/* Registers of the controller block; offsets from its base. */
#define	PCIEDUMP_LINK_CAP	0x00b8	/* PCIe capability: link capabilities */
#define	PCIEDUMP_LINK_STATUS	0x00be	/* 16 bit: link status */
#define	PCIEDUMP_LINK_CTL2	0x00dc	/* 16 bit: link control 2 */
#define	PCIEDUMP_RC_ASPM	0x04dc	/* private link capability: ASPM */
#define	PCIEDUMP_MISC_CTRL	0x4008	/* inbound window size field */
#define	PCIEDUMP_PCIE_CTRL	0x4064	/* PERST# */
#define	PCIEDUMP_PCIE_STATUS	0x4068	/* link up bits */
#define	PCIEDUMP_WIN0_BL	0x4070	/* outbound window 0 base and limit */
#define	PCIEDUMP_WIN1_BL	0x4074
#define	PCIEDUMP_WIN0_BASE_HI	0x4080
#define	PCIEDUMP_WIN0_LIMIT_HI	0x4084
#define	PCIEDUMP_WIN1_BASE_HI	0x4088
#define	PCIEDUMP_WIN1_LIMIT_HI	0x408c
#define	PCIEDUMP_HARD_DEBUG	0x4304	/* SerDes power, PERST# assert */

/* Bits of PCIEDUMP_PCIE_STATUS. */
#define	PCIEDUMP_ST_PHYLINKUP	0x10u
#define	PCIEDUMP_ST_DL_ACTIVE	0x20u
#define	PCIEDUMP_ST_IN_L23	0x40u

struct pcieDumpReg {
	uint16_t	off;
	uint8_t		width;		/* access width in bytes: 2 or 4 */
	bool		needLink;	/* read only with the link up */
	const char	*name;
};

extern const struct pcieDumpReg pcieDumpRegs[];
extern const size_t pcieDumpNRegs;

/* Index of the register at `off` in pcieDumpRegs, or -1. */
int	pcieDumpRegIndex(uint32_t off);

#endif /* _PCIEDUMP_REGS_H_ */
