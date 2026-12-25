# SPDX-License-Identifier: GPL-3.0-only
"""Locked outputs only. Exercises the isolated HIL worker, FFT and telemetry.
No arm, real PWM, profile write, bootloader, bind or radio commands."""
import json,sys,time,statistics,math,os
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import mini,console
from mini import require
p,=mini.port_info()
line=console.check_locked(p,sys.argv[1],'10')
print(line,flush=True)
s=mini.serial.Serial(port=None,baudrate=115200,timeout=.2,write_timeout=.5)
s.dtr=False;s.rts=False;s.port=p.device
rows=[];fft=[];hil=[];bad=0;bb=0;web=False;tuning=None;series=[];stages=set()
duration=int(sys.argv[2]);out=Path(sys.argv[3])
with s:
    start=time.monotonic();last=0;sent=0;ask=0;done=False;query=False;burst=False;log=False
    def send(m):s.write((m+'\n').encode())
    send('\ndash');send('tuning')
    while time.monotonic()-start<duration:
        t=time.monotonic()-start
        if t-last>2:send('dash');last=t
        if rows and not burst and t>2 and rows[-1]['cal']==500:
            send('spectrum');burst=True
        if len(fft)==256 and sent==len(hil) and sent<450 and t-ask>=.020:
            fault=1 if sent==442 else 2 if sent==435 else 0
            v=[sent,2,360,-220,70,450,fault,0,0,-1000,int(100*math.sin(sent*.07)),12,10]
            send('hil '+','.join(str(x) for x in v));series.append(v);sent+=1;ask=t
        if len(hil)==450 and not log and t>21:send('blackbox');log=True
        if rows and rows[-1]['state']=='WIFI' and not query and t>25:send('webcheck');query=True
        data=s.readline(2500).decode('ascii','ignore').strip()
        if data.startswith('R1 v'):require(' LOCK ' in data and 'trip=0' in data,'gate or trip')
        if data.startswith('{"r1":'):
            try:f=json.loads(data)
            except ValueError:bad+=1;continue
            require(f.get('build')==10 and f['st'][1]==0 and f['gate']=='LOCK' and not f['trip'] and f['arm']=='SAFE' and not f['auto'],'stop: lock state')
            rows.append(f)
            if f['state'] not in stages or len(rows)%100==0:
                print(len(rows),f['state'],f['imu'],f['cal'],f['perf'],f['bus'],f['gps'][12:],bool(f['qmc']),flush=True)
            stages.add(f['state'])
        elif data.startswith('# FFT '):
            i,us,gap,*v=map(int,data[6:].split(','))
            require(i==len(fft) and len(v)==48,'burst gap')
            fft.extend([v[k:k+6] for k in range(0,len(v),6)])
            if len(fft)==256:print('Burst',len(fft),us,gap,flush=True)
        elif data.startswith('# HIL '):
            v=list(map(int,data[6:].split(',')))
            require(v[0]==len(hil) and len(v)==14,'protocol mismatch')
            hil.append(v)
            if len(hil)%100==0:print('HIL',len(hil),'virtual arm/reason',v[7:9],flush=True)
        elif data.startswith('# BB ') and data!='# BB END':
            require(len(data[5:].split(','))==26,'missing rate targets')
            bb+=1
        elif data.startswith('# TUNING '):tuning=[int(k) for k in data[9:].split(',')]
        elif data.startswith(('# WEB ','# AP ','# TUNING ','# LAB_ERROR','# FFT_BUSY','# BB END','# R1-FIX')):
            print(data,flush=True)
            if data.startswith('# WEB /api/config 200'):web=True
    require(len(rows)>10,'missing telemetry')
    a,b=rows[0],rows[-1];elapsed=b['ms']-a['ms'];t0=a['perf'][0];t1=b['perf'][0]
    post=[r for r in rows if r['cal']==500 and r['ms']-a['ms']>=5000]
    require(len(post)>10,'calibration did not finish')
    summary=dict(duration_ms=elapsed,states=sorted(stages),frames=len(rows),invalid=bad,
        tick_hz=1000*(t1-t0)/elapsed,imu_hz=1000*(b['samples']-post[0]['samples'])/(b['ms']-post[0]['ms']),
        start_perf=a['perf'],end_perf=b['perf'],mean_us=round(statistics.mean(r['perf'][1] for r in post),2),
        min_heap=min(r['perf'][7] for r in post),fft=len(fft),hil=len(hil),blackbox=bb,web=web,
        gps_bytes=b['gps'][14],qmc_frames=sum(r['qmc'] is not None for r in rows),bar_frames=sum(r['bar'] is not None for r in rows),
        mag_frames=sum(r['mag'] is not None for r in rows),last_bus=b['bus'],last_faults=b['faults'])
    print(summary,flush=True)
    out.write_text(json.dumps(dict(summary=summary,rows=rows,fft=fft,hil=hil,series=series,tuning=tuning)))
    require(249<summary['tick_hz']<251 and b['perf'][5]==a['perf'][5] and b['imu'] in ('OK','HOLD'),'timing or IMU failure')
    require(len(hil)==450 and hil[55][7]==1 and hil[435][8]==3 and hil[442][7]==0 and hil[-1][7]==0,'HIL safety sequence')
    require(len(fft)==256 and bb==160,'capture length')

