/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * vcprop gencmd without the device.  See vcprop_gencmd.h.
 */

#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include "vcprop_gencmd.h"
#include "vcprop_throttled.h"

/* One allowed command verb and the arguments it takes. */
struct vcpropGencmdForm {
	const char		*verb;
	const char *const	*args;	/* NULL: any name */
	bool			bare;	/* allowed without an argument */
};

static const char *const noArgs[] = { NULL };
static const char *const pmicArg[] = { "pmic", NULL };
static const char *const voltArgs[] =
    { "core", "sdram_c", "sdram_i", "sdram_p", NULL };
static const char *const configArgs[] = { "int", "str", NULL };

static const struct vcpropGencmdForm vcpropGencmdForms[] = {
	{ "get_throttled",	noArgs,		true },
	{ "measure_temp",	pmicArg,	true },
	{ "pmic_read_adc",	NULL,		true },
	{ "measure_volts",	voltArgs,	true },
	{ "measure_clock",	NULL,		false },
	{ "get_config",		configArgs,	false },
	{ "version",		noArgs,		true },
};

#define	VCPROP_GENCMD_NFORMS \
	(sizeof(vcpropGencmdForms) / sizeof(vcpropGencmdForms[0]))

/* A name: one or more of [A-Za-z0-9_], nothing else. */
static bool
vcpropGencmdIsName(const char *s)
{
	const char *p;

	if (*s == '\0')
		return (false);
	for (p = s; *p != '\0'; p++)
		if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
		    (*p >= '0' && *p <= '9') || *p == '_'))
			return (false);
	return (true);
}

static bool
vcpropGencmdArgOk(const struct vcpropGencmdForm *form, const char *arg)
{
	const char *const *a;

	if (form->args == NULL)
		return (vcpropGencmdIsName(arg));
	for (a = form->args; *a != NULL; a++)
		if (strcmp(*a, arg) == 0)
			return (true);
	return (false);
}

int
vcpropGencmdCheck(const char *cmd)
{
	const struct vcpropGencmdForm *form;
	const char *space;
	size_t i, verbLen;

	if (strlen(cmd) > VCPROP_GENCMD_CMD_MAX)
		return (E2BIG);
	space = strchr(cmd, ' ');
	verbLen = space != NULL ? (size_t)(space - cmd) : strlen(cmd);
	for (i = 0; i < VCPROP_GENCMD_NFORMS; i++) {
		form = &vcpropGencmdForms[i];
		if (strlen(form->verb) != verbLen ||
		    strncmp(form->verb, cmd, verbLen) != 0)
			continue;
		if (space == NULL)
			return (form->bare ? 0 : EINVAL);
		return (vcpropGencmdArgOk(form, space + 1) ? 0 : EINVAL);
	}
	return (EINVAL);
}

size_t
vcpropGencmdBuild(uint32_t *buf, size_t capWords, const char *cmd)
{
	size_t reqLen;

	if (buf == NULL || capWords < VCPROP_GENCMD_MSG_WORDS)
		return (0);
	reqLen = rpisocGencmdValBuild(&buf[RPIFREQ_HDR_WORDS],
	    RPISOC_GENCMD_VAL_WORDS, cmd);
	if (reqLen == 0)
		return (0);
	memset(buf, 0, RPIFREQ_HDR_WORDS * sizeof(uint32_t));
	buf[0] = VCPROP_GENCMD_MSG_WORDS * sizeof(uint32_t);
	buf[1] = RPIFREQ_CODE_REQUEST;
	buf[2] = RPISOC_GENCMD_TAG;
	buf[3] = RPISOC_GENCMD_VAL_BYTES;
	buf[4] = (uint32_t)reqLen;
	/* The end tag after the value buffer. */
	buf[VCPROP_GENCMD_MSG_WORDS - 1] = 0;
	return (VCPROP_GENCMD_MSG_WORDS * sizeof(uint32_t));
}

int
vcpropGencmdDecode(const uint32_t *buf, size_t capWords,
    struct rpisocGencmdReply *rp)
{
	const uint32_t minBytes = (RPIFREQ_HDR_WORDS + 1) * sizeof(uint32_t);

	if (capWords < RPIFREQ_HDR_WORDS + 1 ||
	    buf[0] % sizeof(uint32_t) != 0 || buf[0] < minBytes ||
	    buf[0] > capWords * sizeof(uint32_t) || buf[3] > buf[0] - minBytes ||
	    buf[3] < sizeof(uint32_t) || buf[3] > RPISOC_GENCMD_VAL_BYTES)
		return (EINVAL);
	if (buf[1] != RPIFREQ_CODE_RESPONSE_OK)
		return (EIO);
	if (buf[2] != RPISOC_GENCMD_TAG)
		return (EPROTO);
	return (rpisocGencmdValDecode(&buf[RPIFREQ_HDR_WORDS], buf[3], rp));
}

/* The command from the words, joined by spaces; 0 or E2BIG. */
static int
vcpropGencmdJoin(int argc, char *const argv[], char *cmd, size_t cmdLen)
{
	size_t used = 0, n, sep;
	int i;

	for (i = 0; i < argc; i++) {
		sep = i > 0 ? 1 : 0;
		n = strlen(argv[i]);
		if (sep + n >= cmdLen - used)
			return (E2BIG);
		if (sep != 0)
			cmd[used++] = ' ';
		memcpy(cmd + used, argv[i], n);
		used += n;
	}
	cmd[used] = '\0';
	return (0);
}

static int
vcpropGencmdUsage(FILE *err)
{

	fprintf(err, "usage: vcprop gencmd command\n"
	    "command, read-only forms only:\n"
	    "  get_throttled\n"
	    "  measure_temp [pmic]\n"
	    "  pmic_read_adc [name]\n"
	    "  measure_volts [core|sdram_c|sdram_i|sdram_p]\n"
	    "  measure_clock name\n"
	    "  get_config int | get_config str\n"
	    "  version\n"
	    "sends tag 0x%08x; exit 0 a reply, 3 EIO from the device\n",
	    RPISOC_GENCMD_TAG);
	return (2);
}

/* get_throttled: the answer as named flags, after the raw text. */
static void
vcpropGencmdThrottled(const struct rpisocGencmdReply *rp, FILE *out,
    FILE *err)
{
	char line[128];
	uint32_t bits;

	if (rpisocThrottledParse(rp->text, &bits) != 0) {
		fprintf(err, "vcprop: get_throttled answer not "
		    "\"throttled=0x...\"\n");
		return;
	}
	/* Cannot fail: the longest line is under 100 bytes. */
	(void)vcpropThrottledFormat(bits, 0, line, sizeof(line));
	fprintf(out, "%s\n", line);
	(void)vcpropThrottledFormat(bits, 1, line, sizeof(line));
	fprintf(out, "%s\n", line);
}

int
vcpropGencmdRun(int argc, char *const argv[], FILE *out, FILE *err,
    vcpropXfer *xfer, void *ctx)
{
	uint32_t buf[VCPROP_GENCMD_MSG_WORDS];
	char cmd[VCPROP_GENCMD_CMD_MAX + 1];
	struct rpisocGencmdReply rp;
	size_t textLen;
	int error;

	if (argc < 1)
		return (vcpropGencmdUsage(err));
	error = vcpropGencmdJoin(argc, argv, cmd, sizeof(cmd));
	if (error == 0)
		error = vcpropGencmdCheck(cmd);
	if (error != 0) {
		fprintf(err, "vcprop: gencmd: %s\n", error == E2BIG ?
		    "command too long" : "not a read-only command");
		return (vcpropGencmdUsage(err));
	}
	/* Cannot fail: the command is at most VCPROP_GENCMD_CMD_MAX bytes. */
	(void)vcpropGencmdBuild(buf, VCPROP_GENCMD_MSG_WORDS, cmd);
	if ((error = xfer(ctx, buf)) != 0) {
		if (error == EIO) {
			fprintf(err, "vcprop: gencmd tag 0x%08x: EIO, the "
			    "firmware did not answer it (see dmesg)\n",
			    RPISOC_GENCMD_TAG);
			return (3);
		}
		fprintf(err, "vcprop: gencmd tag 0x%08x: %s\n",
		    RPISOC_GENCMD_TAG, strerror(error));
		return (1);
	}
	if ((error = vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS,
	    &rp)) != 0) {
		fprintf(err, "vcprop: gencmd reply: %s\n", error == EIO ?
		    "code is not success" : error == EPROTO ?
		    "tag differs" : "sizes do not fit the buffer");
		return (1);
	}
	textLen = strlen(rp.text);
	fprintf(out, "%s%s", rp.text,
	    textLen > 0 && rp.text[textLen - 1] != '\n' ? "\n" : "");
	fprintf(out, "status=0x%08x\n", rp.status);
	if (rp.truncated)
		fprintf(err, "vcprop: gencmd answer has no NUL, cut at the "
		    "value buffer\n");
	if (strcmp(cmd, "get_throttled") == 0)
		vcpropGencmdThrottled(&rp, out, err);
	return (0);
}
