#!/bin/zsh
# Drive the controller over the J-Link (tools/jlink_dbg.py) AND record the meter conversation (UC> / ST> lines) of that run.
# usage: tools/st51_drive.sh NAME action...      (same actions as jlink_dbg.py)
# The conversation goes to /tmp/st51_rtt/NAME.txt; screenshots to /tmp/fci_dbg/shots/ as usual.
cd "${0:A:h}/.."
NAME=$1; mkdir -p /tmp/st51_rtt; OUT=/tmp/st51_rtt/$NAME.txt; : > $OUT
DBG_RTT=1 python3 tools/jlink_dbg.py "$@" &
PID=$!
for i in {1..120}; do lsof -nP -iTCP:19021 -sTCP:LISTEN >/dev/null 2>&1 && break; sleep 0.25; done   # no probe connection: the J-Link log server takes one client only
sleep 1
nc -d 127.0.0.1 19021 >> $OUT 2>/dev/null &
NC=$!
wait $PID
sleep 1; kill $NC 2>/dev/null
grep -v "^SEGGER J-Link\|^Process:" $OUT | sed 's/^ *[0-9]* //' > $OUT.clean
cat $OUT.clean
