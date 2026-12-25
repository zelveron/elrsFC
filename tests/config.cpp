// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdio>
#include <string>
#include <algorithm>
#define R1_MAJOR 4
#include "R1Downlink.h"
using namespace mini;
struct Rig {
    Controller c;
    Frame f;
    Attitude a;
    Rig(){
        c.tune.v[11]=0; // Instantaneous legacy mixer tests. Ramp tested separately.
        a.valid=true;f.count=1;
        for(auto &ch:f.ch)ch=992;
        f.ch[2]=f.ch[4]=f.ch[5]=172;
    }
    Output step(uint32_t t,bool refresh=true){
        f.time=t;
        if(refresh){f.auxTime[c.cfg.modeChannel-6]=t;f.auxSeen=127;}
        return c.step(t,f,true,a,true,true);
    }
    void arm(){
        assert(!step(0).ready);assert(step(1000).ready);
        f.ch[4]=1811;assert(step(1004).armed);
    }
};
struct Bus {
    bool fail=false;
    bool write(int,int,int){return !fail;}
    bool read(int addr,int reg,uint8_t *b,int n){
        if(fail || addr==0x76)return false;
        memset(b,0,n);
        if(reg==0)*b=0x50;
        if(reg==0x4f)*b=0x40;
        if(reg==3)*b=0x60;
        if(reg==0x67)*b=8;
        if(reg==0x68){b[0]=0xfe;b[1]=0xff;b[2]=10;}
        if(reg==0x31){b[6]=0x40;b[8]=0x40;b[11]=0xd4;b[12]=0x30;b[3]=0x40;}
        if(reg==4){b[5]=25;b[2]=32;}
        return true;
    }
};
struct KeyStore {
    std::string value;
    int writes=0;
    bool corrupt=false;
    size_t getString(const char *name,char *out,size_t size){
        assert(!strcmp(name,"wifi"));
        if(value.empty() || value.length()>=size)return 0;
        strcpy(out,value.c_str());
        return value.size()+1;
    }
    size_t putString(const char *name,const char *in){
        assert(!strcmp(name,"wifi"));
        writes++;
        value=corrupt?"mismatch":in;
        return strlen(in);
    }
};
int main(){
    assert(!validApKey("") && !validApKey("1234567"));
    assert(validApKey("Abcd1234") && validApKey("TestKey-AB12"));
    assert(validApKey("ABCDEF1234567890") && validApKey(std::string(63,'X').c_str()));
    assert(!validApKey(std::string(64,'X').c_str()));
    assert(!validApKey("bad space") && !validApKey("bad\tinput") && !validApKey("bad\x7finput"));
    KeyStore keys;
    const char *shared="TestKey-AB12";
    assert(syncApKey(keys,shared) && keys.value==shared && keys.writes==1);
    keys.value="ABCDEF1234567890";
    assert(syncApKey(keys,shared) && keys.value==shared && keys.writes==2);
    assert(syncApKey(keys,shared) && keys.writes==2);
    keys.value="testkey-ab12";keys.corrupt=true;
    assert(!syncApKey(keys,shared));
    puts("PASS setup AP key migration, unchanged key, length, case and failed readback");
    Settings cfg,copy;
    char buf[320];cfg.csv(buf);
    assert(cfg.valid()&&copy.parse(buf)&&!memcmp(&cfg,&copy,sizeof(cfg)));
    assert(!copy.parse("1,2,3")&&!copy.parse((std::string(buf)+",0").c_str()));
    assert(!copy.parse((std::string("256")+buf).c_str())&&!copy.parse("-1"));
    assert(!copy.parse((std::string(buf)+" ").c_str()));
    assert(!memcmp(&cfg,&copy,sizeof(cfg)));
    copy=cfg;copy.port[2]=1;assert(!copy.valid());
    copy=cfg;copy.port[4]=8;assert(copy.valid());copy.port[4]=9;assert(!copy.valid());
    copy=cfg;copy.modes[0]=Level;assert(!copy.valid());
    copy=cfg;copy.feedback[2]=1;assert(!copy.valid());
    copy=cfg;copy.modeChannel=5;assert(!copy.valid());
    copy=cfg;copy.gain=0;assert(!copy.valid());
    copy=cfg;copy.input[0]=2;assert(!copy.valid());
    BootWindow x,y;
    assert(!x.due(59999,false)&&x.due(60000,false)&&!x.due(60001,false));
    assert(!y.due(5000,true)&&!y.due(60000,false)&&!y.due(0xffffffff,false));
    puts("PASS strict settings, distinct ports, manual fallback, single boot window");
    do{
        Rig r;r.c.cfg=cfg;r.f.ch[2]=992;r.f.ch[cfg.input[2]-1]=172;r.arm();
        r.f.ch[cfg.input[2]-1]=1811;
        auto o=r.step(1020);assert(o.us[2]==2000 && o.pulse(2,false)==1000);
        for(int i:{0,1,3})assert(o.us[i]==1500);
    }while(std::next_permutation(cfg.input,cfg.input+4));
    Rig r;r.c.cfg.port[2]=8;r.c.cfg.pilot[2]=1;r.c.cfg.modeChannel=12;
    r.f.ch[11]=172;
    assert(!r.step(0).ready&&!r.step(1500).ready);
    r.f.ch[2]=1811;r.arm();r.f.ch[2]=172;
    assert(r.step(1010).pulse(2,true)==2000);
    assert(r.step(1359,false).armed&&!r.step(1360,false).armed);
    assert(!r.step(1361).armed);
    Rig mid;mid.c.cfg.modes[0]=Acro;mid.c.cfg.modes[2]=Manual;
    mid.step(0);assert(!mid.step(1000).ready);mid.f.ch[5]=1811;mid.arm();
    puts("PASS all 24 stick permutations, reversed idle, throttle clamp, CH12 freshness and reassigned Manual");
    for(int mode:{int(Gyro),int(Acro),int(Level)}){
        Rig t;t.c.cfg.port[4]=7;t.c.cfg.modes[1]=mode;t.c.cfg.modes[2]=mode==Acro?Level:Acro;
        t.arm();t.f.ch[5]=992;t.f.ch[0]=1300;t.a.p=40;t.a.roll=12;t.a.q=-30;t.a.yawRate=18;
        auto o=t.step(1020);
        assert(o.armed&&o.mode==mode&&o.pilot[0]>0&&o.correction[0]<0&&o.correction[1]>0);
        assert(o.pilot[4]==-o.pilot[0]&&o.correction[4]==-o.correction[0]);
        assert(mode==Level?o.correction[3]==0:o.correction[3]<0);
        t.c.cfg.feedback[0]=1;auto changed=t.step(1024);
        assert(o.pilot[0]==changed.pilot[0]&&o.correction[0]==-changed.correction[0]);
        t.c.cfg.pilot[0]=1;auto flipped=t.step(1028);
        assert(flipped.pilot[0]==-o.pilot[0]&&flipped.correction[0]==changed.correction[0]);
        t.f.ch[5]=172;assert(t.step(1032).correction[0]==0);
    }
    Rig rate;rate.arm();rate.f.ch[5]=1811;rate.f.ch[0]=1812;rate.a.p=150;
    assert(rate.step(1100).us[0]==1500);
    rate.a.p=-999;assert(rate.step(1200).us[0]==1850);
    puts("PASS four modes, independent pilot/feedback signs, rate error, clipping and mirrored aileron");
    Rig wing;wing.c.cfg.airframe=1;wing.c.cfg.port[1]=0;wing.c.cfg.port[4]=2;
    assert(wing.c.cfg.valid());
    wing.arm();wing.f.ch[0]=1812;
    auto w=wing.step(1008);
    assert(w.us[0]==1675 && w.us[4]==1325);
    wing.f.ch[0]=992;wing.f.ch[1]=1812;w=wing.step(1012);
    assert(w.us[0]==1675 && w.us[4]==1675);
    wing.c.cfg.secondaryPilot=1;w=wing.step(1016);
    assert(w.us[0]==1325 && w.us[4]==1325);
    Rig tail;tail.c.cfg.airframe=2;tail.c.cfg.flapPort=5;tail.arm();
    tail.f.ch[3]=1812;tail.f.ch[6]=1812;tail.f.auxTime[1]=1000;
    auto t=tail.step(1020);
    assert(t.us[1]==1675 && t.us[3]==1325 && t.us[5]==1850);
    t=tail.step(1400);assert(t.armed && t.reason==FlapStale && t.us[5]==1500);
    tail.c.cfg.flapChannel=6;assert(!tail.c.cfg.valid());
    Rig servo;servo.c.cfg.differential=50;servo.c.cfg.minus[0]=80;
    servo.c.cfg.trim[0]=150;servo.c.cfg.travel[0]=75;servo.arm();
    servo.f.ch[0]=172;assert(servo.step(1012).us[0]==1400);
    servo.c.cfg.timeout=70;assert(!servo.c.step(1082,servo.f,true,servo.a,true,true).armed);
    servo.c.cfg.plus[0]=100;assert(!servo.c.cfg.valid());
    Rig pid;pid.arm();pid.f.ch[5]=1811;pid.f.ch[0]=1402;
    pid.c.cfg.pid[0][1]=100;pid.c.cfg.pid[0][2]=20;
    for(int i=0;i<500;++i)pid.step(1010+4*i);
    assert(pid.c.loop[0].integral>0 && pid.c.loop[0].integral<=.3f);
    pid.a.p=100;auto damping=pid.step(3010);assert(damping.correction[0]<0);
    pid.f.ch[5]=172;pid.step(3014);assert(pid.c.loop[0].integral==0);
    puts("PASS wing, V-tail, flap freshness, differential, travel limits, link timeout, filtered D and bounded I");
    Bus bus;R1Air::Sensors air;air.start(bus);air.poll(bus,900);
    auto &v=air.value;
    assert(v.barMs==900&&v.magMs==900&&v.address==0x77);
    assert(v.pressure==100000&&v.temp==25&&v.alt==0&&fabsf(v.field[0]+0.3f)<0.001f);
    bus.fail=true;air.poll(bus,1800);assert(v.barMs==900);
    Snapshot s={};s.now=920;s.state="RC";s.imu="OK";s.gate="LOCK";s.frame=rate.f;
    s.out=rate.step(1204);s.pose=rate.a;s.reading.mask=63;
    char line[1664];
    assert(telemetry(line,sizeof(line),s,v,cfg)&&strstr(line,"\"bar\":[1000.00"));
    s.now=1800;
    assert(telemetry(line,sizeof(line),s,v,cfg)&&strstr(line,"\"mag\":null")&&strstr(line,"\"bar\":null"));
    assert(!telemetry(line,40,s,v,cfg));
    uint8_t data[64]={};
    assert(!downlink(data,2,s,v));
    s.forward=1;s.now=920;
    for(int i=0;i<3;i++){
        int len=downlink(data,i,s,v);
        assert(len>=8 && len==data[1]+2 && data[0]==0xee);
        assert(data[2]==(i==0?0x21:i==1?0x1e:9));
        assert(data[len-1]==dlCRC(data+2,len-3));
    }
    assert(data[3]==0x27 && data[4]==0x10);
    s.out.linked=false;assert(!downlink(data,0,s,v));
    assert(dlCRC((const uint8_t*)"123456789",9)==0xbc);
    puts("PASS CRSF flight mode, attitude, baro, freshness gate and CRC-8");
    puts("PASS simulated BMP388/LIS2MDL, missing sensor expiry and bounded dashboard JSON");
}
