# SPDX-License-Identifier: GPL-3.0-only
"""Read or inject isolated lab packets only. Stdout is a line adapter for tests/hil.js."""
import sys,re,threading,time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import mini,console
p,=mini.port_info()
console.check_locked(p,sys.argv[1],'10')
s=mini.serial.Serial(port=None,baudrate=115200,timeout=.15,write_timeout=.3)
s.rts=False;s.dtr=False;s.port=p.device
done=threading.Event()
def input_loop():
    try:
        for line in sys.stdin:
            line=line.strip()
            if not re.fullmatch(r'dash|config|tuning|spectrum|hil (?:-?\d{1,7},){12}-?\d{1,7}',line):break
            s.write((line+'\n').encode('ascii'))
    finally:done.set()
with s:
    threading.Thread(target=input_loop,daemon=True).start()
    t=time.monotonic()
    while not done.is_set() and time.monotonic()-t<65:
        line=s.readline(2500).decode('ascii','ignore').strip()
        if line.startswith('R1 v') and (' LOCK ' not in line or ' SAFE ' not in line or 'trip=0' not in line):raise RuntimeError('Check safe gate')
        if line.startswith(('R1 v','{"r1":','# HIL ','# TUNING ','# CONFIG ','# LAB_ERROR ','# FFT ')):print(line,flush=True)
