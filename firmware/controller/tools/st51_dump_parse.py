#!/usr/bin/env python3
"""Turn a recorded D-menu conversation (tools/st51_drive.sh output, *.clean) into a table of name = value.
usage: st51_dump_parse.py FILE [FILE2]     one file: print the table; two files: print only the rows that differ."""
import re, sys, json

def parse(path):
    rows, name, buf = {}, None, ""
    order = []
    lines = open(path, errors="replace").read().splitlines()
    start = max([i for i, l in enumerate(lines) if l.strip() == "UC> D\\r"] or [-1])      # only the last D conversation in the file
    for ln in lines[start + 1:]:
        if not ln.startswith("ST> "): continue
        t = ln[4:].replace("\\r", "").replace("\\n", "")
        if t.startswith("\\x1B"): name = None; continue          # the T stream starts: the dump is over
        t = re.sub(r"\\x[0-9A-Fa-f]{2}", "", t)                   # NUL padding, a TAB after the label ("S/W Version:<TAB>")
        m = re.match(r"^(.+?):\s*$", t)
        if m and name is None: name, buf = m.group(1).strip(), ""; continue
        if name is not None and t.strip():
            buf += t
            if buf.rstrip().endswith(">"):
                v = buf.rstrip()[:-1].strip()
                if name in rows: name += "#2"
                rows[name] = v; order.append(name); name, buf = None, ""
    return rows, order

if __name__ == "__main__":
    a, ao = parse(sys.argv[1])
    if len(sys.argv) == 2:
        for k in ao: print(f"{k} = {a[k]}")
        print(f"({len(a)} values)")
    else:
        b, bo = parse(sys.argv[2])
        diff = [k for k in dict.fromkeys(ao + bo) if a.get(k) != b.get(k)]
        for k in diff: print(f"{k}: {a.get(k)!r} -> {b.get(k)!r}")
        print(f"({len(diff)} differ; {len(a)} vs {len(b)} values)")
