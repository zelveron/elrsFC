// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#define R1_MAJOR 3
#include "R1Sim.h"
#include "R1Downlink.h"
using namespace mini;
static void input(Receiver &r,const char *s,uint32_t now,bool corrupt=false){
    uint8_t x=0;r.push('$',now);
    while(*s){x^=*s;r.push(*s++,now);}
    char b[8];snprintf(b,sizeof(b),"*%02X\r\n",x^corrupt);
    for(char *p=b;*p;p++)r.push(*p,now);
}
struct MagneticFixture {
    uint8_t chip=0,status=1,alarm=0;
    int writes=0;
    bool read(uint8_t a,uint8_t r,uint8_t *dst,unsigned n){
        if(!chip){*dst=0;return true;}
        if(a!=chip)return false;
        if(n==1){
            if(a==13)*dst=r==13?255:status;
            else *dst=r==0?16:status;
            return true;
        }
        assert((a==13&&r==0&&n==6)||(a==14&&r==3&&n==7));
        uint8_t sample[7]={0,0,6,255,0,0,alarm};
        memcpy(dst,sample,n);return true;
    }
    bool write(uint8_t a,uint8_t r,uint8_t v){
        assert(a==chip);
        if(chip==13)assert((r==9&&v==0x15)||(r==11&&v==1));
        else assert((r==10&&v<=1)||(r==0x41&&v==0x24)||(r==0x42&&v==0xc0));
        ++writes;return true;
    }
};
int main(){
    BenchTuning t;assert(t.valid());
    assert(!t.parse("1,2,3"));
    assert(t.parse("10,-20,5,1010,980,1005,0,0,100,120,80,100,15,0,0,0,1000,1000,1000,0"));
    auto a=t.correct({.01f,-.02f,1.01f});assert(fabs(a.z-1)<1e-5 && fabs(a.x)<1e-5);
    t.v[4]=0;assert(!t.valid());t.v[4]=980;
    Attitude est;est.update({0,0,-1},{0,0,0},.004f);
    for(int i=0;i<30000;i++){
        est.update({0,0,0},{35.f,105.f,(i&1)?85.f:-120.f},.004f);
        float m=est.qw*est.qw+est.qx*est.qx+est.qy*est.qy+est.qz*est.qz;
        assert(est.valid&&fabsf(m-1)<.0001f);
    }
    assert(est.cutoff<15);
    est.update({0,0,-1},{NAN,0,0},.004f);assert(!est.valid);
    est.update({0,0,-1},{0,0,0},.004f);assert(est.valid);
    puts("PASS 30,000 quaternion steps, nonfinite rejection, adaptive filtering and calibration");
    VirtualRig r;int v[13]={0,3,0,0,0,0,0,0,0,-1000,0,0,0};
    r.c.cfg.airframe=3;r.c.cfg.port[4]=7;r.c.tune=t;
    assert(r.c.cfg.valid());
    for(int i=0;i<55;i++){v[0]=i;assert(r.batch(v));}
    assert(r.result.armed);v[0]++;v[4]=950;v[5]=500;assert(r.batch(v));
    assert(r.get(2)>1500&&r.get(4)<1500&&r.result.pulse(4,false)==1000&&r.result.pulse(2,false)==1000);
    v[0]++;v[6]=1;assert(r.batch(v));assert(!r.result.armed && r.get(2)==1000&&r.get(4)==1000);
    v[0]++;v[6]=0;assert(r.batch(v)&&!r.result.armed);
    v[0]++;v[1]=7;assert(!r.batch(v));
    Controller c;c.cfg.modes[1]=Hold;c.tune=t;
    Frame f;f.count=1;f.auxSeen=1;
    for(auto &x:f.ch)x=992;
    f.ch[2]=f.ch[4]=f.ch[5]=172;
    auto step=[&](uint32_t stamp){f.time=f.auxTime[0]=stamp;return c.step(stamp,f,true,est,true,true);};
    step(0);assert(step(1000).ready);f.ch[4]=1811;assert(step(1004).armed);
    f.ch[5]=992;est.roll=12;assert(step(1008).us[0]==1500);est.roll=7;
    int mid=step(1058).us[0];assert(mid>1500&&step(1108).us[0]>mid);
    f.ch[5]=172;assert(step(1112).us[0]==1500);
    puts("PASS Hold capture, transition slew, immediate Manual, twin gate, loss/rearm and isolated HIL");
    Receiver rx;
    const char *gga="GNGGA,123519.00,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,";
    const char *rmc="GNRMC,123519.00,A,4807.038,N,01131.000,E,022.4,084.4,230394,,,A";
    input(rx,gga,10);assert(!rx.fix.valid);input(rx,rmc,15,true);assert(rx.fix.bad==1&&!rx.fix.valid);
    input(rx,rmc,18);assert(rx.fix.fresh(21)&&rx.fix.lat==481173000&&rx.fix.lon==115166667&&rx.fix.sats==8);
    assert(!rx.fix.fresh(2218));
    input(rx,"GNRMC,123520.00,V,,,,,,,230394,,,N",45);assert(!rx.fix.valid);
    input(rx,gga,100);input(rx,rmc,2300);assert(!rx.fix.valid);
    uint8_t p[100]={0xb5,0x62,1,7,92,0};uint8_t *body=p+6;
    body[20]=3;body[21]=1;body[23]=11;
    auto put=[&](int i,int32_t x){memcpy(body+i,&x,4);};
    put(24,290000000);put(28,-410000000);put(36,123400);put(40,1400);put(60,12500);put(64,11050000);
    auto emit=[&](){p[98]=p[99]=0;for(int i=2;i<98;i++){p[98]+=p[i];p[99]+=p[98];}for(auto u:p)rx.push(u,4000);};
    emit();assert(rx.fix.fresh(4090)&&rx.fix.lat==-410000000&&rx.fix.sats==11&&fabsf(rx.fix.speed-12.5f)<.0001f);
    uint8_t packet[22]={};assert(gpsPacket(packet,rx.fix)==19&&packet[2]==2&&packet[17]==11&&packet[18]==dlCRC(packet+2,16));
    body[21]=0;emit();assert(!rx.fix.valid);
    Compass q;uint8_t field[]={0,0,24,252,0,0};
    assert(q.unpack(field,1,20)&&fabsf(q.heading(t,est,30)-90)<1);
    assert(q.heading(t,est,400)==-1&&!q.unpack(field,3,21));
    ExternalMag mag;MagneticFixture bus;
    mag.poll(bus,q,20);assert(!mag.address&&!q.ready&&!bus.writes);
    bus.chip=14;mag.poll(bus,q,2600);assert(mag.address==14&&bus.writes==4);
    mag.poll(bus,q,2640);
    assert(bus.writes==5&&q.ready&&q.raw[1]==-1000&&fabsf(q.heading(t,est,2650)-90)<1);
    bus.alarm=8;mag.poll(bus,q,2680);assert(!q.ready);
    bus.alarm=0;bus.status=3;mag.poll(bus,q,2720);assert(!q.ready);
    bus.chip=13;bus.status=1;mag.poll(bus,q,2760);assert(!mag.address&&!q.ready);
    mag.poll(bus,q,5400);assert(mag.address==13);
    mag.poll(bus,q,5440);assert(q.ready&&q.raw[1]==-250);
    bus.status=0;mag.poll(bus,q,9600);assert(!q.ready&&!mag.address);
    puts("PASS compass detection, unknown identity, IST8310 sampling, alarm, overrun and QMC re-probe");
    puts("PASS NMEA and UBX validation, stale/void suppression, CRSF GPS, QMC heading and overflow");
}
