/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * pciedump [-c 1|2]
 *
 * Prints the state of the Pi 5's BCM2712 PCIe host controllers: link
 * state and speed, address windows, and what is not known.  The register
 * words come from the test-only module tools/pciepeek (hw.pciepeek.rc1,
 * hw.pciepeek.rc2), which maps the block as device memory and reads only
 * registers the board's firmware reads itself.  Nothing here writes a
 * register or a sysctl, and the tool never opens /dev/mem: FreeBSD maps
 * it as ordinary cached memory on arm64 (see docs/background.md).  The
 * decoding is in pciedump_decode.c.  It refuses to run on any board but
 * the Pi 5.  Exit 0 done, 1 error, 2 usage, 3 not a Pi 5.
 */

#include <sys/types.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <kenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "pciedump_decode.h"

static int
usage(void)
{

	fprintf(stderr, "usage: pciedump [-c 1|2]\n"
	    "  1: external connector, 2: RP1; default both\n");
	return (2);
}

/* Print one controller; 0 done, 1 error. */
static int
dumpOne(int ctrl)
{
	struct pcieDumpWords words;
	char name[32], text[512], out[2048];
	size_t len = sizeof(text) - 1;

	snprintf(name, sizeof(name), "hw.pciepeek.rc%d", ctrl);
	if (sysctlbyname(name, text, &len, NULL, 0) != 0) {
		fprintf(stderr, "pciedump: %s: %s%s\n", name, strerror(errno),
		    errno == ENOENT ? " (kldload tools/pciepeek/pciepeek.ko; "
		    "the controller may also be switched off in the firmware)" :
		    "");
		return (1);
	}
	text[len] = '\0';
	if (pcieDumpParse(text, &words) != 0) {
		fprintf(stderr, "pciedump: %s: unreadable: %s\n", name, text);
		return (1);
	}
	pcieDumpDecode(ctrl, &words, out, sizeof(out));
	fputs(out, stdout);
	return (0);
}

int
main(int argc, char **argv)
{
	char product[128];
	int ch, ctrl = 0, rc = 0, ctrls[2] = { PCIEDUMP_CTRL_EXT,
	    PCIEDUMP_CTRL_RP1 };
	size_t i;

	while ((ch = getopt(argc, argv, "c:")) != -1) {
		if (ch != 'c' || (strcmp(optarg, "1") != 0 &&
		    strcmp(optarg, "2") != 0))
			return (usage());
		ctrl = atoi(optarg);
	}
	if (argc != optind)
		return (usage());
	if (kenv(KENV_GET, "smbios.system.product", product,
	    sizeof(product)) < 0 || !pcieDumpBoardOk(product)) {
		fprintf(stderr, "pciedump: only on the Raspberry Pi 5 "
		    "Model B\n");
		return (3);
	}
	for (i = 0; i < 2; i++) {
		if (ctrl != 0 && ctrl != ctrls[i])
			continue;
		if (dumpOne(ctrls[i]) != 0)
			rc = 1;
	}
	return (rc);
}
