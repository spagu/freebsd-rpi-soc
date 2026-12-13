/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* The mirror loop and its report; see softwire_mirror.h. */

#include "softwire_mirror.h"
#include "softwire_text.h"

static void
softwireMirrorFollow(struct softwirePull *p, unsigned int dst,
    unsigned int level)
{

	softwirePullSet(p, dst,
	    level != 0 ? SOFTWIRE_PULL_UP : SOFTWIRE_PULL_DOWN);
}

void
softwireMirrorRun(struct softwirePull *p, unsigned int src,
    unsigned int dst, uint64_t durationNs, const struct softwireClock *clock,
    struct softwireMirrorStat *stat)
{
	uint64_t start, t0, t1, dt;
	unsigned int level, last;
	bool moved;

	stat->loops = 0;
	stat->changes = 0;
	stat->worstNs = 0;
	stat->sumNs = 0;
	stat->changeWorstNs = 0;
	last = softwireLevel(p, src);
	softwireMirrorFollow(p, dst, last);
	clock->ready(clock->arg);
	start = clock->now(clock->arg);
	while (clock->stop(clock->arg) == 0) {
		t0 = clock->now(clock->arg);
		if (t0 - start >= durationNs)
			break;
		level = softwireLevel(p, src);
		moved = level != last;
		if (moved) {
			softwireMirrorFollow(p, dst, level);
			last = level;
			stat->changes++;
		}
		t1 = clock->now(clock->arg);
		dt = t1 - t0;
		stat->loops++;
		stat->sumNs += dt;
		if (dt > stat->worstNs)
			stat->worstNs = dt;
		if (moved && dt > stat->changeWorstNs)
			stat->changeWorstNs = dt;
	}
}

void
softwireMirrorFormat(const struct softwireMirrorStat *stat, char *buf,
    size_t len)
{
	struct softwireText t;

	softwireTextInit(&t, buf, len);
	softwireTextStr(&t, "changes=");
	softwireTextNum(&t, stat->changes);
	softwireTextStr(&t, " loops=");
	softwireTextNum(&t, stat->loops);
	softwireTextStr(&t, " worstNs=");
	softwireTextNum(&t, stat->worstNs);
	softwireTextStr(&t, " meanNs=");
	softwireTextNum(&t, stat->loops != 0 ? stat->sumNs / stat->loops : 0);
	softwireTextStr(&t, " changeWorstNs=");
	softwireTextNum(&t, stat->changeWorstNs);
}
