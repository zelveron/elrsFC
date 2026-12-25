# SPDX-License-Identifier: GPL-3.0-only
"""USB-only Mini R1 Fix 10 check. No output-enabling heartbeat is ever sent.
Run only with no battery, BEC, ESC, motor or servos, antenna fitted and TX off."""
import sys,json,time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import mini,console
from esptool.reset import HardReset

def run(major):
    p,=mini.port_info()
    console.check_locked(p,major,'10')
    port=mini.serial.Serial(port=None,baudrate=115200,timeout=.2,write_timeout=.45)
    port.dtr=False;port.rts=False;port.port=p.device
    with port:
        def restart():
            port.setDTR(False);port.setRTS(False);time.sleep(.15)
            HardReset(port,True)()
            time.sleep(.78)
            port.reset_input_buffer()
        def monitor(exercise):
            start=time.monotonic();last=0;frames=0
            sent=False;preparing=False;expired=False
            while time.monotonic()-start<10:
                if time.monotonic()-last>1.5:port.write(b'\ndash\n');last=time.monotonic()
                r=port.readline(2800)
                if r.startswith(b'R1 v'):
                    mini.require(b' SAFE ' in r and b' LOCK ' in r and b'trip=0' in r,'Unsafe status')
                if not r.startswith(b'{"r1":'):continue
                try:f=json.loads(r)
                except ValueError:continue
                frames+=1
                mini.require(f['gate']=='LOCK' and f['arm']=='SAFE' and not f['trip'] and f['build']==10
                        and not f['link'] and not f['hil'] and not f['auto'] and not f['saved']
                        and f['state'] in ('WAIT','BIND'),'Check bench state')
                ticket,phase,why,radio=f['st']
                if not exercise:
                    mini.require(phase==0,'Reset did not clear lock latch')
                    if f['cal']==500 and frames>45:break
                    continue
                if not sent and f['cal']==500 and f['imu']=='OK' and f['ms']>3900 and phase==0:
                    mini.require(not f['pending'] and f['ms']<10000,'Fresh reset required')
                    port.write(('stbegin %d,%d,0\n'%(ticket,f['ms'])).encode('ascii'))
                    sent=True
                elif phase==1:
                    preparing=True
                    mini.require(f['out'][2]==0 and (f['cfg'][29]!=3 or f['out'][4]==0),'Throttle inhibit missing')
                elif phase==3:
                    mini.require(why==2 and f['out'][2]==0,'Wrong stop cause')
                    expired=True
                    break
            if exercise:mini.require(sent and preparing and expired,'Expected gated preparation and expiry')
            else:mini.require(frames>45 and f['cal']==500,'Startup did not finish')
            print('PASS',frames,'locked frames, phase',phase,'reason',why,'IMU',f['cal'],'perf',f['perf'],flush=True)
        restart()
        try:monitor(True)
        finally:
            port.write(b'\nststop\n')
            time.sleep(.25)
            restart()
        monitor(False)
    print(console.check_locked(p,major,'10'))
if __name__=='__main__':
    if len(sys.argv)!=3 or sys.argv[2]!='--usb-only':raise SystemExit('Use <ELRS major> --usb-only after verifying safe bench conditions')
    run(sys.argv[1])
