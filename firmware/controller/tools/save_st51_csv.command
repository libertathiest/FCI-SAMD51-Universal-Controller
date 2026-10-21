#!/bin/zsh
# Double-click, then on the controller: ST51 > Diagnostics dump > push (send CSV over USB), or later
# ST51 > More commands > # Saved dumps > pick a file > push (the controller keeps the last 21+ dumps in flash).
# Waits for the board's USB serial port, listens (the board only sends while the port is open), and saves the
# diagnostics CSV to ~/Downloads as ST51_D-Menu_<serial>_<date-time>.csv, then opens it.
echo "Waiting for the board's USB port (plug the controller's USB into this Mac) ..."
PORT=""; for i in {1..240}; do PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -1); [ -n "$PORT" ] && break; sleep 0.5; done
[ -z "$PORT" ] && { echo "No USB port found."; read -k 1 "?Press any key to close."; exit 1; }
stty -f "$PORT" 115200 raw -echo 2>/dev/null
TMP=$(mktemp -t st51csv); : > "$TMP"
( cat "$PORT" >> "$TMP" ) & CPID=$!
trap 'kill $CPID 2>/dev/null; rm -f "$TMP"' EXIT
echo "Listening on $PORT."
echo "Now on the controller: ST51 > Diagnostics dump, wait for the list, then PUSH the knob (send CSV over USB)."
echo "(Ctrl-C to give up.)"
last=-1; same=0
for i in {1..1200}; do                                   # up to 10 minutes
  sleep 0.5
  size=$(wc -c < "$TMP")
  if grep -q "^Response,Label,Value" "$TMP" 2>/dev/null; then
    if [ "$size" = "$last" ]; then same=$((same+1)); else same=0; fi
    last=$size
    [ $same -ge 6 ] && break                              # 3 s with nothing new: the file is complete
  fi
done
grep -q "^Response,Label,Value" "$TMP" || { echo "Nothing received."; read -k 1 "?Press any key to close."; exit 1; }
SER=$(grep -m1 "^Serial No\.," "$TMP" | cut -d, -f2 | tr -d '\r\n' | tr -c 'A-Za-z0-9_-' '_')
OUT="$HOME/Downloads/ST51_D-Menu_${SER:-unknown}_$(date +%Y-%m-%d-%H-%M-%S).csv"
sed -n '/^ST51 Series Controller/,$p' "$TMP" > "$OUT"     # drop anything before the title line
echo "Saved $(grep -c '^[0-9]*,' "$OUT") rows to $OUT"
[ -z "$NO_OPEN" ] && open "$OUT"
read -k 1 "?Press any key to close."
