#!/usr/bin/env python3
"""Command-line client for the controller's saved-dump fetch protocol (see src/fetch_proto.h), for tests and scripts.
usage: fci_fetch_client.py ping | list | get SEQ [OUTFILE] | getall DIR | cli COMMAND (development firmware only)"""
import glob, os, select, sys, termios, time

def open_port():
    ports = sorted(glob.glob('/dev/cu.usbmodem*'))
    if not ports: sys.exit("no USB serial port found (is the controller plugged in?)")
    fd = os.open(ports[0], os.O_RDWR | os.O_NOCTTY)                 # opening raises DTR: the board only sends while the port is open
    a = termios.tcgetattr(fd); a[0] = a[1] = a[3] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    a[4] = a[5] = termios.B115200; termios.tcsetattr(fd, termios.TCSANOW, a); return fd

def read_until(fd, done, timeout=6.0):
    buf = b""; end = time.time() + timeout
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.2)
        if r: buf += os.read(fd, 4096); end = max(end, time.time() + 0.8) if not done(buf) else end
        if done(buf): break
    return buf

def command(fd, line, done):
    os.write(fd, (line + "\n").encode()); return read_until(fd, done)

def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    fd = open_port(); time.sleep(0.3)
    c = sys.argv[1]
    if c == "ping": print(command(fd, "PING", lambda b: b.endswith(b"\r\n")).decode().strip())
    elif c == "list":
        r = command(fd, "LIST", lambda b: b.endswith(b"END\r\n")).decode(); print(r.replace("\t", "  |  "), end="")
    elif c == "cli":                                          # DEVELOPMENT firmware only: one raw command-line command
        r = command(fd, "CLI " + " ".join(sys.argv[2:]), lambda b: b.endswith(b"END\r\n")).decode(errors="replace").strip()
        print(r.replace("CLIREPLY ", "").replace("\r\nEND", "") or "(no reply)")
    elif c in ("get", "getall"):
        seqs = [int(sys.argv[2])] if c == "get" else [int(l.split("\t")[0]) for l in command(fd, "LIST", lambda b: b.endswith(b"END\r\n")).decode().splitlines()[1:] if "\t" in l]
        for s in seqs:
            r = command(fd, f"GET {s}", lambda b: b.startswith(b"ERR") and b.endswith(b"\r\n") or (b.startswith(b"FILE ") and b.endswith(b"\r\nEND\r\n")))
            if r.startswith(b"ERR"): print(r.decode().strip()); continue
            head, rest = r.split(b"\r\n", 1); n = int(head.split()[2]); body = rest[:n]
            ok = rest[n:] == b"\r\nEND\r\n" and len(body) == n
            if c == "get" and len(sys.argv) > 3: open(sys.argv[3], "wb").write(body)
            elif c == "getall": open(os.path.join(sys.argv[2 + 1], f"fetched_{s}.csv"), "wb").write(body)
            print(f"#{s}: {n} bytes, framing {'ok' if ok else 'BAD'}")
    else: sys.exit(__doc__)

main()
