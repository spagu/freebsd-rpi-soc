#!/bin/sh
# Cases of tools/lib-stats.sh (readings, sampling, statistics), run through
# runAdhoc of lib.sh.  Sourced by test_tools.sh.

case_lib_celsius() {
	runAdhoc <<'EOT'
toCelsius 52.3C
toCelsius 52.3
toCelsius 52300
toCelsius -12500
toCelsius " 45c"
toCelsius garbage || echo BAD
toCelsius "" || echo EMPTY
toolFinish
EOT
	expectOut '^52.300$'
	expectOut '^-12.500$'
	expectOut '^45.000$'
	expectOut '^BAD$'
	expectOut '^EMPTY$'
}

case_lib_read_helpers() {
	setOid a.temp "48.5C"
	setOid a.num "3000 rpm"
	setOid a.bad "n/a"
	runAdhoc <<'EOT'
readCelsius a.temp
readCelsius a.missing || echo NOTEMP
readNumber a.num
readNumber a.bad || echo NOTNUM
readNumber a.missing || echo NONUM
toolFinish
EOT
	expectOut '^48.500$'
	expectOut '^NOTEMP$'
	expectOut '^3000$'
	expectOut '^NOTNUM$'
	expectOut '^NONUM$'
}

case_lib_samples_and_stats() {
	setSeq a.x 1 2 FAIL 4
	setSeq a.y 2 4 6 8
	runAdhoc <<'EOT'
fx() { readNumber a.x; }
fy() { readNumber a.y; }
collectSamples 4 0 "$rpisocTmp/rows" fx fy
echo "errors=$rpisocSampleErrors"
cat "$rpisocTmp/rows"
pairStats <"$rpisocTmp/rows"
awk '{print $1}' "$rpisocTmp/rows" | statSummary
statSummary </dev/null
pairStats </dev/null
printf '1 1\n2 1\n3 1\n' | pairStats
line=$(pairStats <"$rpisocTmp/rows")
statField corr "$line"
statField dMean "$line"
statField nope "$line"
toolFinish
EOT
	expectOut '^errors=1$'
	expectOut '^n=3 dMin=-2.000 dMax=-1.000 dMean=-1.667 dMaxAbs=2.000 corr=0.982$'
	expectOut '^n=3 min=1.000 max=4.000 mean=2.333$'
	expectOut '^n=0 min=na max=na mean=na$'
	expectOut '^n=0 dMin=na dMax=na dMean=na dMaxAbs=na corr=na$'
	expectOut '^n=3 dMin=0.000 dMax=2.000 dMean=1.000 dMaxAbs=2.000 corr=na$'
}

case_lib_pearson_exact() {
	runAdhoc <<'EOT'
printf '1 2\n2 4\n3 6\n4 8\n' | pairStats
printf '1 8\n2 6\n3 4\n4 2\n' | pairStats
toolFinish
EOT
	expectOut 'corr=1.000$'
	expectOut 'corr=-1.000$'
}
