/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Parse and decode for tools/pciedump; see pciedump_decode.h. */

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pciedump_decode.h"

#define	SCB_SIZE_SHIFT	27		/* PCIE_MISC_MISC_CTRL SCB0 size */
#define	SCB_SIZE_MASK	0x1fu
#define	ST_PERSTB	0x4u		/* PCIE_CTRL: 1 = PERST# released */
#define	ST_L23_REQUEST	0x1u
#define	HD_SERDES_IDDQ	0x08000000u	/* HARD_DEBUG: 1 = SerDes powered down */
#define	ASPM_SHIFT	10		/* RC link capability: ASPM support */

bool
pcieDumpBoardOk(const char *product)
{

	return (product != NULL && strcmp(product, PCIEDUMP_BOARD) == 0);
}

const char *
pcieDumpSpeedName(unsigned code)
{
	static char other[16];

	switch (code) {
	case 1:
		return ("2.5 GT/s");
	case 2:
		return ("5 GT/s");
	case 3:
		return ("8 GT/s");
	case 4:
		return ("16 GT/s");
	case 5:
		return ("32 GT/s");
	}
	snprintf(other, sizeof(other), "code %u", code);
	return (other);
}

/* Read "0x" and hex digits at *p, advance past them. */
static int
readHex(const char **p, uint64_t *value)
{
	char *end;

	if ((*p)[0] != '0' || (*p)[1] != 'x' ||
	    !isxdigit((unsigned char)(*p)[2]))
		return (EINVAL);
	errno = 0;
	*value = strtoull(*p, &end, 16);
	if (errno != 0)
		return (EINVAL);
	*p = end;
	return (0);
}

int
pcieDumpParse(const char *text, struct pcieDumpWords *w)
{
	const char *p = text;
	uint64_t off, val;
	int idx, seen = 0;

	memset(w, 0, sizeof(*w));
	for (;;) {
		while (*p == ' ' || *p == '\n')
			p++;
		if (*p == '\0')
			break;
		if (readHex(&p, &off) != 0 || *p != '=')
			return (EINVAL);
		idx = off > UINT32_MAX ? -1 : pcieDumpRegIndex((uint32_t)off);
		if (idx < 0)
			return (EINVAL);
		p++;
		if (*p == '-') {
			p++;
		} else {
			if (readHex(&p, &val) != 0)
				return (EINVAL);
			if (pcieDumpRegs[idx].width == 2 && val > 0xffff)
				return (EINVAL);
			if (val > UINT32_MAX)
				return (EINVAL);
			w->val[idx] = (uint32_t)val;
			w->have[idx] = true;
		}
		if (*p != ' ' && *p != '\n' && *p != '\0')
			return (EINVAL);
		seen++;
	}
	return (seen == 0 ? EINVAL : 0);
}

/* The word at table offset `off`, or false when it was not read. */
static bool
word(const struct pcieDumpWords *w, uint32_t off, uint32_t *value)
{
	int idx = pcieDumpRegIndex(off);

	/* Callers pass table offsets only. */
	if (!w->have[idx])
		return (false);
	*value = w->val[idx];
	return (true);
}

/* Append a formatted line to out[*used]; *used keeps counting past len. */
static void
put(char *out, size_t len, size_t *used, const char *fmt, ...)
	__attribute__((format(printf, 4, 5)));

static void
put(char *out, size_t len, size_t *used, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(out != NULL && *used < len ? out + *used : NULL,
	    *used < len ? len - *used : 0, fmt, ap);
	va_end(ap);
	*used += (size_t)n;
}

/* Inbound window size from the 5-bit field, in bytes; 0 if not a size. */
static uint64_t
inboundBytes(unsigned enc)
{

	if (enc >= 0x1c)
		return (0x1000ull << (enc - 0x1c));
	if (enc >= 1 && enc <= 21)
		return (1ull << (enc + 15));
	return (0);
}

static void
putSize(char *out, size_t len, size_t *used, uint64_t bytes)
{

	if (bytes >= (1ull << 30))
		put(out, len, used, "%ju GiB", (uintmax_t)(bytes >> 30));
	else if (bytes >= (1ull << 20))
		put(out, len, used, "%ju MiB", (uintmax_t)(bytes >> 20));
	else
		put(out, len, used, "%ju KiB", (uintmax_t)(bytes >> 10));
}

static void
decodeLink(const struct pcieDumpWords *w, char *out, size_t len, size_t *used)
{
	uint32_t st, v;
	bool up;

	if (!word(w, PCIEDUMP_PCIE_STATUS, &st)) {
		put(out, len, used, "link: unknown (status register not read)\n");
		return;
	}
	up = (st & (PCIEDUMP_ST_PHYLINKUP | PCIEDUMP_ST_DL_ACTIVE)) != 0;
	put(out, len, used, "link: %s\n", up ? "up" : "down");
	put(out, len, used, "phyLinkUp: %s\n",
	    (st & PCIEDUMP_ST_PHYLINKUP) != 0 ? "yes" : "no");
	put(out, len, used, "dataLinkActive: %s\n",
	    (st & PCIEDUMP_ST_DL_ACTIVE) != 0 ? "yes" : "no");
	put(out, len, used, "inL23: %s\n",
	    (st & PCIEDUMP_ST_IN_L23) != 0 ? "yes" : "no");
	if (word(w, PCIEDUMP_PCIE_CTRL, &v)) {
		put(out, len, used, "perst: %s\n",
		    (v & ST_PERSTB) != 0 ? "released" : "asserted");
		put(out, len, used, "l23Request: %s\n",
		    (v & ST_L23_REQUEST) != 0 ? "yes" : "no");
	}
	if (word(w, PCIEDUMP_HARD_DEBUG, &v))
		put(out, len, used, "serdes: %s\n",
		    (v & HD_SERDES_IDDQ) != 0 ? "powered down" : "powered");
	if (word(w, PCIEDUMP_LINK_CAP, &v)) {
		put(out, len, used, "speedMax: %s\n",
		    pcieDumpSpeedName(v & 0xf));
		put(out, len, used, "widthMax: x%u\n", (v >> 4) & 0x3f);
	}
	if (word(w, PCIEDUMP_LINK_CTL2, &v))
		put(out, len, used, "speedTarget: %s\n",
		    pcieDumpSpeedName(v & 0xf));
	if (word(w, PCIEDUMP_LINK_STATUS, &v)) {
		put(out, len, used, "speedNow: %s\n",
		    pcieDumpSpeedName(v & 0xf));
		put(out, len, used, "widthNow: x%u\n", (v >> 4) & 0x3f);
	} else if (up) {
		put(out, len, used, "speedNow: unknown (not read)\n");
	} else {
		put(out, len, used, "speedNow: none (link down)\n");
	}
	if (word(w, PCIEDUMP_RC_ASPM, &v))
		put(out, len, used, "aspmSupport: L0s %s, L1 %s\n",
		    ((v >> ASPM_SHIFT) & 1) != 0 ? "yes" : "no",
		    ((v >> (ASPM_SHIFT + 1)) & 1) != 0 ? "yes" : "no");
}

/* One outbound window; i is 0 or 1. */
static void
decodeWindow(const struct pcieDumpWords *w, int i, char *out, size_t len,
    size_t *used)
{
	uint32_t bl, bh, lh;
	uint64_t base, limit;

	if (!word(w, PCIEDUMP_WIN0_BL + 4 * i, &bl) ||
	    !word(w, PCIEDUMP_WIN0_BASE_HI + 8 * i, &bh) ||
	    !word(w, PCIEDUMP_WIN0_LIMIT_HI + 8 * i, &lh)) {
		put(out, len, used, "outbound%d: unknown (not read)\n", i);
		return;
	}
	base = ((uint64_t)((bh & 0xff) << 12 | ((bl >> 4) & 0xfff))) << 20;
	limit = (((uint64_t)((lh & 0xff) << 12 | ((bl >> 20) & 0xfff))) << 20) |
	    0xfffffu;
	if (base == 0 && limit == 0xfffffu)
		put(out, len, used, "outbound%d: not programmed\n", i);
	else
		put(out, len, used, "outbound%d: cpu 0x%jx - 0x%jx\n", i,
		    (uintmax_t)base, (uintmax_t)limit);
}

static void
decodeWindows(const struct pcieDumpWords *w, char *out, size_t len,
    size_t *used)
{
	uint32_t v;
	unsigned enc;
	uint64_t bytes;

	if (!word(w, PCIEDUMP_MISC_CTRL, &v)) {
		put(out, len, used, "inbound0Size: unknown (not read)\n");
	} else {
		enc = (v >> SCB_SIZE_SHIFT) & SCB_SIZE_MASK;
		bytes = inboundBytes(enc);
		if (bytes == 0) {
			put(out, len, used, "inbound0Size: encoding 0x%x, not a size\n", enc);
		} else {
			put(out, len, used, "inbound0Size: ");
			putSize(out, len, used, bytes);
			put(out, len, used, "\n");
		}
	}
	decodeWindow(w, 0, out, len, used);
	decodeWindow(w, 1, out, len, used);
}

size_t
pcieDumpDecode(int ctrl, const struct pcieDumpWords *w, char *out, size_t len)
{
	size_t used = 0;

	if (len > 0)
		out[0] = '\0';
	put(out, len, &used, "controller: %s (PCIe%d, block at 0x%jx)\n",
	    ctrl == PCIEDUMP_CTRL_RP1 ? "RP1" : "external connector", ctrl,
	    (uintmax_t)PCIEDUMP_CTRL_BASE(ctrl));
	decodeLink(w, out, len, &used);
	decodeWindows(w, out, len, &used);
	put(out, len, &used, "unknown, not printed: interrupt status and "
	    "mask (the firmware only writes MASK_SET and MASK_CLR of the "
	    "interrupt block at 0x4400; no status register is named), the "
	    "bus-side base of each outbound window and the base of each "
	    "inbound window (written, never read, by the firmware), "
	    "outbound windows 2 and 3\n");
	return (used);
}
