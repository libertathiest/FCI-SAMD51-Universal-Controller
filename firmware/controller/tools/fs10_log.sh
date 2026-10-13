#!/bin/zsh
# Live log of the FS10 serial traffic (PC>, UC>, FS> lines) through the J-Link on J3.
# usage: tools/fs10_log.sh [seconds]    no argument = until Ctrl-C.  Also saved in /tmp/fci_fs10_log.txt
# JLinkExe serves RTT on telnet port 19021; the control block is found by searching RAM (its address
# moves with every build, so the ELF is not used).  While this runs the J-Link is busy:
# jlink_dbg.py cannot be used at the same time.
cd "${0:A:h}/.."
SECS=${1:-86400}
OUT=/tmp/fci_fs10_log.txt; CMD=/tmp/fci_fs10_rtt.jlink
printf 'device ATSAMD51G19A\nsi SWD\nspeed 4000\nconnect\nexec SetRTTSearchRanges 0x20000000 0x30000\ngo\nsleep %d\nexit\n' $((SECS*1000)) > $CMD
JLinkExe -NoGui 1 -CommandFile $CMD </dev/null >/dev/null 2>&1 &
JPID=$!
trap "kill $JPID 2>/dev/null" EXIT INT
for i in {1..30}; do nc -z 127.0.0.1 19021 2>/dev/null && break; sleep 1; done
nc -d 127.0.0.1 19021 | grep --line-buffered -v "^SEGGER J-Link\|^Process:" | tee $OUT
