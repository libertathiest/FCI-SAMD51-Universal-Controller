#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
BIN="$(mktemp /tmp/fci_rs485_driver.XXXXXX)"
trap 'rm -f "$BIN"' EXIT
c++ -std=c++14 -Wall -Wextra -IRS485/host RS485/test_driver.cpp src/rs485_rx.cpp -o "$BIN"
"$BIN"
