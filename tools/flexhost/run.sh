#!/usr/bin/env bash
# Every scenario of flexhost (see main.c), each against a mock FlexRadio of
# its own (tools/mock_flex.py) -- the radio's faults are the scenario's -- and
# a client of its own: radio_start() runs once in a firmware's life.
set -u
cd "$(dirname "$0")"
LOGS=${FLEXHOST_LOGS:-logs}
mkdir -p "$LOGS"
port=${FLEXHOST_PORT:-28990}
fails=0

run() {                                  # run <scenario> "<the mock's options>" [heard]
    local name=$1 opts=$2 disc=
    port=$((port + 1))
    # heard: the mock announces itself, as a radio does on the LAN, to a port
    # of the knob's own -- its model, for the radio's own bands (GitHub #52).
    if [ "${3:-}" = heard ]; then
        disc=$((port + 1000))
        opts="$opts --announce --to-port $disc"
    fi
    # shellcheck disable=SC2086
    PYTHONDONTWRITEBYTECODE=1 python3 ../mock_flex.py --port $port $opts > "$LOGS/$name.mock.log" 2>&1 &
    local mock=$!
    for _ in $(seq 50); do
        (exec 3<>/dev/tcp/127.0.0.1/$port) 2>/dev/null && break
        sleep 0.1
    done
    if FLEXHOST_DISC_PORT=$disc ASAN_OPTIONS=detect_leaks=0 timeout 60 \
           ./flexhost "$name" $port "$LOGS/$name.mock.log" > "$LOGS/$name.log" 2>&1; then
        echo "PASS  $name"
    else
        echo "FAIL  $name -- $LOGS/$name.log, $LOGS/$name.mock.log"
        grep '^FAIL' "$LOGS/$name.log" | sed 's/^/      /'
        fails=$((fails + 1))
    fi
    kill $mock 2>/dev/null
    wait $mock 2>/dev/null
}

run basic     ""
run refuse    "--refuse-apply"
run airrefuse "--refuse-apply --air-on-apply"
run change    "--change-after 6"
run other     ""
run micpref   ""
run micdrop   "--drop-after 6"
run micbound  "--station"
run micair    "--air-on-connect 3"
run micold    "--fw-version 3.4.24.0"
run micnover  "--fw-version silent"
run micstatus "--profile-status"
run micbadkept ""
# The radio's own bands beyond HF and 6 m: synthetic transverters, each with
# the mock's own edges (idx:name:rf:if:lo-hi[:flags], MHz).
XV1296="--xvtr 0:1296:1296:28:1296-1300"
XV10G="--xvtr 1:10G:10368:144:10368-10370"
run xvtr6700  "--model FLEX-6700 $XV1296 $XV10G --xvtr 2:432:432:28:432-434:i" heard
run xvtr6600  "--model FLEX-6600" heard
run xvtrlive  "--model FLEX-6600 $XV1296 $XV10G --xvtr-later 4" heard
run xvtrjunk  "--model FLEX-6600 --xvtr-junk" heard
run xvtrdrop  "--model FLEX-6700 $XV1296 $XV10G --drop-after 6 --forget-xvtr 1 --model-after-drop FLEX-6600" heard
run xvtrbound "--model FLEX-6700 $XV1296 --station" heard
run xvtrother "--model FLEX-6700 $XV1296" heard
echo "$fails scenario(s) failed"
exit $fails
