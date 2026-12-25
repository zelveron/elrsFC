// SPDX-License-Identifier: GPL-3.0-only
#include "R1Flight.h"
#include <initializer_list>
#include <cstdio>
#include <cassert>
#include <climits>
using namespace mini;
static Attitude att;
static Frame f;
static Controller c;
static Output tick(uint32_t now,bool link=true,bool healthy=true,bool aligned=true){
    f.time=now;f.auxTime[0]=now;f.auxSeen=1;return c.step(now,f,link,att,healthy,aligned);
}
static void init(){
    att=Attitude{};att.valid=true;c=Controller{};c.tune.v[11]=0;c.cfg.modes[2]=Level;f=Frame{};f.count=1;
    f.ch[0]=f.ch[1]=f.ch[3]=992;
    f.ch[2]=f.ch[4]=f.ch[5]=172;
}
static void arm(){
    init();
    assert(!tick(0).ready);assert(!tick(999).ready);
    assert(tick(1000).ready);f.ch[4]=1811;assert(tick(1004).armed);
}
int main(){
    init();assert(!Frame{}.usable(0));f.ch[4]=1811;
    assert(!tick(1).armed);assert(!tick(5000).armed);
    init();f.ch[2]=992;assert(!tick(0).ready);assert(!tick(5000).ready);
    init();tick(0);tick(1000);f.ch[2]=500;f.ch[4]=1811;assert(!tick(1010).armed);
    arm();f.ch[0]=1811;f.ch[1]=172;f.ch[2]=1811;f.ch[3]=1811;
    Output o=tick(1010);
    assert(o.us[0]>1840 && o.us[1]==1150 && o.us[2]==2000 && o.us[3]>1840);
    c.rev[0]=-1;assert(tick(1020).us[0]<1160);
    f.ch[4]=172;assert(!tick(1025).armed && tick(1028).us[2]==1000);
    puts("PASS startup, dwell, high throttle, manual, reverse and disarm");
    arm();f.ch[5]=1811;att.roll=10;att.pitch=-7;o=tick(1010);
    assert(o.assist && o.us[0]<1500 && o.us[1]>1500);
    att.roll=0;att.pitch=0;att.p=7;att.q=-8;o=tick(1020);
    assert(o.us[0]<1500 && o.us[1]>1500);
    o=tick(1025,true,true,false);assert(o.armed && !o.assist && o.reason==MountUnknown);
    assert(tick(1029).reason==ManualLatch);
    f.ch[5]=172;assert(tick(1033).reason==Clear);
    f.ch[5]=1811;assert(tick(1037).assist);
    arm();att.roll=85;f.ch[5]=1811;o=tick(1020);assert(o.armed && !o.assist && o.reason==Envelope);
    puts("PASS self-level correction, damping, alignment and bank guards");
    arm();assert(c.step(1153,f,true,att,true,true).armed);
    assert(!c.step(1154,f,true,att,true,true).armed);
    assert(!tick(1160).armed);
    arm();assert(!tick(1010,false).armed);assert(!tick(3500).armed);
    arm();f.ch[0]=1811;o=tick(1015,true,false);
    assert(o.armed && o.reason==BadIMU && o.us[0]>1840 && o.correction[0]==0);
    f.ch[4]=172;assert(!tick(1020,true,false).armed);
    assert(!tick(4020,true,false).ready);
    f.ch[4]=1811;assert(!tick(4030).armed);
    for(int i=0;i<6;i++){
        arm();f.ch[i]=0;assert(!tick(1020).armed);
        arm();f.ch[i]=0xffff;assert(!tick(1020).armed);
    }
    init();tick(UINT32_MAX-999);assert(tick(0).ready);
    f.time=f.auxTime[0]=UINT32_MAX-99;assert(f.usable(49));assert(!f.usable(50));
    puts("PASS RC expiry at 150 ms, invalid channels, link and IMU loss, rearm inhibition and time wrap");
    for(int up:{1,-1})for(int fw:{1,-1,2,-2}){
        Mount m;V a={0,0,up*0.8f};
        if(abs(fw)==1)a.x=fw*0.6f;else a.y=fw*0.3f;
        assert(m.learn(a));assert(m.up==up && m.forward==fw);
        Attitude pose;pose.update(m.frd(a),V{},.004f);
        assert(pose.valid && fabsf(pose.roll)<.05 && fabsf(pose.pitch-36.87f)<0.1);
        pose.valid=false;
        pose.update({0,-.6f,-.8f},{},.004f);
        assert(fabsf(pose.roll-36.87f)<0.1);
        for(int i=0;i<1000;i++)pose.update({0,0,-1},{},.004f);
        assert(fabsf(pose.roll)<.03);
    }
    for(int i=0;i<64;++i){
        Mount p;int signs[4]={1,1,1,1};
        uint32_t key=0x52413100U|i;
        assert(Profile::unpack(key,p,signs) && Profile::pack(p,signs)==key);
        assert(signs[2]==1);
        assert(!Profile::unpack(0,p,signs));assert(!Profile::unpack(~0U,p,signs));
    }
    puts("PASS 64 profile combinations and erased storage rejection");
    Mount m;assert(!m.learn({.5f,.5f,.70f}));assert(!m.learn({0,0,1}));
    puts("PASS 8 axis mappings, direction, filter settling and ambiguous pose rejection");
}
