#!/usr/bin/env python3
"""Drive the controller firmware through a SEGGER J-Link (SWD) and take screenshots.

Needs JLinkExe on the PATH and the board's J3 connected.  No hardware knob is needed:
  - knob turns are injected by writing the firmware's quarter-step counter (board::encQuarter),
  - the knob push, panel button and relay contacts are driven low through the PORT registers,
  - a screenshot copies the 320 x 240 RGB565 frame buffer out of RAM and writes a PNG.
The injected inputs bypass the encoder interrupt and the board's RC filters, so this tests
the firmware logic and the screens, not the knob electronics.

usage: dbg.py NAME ACTION...        (PNGs and the J-Link scripts go to $DBG_OUT or /tmp/fci_dbg)
  ACTION = cw[N] ccw[N]   N detents (one detent = 4 quarter steps)
           push | hold | panel | both    knob push, knob hold 1.1 s, panel button, both held 1.5 s
           lo:A:22 | hi:A:22             drive a PORT pin low / high (A or B, pin number), e.g. relay inputs
           wait[ms]                       pause
           shot                           save NAME_<n>.png (several shots also give NAME_sheet.png)

The two RAM addresses below belong to ONE build.  After changing the firmware, look them up:
  arm-none-eabi-nm -C firmware.elf | grep -E "board::encQuarter"        -> ENCQ
  frame buffer = the heap start: read the Fb object (ui::tft) and find the pointer to the 150 KB block
  (it was ui::tft + 0x1690 on the 2026-10-12 build).  Put a long pause between turns in a menu
  that changes screens, and do not pass the action list in one shell variable under zsh (it is not split).
"""
import os
import sys, subprocess, struct, zlib, os
SP=os.environ.get('DBG_OUT','/tmp/fci_dbg'); os.makedirs(SP+'/shots',exist_ok=True)
FB=0x20004894; N=320*240*2
A=0x41008000; B=0x41008080
DIRSET,OUTSET,OUTCLR=0x08,0x18,0x14
PA20,PA21,PA27,PB11=1<<20,1<<21,1<<27,1<<11
def w(base,reg,val): return f"w4 0x{base+reg:08X} 0x{val:08X}"
def build(name,actions):
    L=["device ATSAMD51G19A","si SWD","speed 4000","connect","go"]
    L+= [w(A,DIRSET,PA20|PA21|PA27), w(A,OUTSET,PA20|PA21|PA27), w(B,DIRSET,PB11), w(B,OUTSET,PB11)]
    seq_cw=[(PA20,0),(PA21,0),(PA20,1),(PA21,1)]   # A falls, B falls, A rises, B rises
    seq_ccw=[(PA21,0),(PA20,0),(PA21,1),(PA20,1)]
    ENCQ=0x200031A0
    open(f"{SP}/rd.jlink","w").write(f"device ATSAMD51G19A\nsi SWD\nspeed 4000\nconnect\nmem32 0x{ENCQ:08X} 1\nq\n")
    r=subprocess.run(["JLinkExe","-NoGui","1","-CommandFile",f"{SP}/rd.jlink"],capture_output=True,text=True).stdout
    import re
    m=re.search(r"%08X = ([0-9A-F]{8})"%ENCQ,r)
    pos=int(m.group(1),16) if m else 0
    if pos>=1<<31: pos-=1<<32
    nonlocal_pos=[pos]
    def step(seq):
        nonlocal_pos[0]+= (4 if seq is seq_cw else -4)
        L.append(f"w4 0x{ENCQ:08X} 0x{nonlocal_pos[0]&0xffffffff:08X}"); L.append(f"mem32 0x{ENCQ:08X} 1")
    shots=0
    for a in actions:
        if a.startswith("cw") or a.startswith("ccw"):
            n=int(a.lstrip("cw") or 1)
            for _ in range(n): step(seq_cw if a.startswith("cw") else seq_ccw); L.append("sleep 180")
        elif a=="push": L+= [w(A,OUTCLR,PA27),"sleep 120",w(A,OUTSET,PA27),"sleep 250"]
        elif a=="hold": L+= [w(A,OUTCLR,PA27),"sleep 1100",w(A,OUTSET,PA27),"sleep 400"]
        elif a=="panel": L+= [w(B,OUTCLR,PB11),"sleep 120",w(B,OUTSET,PB11),"sleep 250"]
        elif a=="both": L+= [w(A,OUTCLR,PA27),w(B,OUTCLR,PB11),"sleep 1500",w(A,OUTSET,PA27),w(B,OUTSET,PB11),"sleep 500"]
        elif a.startswith("lo:") or a.startswith("hi:"):
            _,g,n=a.split(":"); base=A if g=="A" else B; bit=1<<int(n)
            L+= [w(base,DIRSET,bit), w(base,OUTCLR if a.startswith("lo") else OUTSET,bit), "sleep 150"]
        elif a.startswith("wait"): L.append(f"sleep {int(a[4:] or 500)}")
        elif a=="shot":
            shots+=1; L+= ["sleep 300",f"savebin {SP}/shots/{name}_{shots}.bin 0x{FB:08X} {N}"]
    L+= ["go","q"]
    open(f"{SP}/seq.jlink","w").write("\n".join(L)+"\n")
    out=subprocess.run(["JLinkExe","-NoGui","1","-CommandFile",f"{SP}/seq.jlink"],capture_output=True,text=True,timeout=300).stdout
    if "Could not connect" in out: print("J-Link: could not connect"); sys.exit(1)
    imgs=[rgbrows(f"{SP}/shots/{name}_{i}.bin") for i in range(1,shots+1)]
    if shots>1: sheet(f"{SP}/shots/{name}_sheet.png",imgs)
    for i in range(1,shots+1): topng(f"{SP}/shots/{name}_{i}.bin")
    print("shots:",[f"{name}_{i}.png" for i in range(1,shots+1)])
def rgbrows(binp):
    d=open(binp,"rb").read(); W,H=320,240; rows=[]
    for y in range(H):
        r=bytearray()
        for x in range(W):
            v=(d[(y*W+x)*2]<<8)|d[(y*W+x)*2+1]
            r+=bytes(((v>>11)*255//31,((v>>5)&63)*255//63,(v&31)*255//31))
        rows.append(bytes(r))
    return rows
def sheet(path,imgs,cols=2):
    W,H=320,240; n=len(imgs); rws=(n+cols-1)//cols; raw=bytearray()
    for ry in range(rws):
        for y in range(H):
            raw.append(0)
            for cx in range(cols):
                i=ry*cols+cx
                raw+= (imgs[i][y]+b"\x40\x40\x40\x40\x40\x40") if i<n else bytes(W*3+6)
    w=cols*(W+2)
    def ch(t,b): c=struct.pack(">I",len(b))+t+b; return c+struct.pack(">I",zlib.crc32(t+b)&0xffffffff)
    open(path,"wb").write(b"\x89PNG\r\n\x1a\n"+ch(b"IHDR",struct.pack(">IIBBBBB",w,rws*H,8,2,0,0,0))+ch(b"IDAT",zlib.compress(bytes(raw)))+ch(b"IEND",b""))
def topng(binp):
    d=open(binp,"rb").read(); W,H=320,240; raw=bytearray()
    for y in range(H):
        raw.append(0)
        for x in range(W):
            v=(d[(y*W+x)*2]<<8)|d[(y*W+x)*2+1]
            raw+=bytes(((v>>11)*255//31,((v>>5)&63)*255//63,(v&31)*255//31))
    def ch(t,b): c=struct.pack(">I",len(b))+t+b; return c+struct.pack(">I",zlib.crc32(t+b)&0xffffffff)
    png=b"\x89PNG\r\n\x1a\n"+ch(b"IHDR",struct.pack(">IIBBBBB",W,H,8,2,0,0,0))+ch(b"IDAT",zlib.compress(bytes(raw)))+ch(b"IEND",b"")
    open(binp[:-4]+".png","wb").write(png); os.remove(binp)
build(sys.argv[1],sys.argv[2:])
