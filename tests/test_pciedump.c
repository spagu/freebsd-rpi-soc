/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/pciedump_regs.c and tools/pciedump_decode.c. */

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "pciedump_decode.h"

/* Words of a controller with the link up at 5 GT/s x1, the RP1 case. */
static const char upText[] =
    "0xb8=0x00000042 0xbe=0x0012 0xdc=0x0002 0x4dc=0x00000800 "
    "0x4008=0xa8001000 0x4064=0x00000004 0x4068=0x00000030 "
    "0x4070=0x1ff01ff0 0x4074=0x0010fff0 0x4080=0x00000001 "
    "0x4084=0x00000001 0x4088=0x00000010 0x408c=0x00000010 "
    "0x4304=0x00000002";

static void
testBoard(void)
{

	CHECK(pcieDumpBoardOk("Raspberry Pi 5 Model B"));
	CHECK(!pcieDumpBoardOk("Raspberry Pi 4 Model B"));
	CHECK(!pcieDumpBoardOk("Raspberry Pi 5 Model B "));
	CHECK(!pcieDumpBoardOk(""));
	CHECK(!pcieDumpBoardOk(NULL));
}

static void
testTable(void)
{
	size_t i;

	CHECK(pcieDumpNRegs <= PCIEDUMP_MAXREG);
	CHECK(pcieDumpRegIndex(PCIEDUMP_PCIE_STATUS) >= 0);
	CHECK(pcieDumpRegIndex(0x4410) == -1);	/* intr2 mask set: never read */
	CHECK(pcieDumpRegIndex(0x4400) == -1);	/* intr2 status: not named */
	CHECK(pcieDumpRegIndex(0) == -1);
	for (i = 0; i < pcieDumpNRegs; i++) {
		CHECK(pcieDumpRegs[i].width == 2 || pcieDumpRegs[i].width == 4);
		CHECK(pcieDumpRegs[i].off % pcieDumpRegs[i].width == 0);
		CHECK(pcieDumpRegs[i].off < 0x8000);	/* before the ECAM data */
		CHECK(pcieDumpRegIndex(pcieDumpRegs[i].off) == (int)i);
	}
	CHECK(pcieDumpRegs[pcieDumpRegIndex(PCIEDUMP_LINK_STATUS)].needLink);
	CHECK(!pcieDumpRegs[pcieDumpRegIndex(PCIEDUMP_PCIE_STATUS)].needLink);
	CHECK(PCIEDUMP_CTRL_BASE(0) == 0x1000100000ull);
	CHECK(PCIEDUMP_CTRL_BASE(PCIEDUMP_CTRL_EXT) == 0x1000110000ull);
	CHECK(PCIEDUMP_CTRL_BASE(PCIEDUMP_CTRL_RP1) == 0x1000120000ull);
}

static void
testParse(void)
{
	struct pcieDumpWords w;
	int idx;

	CHECK(pcieDumpParse(upText, &w) == 0);
	idx = pcieDumpRegIndex(PCIEDUMP_PCIE_STATUS);
	CHECK(w.have[idx] && w.val[idx] == 0x30);
	idx = pcieDumpRegIndex(PCIEDUMP_LINK_STATUS);
	CHECK(w.have[idx] && w.val[idx] == 0x12);
	/* "-" is a register not read; a trailing newline is fine. */
	CHECK(pcieDumpParse("0xbe=- 0x4068=0x0\n", &w) == 0);
	CHECK(!w.have[pcieDumpRegIndex(PCIEDUMP_LINK_STATUS)]);
	CHECK(w.have[pcieDumpRegIndex(PCIEDUMP_PCIE_STATUS)]);
	CHECK(pcieDumpParse("0x4068=0x1", &w) == 0);
	CHECK(pcieDumpParse("  0x4068=0x1  ", &w) == 0);
	CHECK(pcieDumpParse("", &w) == EINVAL);
	CHECK(pcieDumpParse("   ", &w) == EINVAL);
	CHECK(pcieDumpParse("4068=0x1", &w) == EINVAL);
	CHECK(pcieDumpParse("0x=0x1", &w) == EINVAL);
	CHECK(pcieDumpParse("0y4068=0x1", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4068=0xg", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4068", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4068=1", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4068=0x", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4068=0x1x", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4068=-x", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4410=0x1", &w) == EINVAL);	/* not in the table */
	CHECK(pcieDumpParse("0x100004068=0x1", &w) == EINVAL);
	CHECK(pcieDumpParse("0xbe=0x10000", &w) == EINVAL);	/* too wide */
	CHECK(pcieDumpParse("0x4068=0x100000000", &w) == EINVAL);
	CHECK(pcieDumpParse("0x4068=0xfffffffffffffffffff", &w) == EINVAL);
	CHECK(pcieDumpParse("0xfffffffffffffffffff=0x1", &w) == EINVAL);
}

static void
testSpeed(void)
{

	CHECK(strcmp(pcieDumpSpeedName(1), "2.5 GT/s") == 0);
	CHECK(strcmp(pcieDumpSpeedName(2), "5 GT/s") == 0);
	CHECK(strcmp(pcieDumpSpeedName(3), "8 GT/s") == 0);
	CHECK(strcmp(pcieDumpSpeedName(4), "16 GT/s") == 0);
	CHECK(strcmp(pcieDumpSpeedName(5), "32 GT/s") == 0);
	CHECK(strcmp(pcieDumpSpeedName(0), "code 0") == 0);
	CHECK(strcmp(pcieDumpSpeedName(9), "code 9") == 0);
}

/* Parse `text`, decode it for `ctrl` into a roomy buffer. */
static const char *
decode(int ctrl, const char *text)
{
	static char out[4096];
	struct pcieDumpWords w;

	CHECK(pcieDumpParse(text, &w) == 0);
	pcieDumpDecode(ctrl, &w, out, sizeof(out));
	return (out);
}

static void
testDecodeUp(void)
{
	const char *out = decode(PCIEDUMP_CTRL_RP1, upText);

	CHECK(strstr(out, "controller: RP1 (PCIe2, block at 0x1000120000)\n"));
	CHECK(strstr(out, "link: up\n"));
	CHECK(strstr(out, "phyLinkUp: yes\n"));
	CHECK(strstr(out, "dataLinkActive: yes\n"));
	CHECK(strstr(out, "inL23: no\n"));
	CHECK(strstr(out, "perst: released\n"));
	CHECK(strstr(out, "l23Request: no\n"));
	CHECK(strstr(out, "serdes: powered\n"));
	CHECK(strstr(out, "speedMax: 5 GT/s\n"));
	CHECK(strstr(out, "widthMax: x4\n"));
	CHECK(strstr(out, "speedTarget: 5 GT/s\n"));
	CHECK(strstr(out, "speedNow: 5 GT/s\n"));
	CHECK(strstr(out, "widthNow: x1\n"));
	CHECK(strstr(out, "aspmSupport: L0s no, L1 yes\n"));
	out = decode(PCIEDUMP_CTRL_RP1, "0x4068=0x30 0x4dc=0x400");
	CHECK(strstr(out, "aspmSupport: L0s yes, L1 no\n"));
	out = decode(PCIEDUMP_CTRL_RP1, upText);
	CHECK(strstr(out, "inbound0Size: 64 GiB\n"));
	/* window 0: MB 1 << 12 | 0x1ff at both ends; window 1 base 0x100 MB */
	CHECK(strstr(out, "outbound0: cpu 0x11ff00000 - 0x11fffffff\n"));
	CHECK(strstr(out, "outbound1: cpu 0x10000000000 - 0x100ffffffff\n") == NULL);
	CHECK(strstr(out, "outbound1: cpu "));
	CHECK(strstr(out, "unknown, not printed: interrupt status and mask"));
}

static void
testDecodeDown(void)
{
	const char *out;

	out = decode(PCIEDUMP_CTRL_EXT,
	    "0xb8=0x12 0xbe=- 0xdc=0x1 0x4dc=0xc00 0x4008=0x0 0x4064=0x1 "
	    "0x4068=0x40 0x4070=0x0 0x4074=0x0 0x4080=0x0 0x4084=0x0 0x4088=0x0 "
	    "0x408c=0x0 0x4304=0x08000000");
	CHECK(strstr(out, "controller: external connector (PCIe1, block at "
	    "0x1000110000)\n"));
	CHECK(strstr(out, "link: down\n"));
	CHECK(strstr(out, "phyLinkUp: no\n"));
	CHECK(strstr(out, "inL23: yes\n"));
	CHECK(strstr(out, "widthMax: x1\n"));
	CHECK(strstr(out, "perst: asserted\n"));
	CHECK(strstr(out, "l23Request: yes\n"));
	CHECK(strstr(out, "serdes: powered down\n"));
	CHECK(strstr(out, "speedTarget: 2.5 GT/s\n"));
	CHECK(strstr(out, "speedNow: none (link down)\n"));
	CHECK(strstr(out, "widthNow") == NULL);
	CHECK(strstr(out, "aspmSupport: L0s yes, L1 yes\n"));
	CHECK(strstr(out, "inbound0Size: encoding 0x0, not a size\n"));
	CHECK(strstr(out, "outbound0: not programmed\n"));
	CHECK(strstr(out, "outbound1: not programmed\n"));

	/* link up by the data link bit alone, status register not read */
	out = decode(PCIEDUMP_CTRL_RP1, "0x4068=0x20 0xbe=-");
	CHECK(strstr(out, "link: up\n"));
	CHECK(strstr(out, "phyLinkUp: no\n"));
	CHECK(strstr(out, "speedNow: unknown (not read)\n"));
	CHECK(strstr(out, "inbound0Size: unknown (not read)\n"));
	CHECK(strstr(out, "outbound0: unknown (not read)\n"));
	CHECK(strstr(out, "perst:") == NULL);
	CHECK(strstr(out, "serdes:") == NULL);
	CHECK(strstr(out, "speedMax:") == NULL);
	CHECK(strstr(out, "aspmSupport:") == NULL);

	/* no status word at all */
	out = decode(PCIEDUMP_CTRL_RP1, "0xb8=0x2");
	CHECK(strstr(out, "link: unknown (status register not read)\n"));
	CHECK(strstr(out, "phyLinkUp") == NULL);
}

static void
testInbound(void)
{
	char text[128];
	const char *out;
	static const struct { unsigned enc; const char *want; } cases[] = {
		{ 0x1c, "inbound0Size: 4 KiB\n" },
		{ 0x1f, "inbound0Size: 32 KiB\n" },
		{ 1, "inbound0Size: 64 KiB\n" },
		{ 5, "inbound0Size: 1 MiB\n" },
		{ 16, "inbound0Size: 2 GiB\n" },
		{ 21, "inbound0Size: 64 GiB\n" },
		{ 22, "inbound0Size: encoding 0x16, not a size\n" },
		{ 0x1b, "inbound0Size: encoding 0x1b, not a size\n" },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		snprintf(text, sizeof(text), "0x4068=0x30 0x4008=0x%x",
		    cases[i].enc << 27);
		out = decode(PCIEDUMP_CTRL_EXT, text);
		CHECK(strstr(out, cases[i].want) != NULL);
	}
}

static void
testWindows(void)
{
	const char *out;

	/*
	 * 0x1b00000000 to 0x1b0fffffff is MB 0x1b000 to 0x1b0ff: the high
	 * byte 0x1b goes to the HI registers, the low 12 bits 0x000 and
	 * 0x0ff to bits 15:4 and 31:20 of the base/limit word.
	 */
	out = decode(PCIEDUMP_CTRL_EXT,
	    "0x4068=0x30 0x4070=0x0ff00000 0x4080=0x1b 0x4084=0x1b");
	CHECK(strstr(out, "outbound0: cpu 0x1b00000000 - 0x1b0fffffff\n"));
	/* base 0 with a real limit is a range, not "not programmed" */
	out = decode(PCIEDUMP_CTRL_EXT,
	    "0x4068=0x30 0x4070=0x00100000 0x4080=0x0 0x4084=0x0");
	CHECK(strstr(out, "outbound0: cpu 0x0 - 0x1fffff\n"));
	/* a window needs all three of its words */
	out = decode(PCIEDUMP_CTRL_EXT,
	    "0x4068=0x30 0x4070=0x0ff00000 0x4080=0x1b");
	CHECK(strstr(out, "outbound0: unknown (not read)\n"));
	out = decode(PCIEDUMP_CTRL_EXT,
	    "0x4068=0x30 0x4070=0x0ff00000 0x4084=0x1b");
	CHECK(strstr(out, "outbound0: unknown (not read)\n"));
}

static void
testTruncate(void)
{
	struct pcieDumpWords w;
	char small[40];
	size_t need, full;

	CHECK(pcieDumpParse(upText, &w) == 0);
	need = pcieDumpDecode(PCIEDUMP_CTRL_RP1, &w, small, sizeof(small));
	CHECK(need > sizeof(small));
	CHECK(strlen(small) < sizeof(small));
	CHECK(strncmp(small, "controller: RP1", 15) == 0);
	full = pcieDumpDecode(PCIEDUMP_CTRL_RP1, &w, NULL, 0);
	CHECK(full == need);
	full = pcieDumpDecode(PCIEDUMP_CTRL_RP1, &w, small, 0);
	CHECK(full == need);
}

int
main(void)
{

	testBoard();
	testTable();
	testParse();
	testSpeed();
	testDecodeUp();
	testDecodeDown();
	testInbound();
	testWindows();
	testTruncate();
	return (CHECK_DONE("test_pciedump"));
}
