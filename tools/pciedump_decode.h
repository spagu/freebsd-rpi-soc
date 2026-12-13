/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Decoding for tools/pciedump: parse the register words that
 * tools/pciepeek publishes and turn them into text.  No system calls,
 * so tests/test_pciedump.c runs it on any host.  Layout and meaning of
 * the registers come from the board's UEFI firmware sources
 * (pciedump_regs.h); what they do not cover is not decoded and the
 * output says so.
 */

#ifndef _PCIEDUMP_DECODE_H_
#define	_PCIEDUMP_DECODE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pciedump_regs.h"

/* SMBIOS product of the one board the tool runs on. */
#define	PCIEDUMP_BOARD	"Raspberry Pi 5 Model B"

/* The words of one controller, indexed like pcieDumpRegs[]. */
#define	PCIEDUMP_MAXREG	16

struct pcieDumpWords {
	uint32_t	val[PCIEDUMP_MAXREG];
	bool		have[PCIEDUMP_MAXREG];
};

/* True only for the product string of the Pi 5; NULL is false. */
bool pcieDumpBoardOk(const char *product);

/*
 * Parse "0xOFF=0xVAL 0xOFF=- ..." (the text of hw.pciepeek.rcN).  "-"
 * is a register that was not read.  0, or EINVAL: junk, an offset that
 * is not in pcieDumpRegs, a value wider than the register, or an empty
 * text.  `w` is cleared first.
 */
int pcieDumpParse(const char *text, struct pcieDumpWords *w);

/*
 * Decode into `out` (NUL terminated, truncated at `len`) the lines for
 * controller `ctrl` (PCIEDUMP_CTRL_EXT or PCIEDUMP_CTRL_RP1).  Returns
 * the length needed, as snprintf does.
 */
size_t pcieDumpDecode(int ctrl, const struct pcieDumpWords *w, char *out,
    size_t len);

/* "2.5 GT/s" and so on for a PCIe speed code; "code N" if unknown. */
const char *pcieDumpSpeedName(unsigned code);

#endif /* _PCIEDUMP_DECODE_H_ */
