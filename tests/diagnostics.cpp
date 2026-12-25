// SPDX-License-Identifier: GPL-3.0-only
// Run the firmware's own sample() and probeDevices() against simulated registers.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <climits>
#include "R1Diag.h"
using namespace mini;
static bool imuOk=true,calibrated=false,oriented=false,standalone=false,profile=false;
static uint32_t lastChk,prevUS,lastSample,good,calN,now=610000;
static V acc,gyro,sumG,bias;
static Mount mount;
static Attitude att;
static Controller fc;
static R1Diag::Track trace;
static uint32_t millis(){return now/1000;}
static bool ready=true,correct=true;
static int v[6]={0,0,4096,0,0,0};
static uint8_t read8(uint8_t address){
    switch(address){
    case 0x75:return correct?0x47:0;
    case 0x4e:return 15;
    case 0x4f:case 0x50:return 0x26;
    case 0x2d:return ready?8:0;
    default:assert(false);return 0;
    }
}
static void regRead(uint8_t reg,uint8_t *dst,unsigned n){
    assert(reg==0x1f && n==12);
    for(int i=0;i<6;++i){dst[i*2]=uint16_t(v[i])>>8;dst[i*2+1]=uint8_t(v[i]);}
}
#include "sample.inc"
static bool tick(uint32_t us=4000){now+=us;return sample(now);}
static std::string report(){
    R1Diag::Report r={{trace,calN,imuOk,millis()},1};
    char buf[384];
    std::string s;
    while(r.next(buf,sizeof(buf))){
        assert(strlen(buf)<sizeof(buf)-1 && buf[strlen(buf)-1]=='\n');
        s+=buf;
    }
    return s;
}
static std::string answer;
static bool locked=false,sda=true,scl=true;
static int mag=64,b76=80,b77=-1;
static char magID[5]="SKIP",barID[5]="SKIP";
static const char* probeResult="SKIP";
static void lock(){locked=true;}
static int digitalRead(int p){return p==33?sda:scl;}
static bool flashStable(){return true;}
static void r1Halt(int){assert(false);}
namespace R1Probe {
    static void idle(){}
    static bool readID(uint8_t addr,uint8_t reg,uint8_t &n){
        assert(locked);
        assert((addr==0x1e && reg==0x4f) || ((addr==0x76 || addr==0x77) && reg==0));
        int value=addr==0x1e?mag:addr==0x76?b76:b77;
        n=uint8_t(value);return value>=0;
    }
}
namespace R1USB { static void reply(const char *p){answer=p;} }
#include "probe.inc"
int main(){
    using namespace R1Diag;
    V flat={0,0,1};
    assert(failures(flat,V{3,0,0},20000)==0);
    assert(failures(flat,V{2,2,2},4000)==RATE);
    assert(failures(V{0,0,-1.09},V{},4000)==GRAV);
    assert(failures(V{0,0,-.95},V{},4000)==ZLOW);
    assert(failures(V{-.101,0,-1},V{},4000)==XTILT);
    assert(failures(V{0,.15,1},V{},4000)==YTILT);
    assert(failures(flat,V{},20001)==GAP);
    assert(report().find("NO_DATA")!=std::string::npos);
    assert(!tick() && calN==0 && trace.live.event==PRIME && trace.rejects==0);
    for(int i=0;i<441;i++)assert(!tick());
    assert(calN==441 && good==442);
    v[3]=-125;
    assert(!tick() && calN==0 && trace.resets==1 && trace.rejects==1);
    v[0]=500;v[1]=-600;
    assert(!tick() && trace.resets==1 && trace.rejects==2);
    v[0]=v[1]=0;v[3]=0;
    v[5]=-32768;assert(!tick() && trace.invalid==1);
    v[5]=0;v[2]=0;assert(!tick() && trace.outside==1);
    ready=false;assert(!tick() && trace.notReady==1);
    ready=true;v[2]=4096;
    auto s=report();
    assert(s.find("# BREAK ")!=std::string::npos && s.find("before=441 gate=GYRO")!=std::string::npos);
    assert(s.find("Graw=-125,0,0")!=std::string::npos && s.find("G_dps=-3.815")!=std::string::npos);
    assert(s.find("# REJECT ")!=std::string::npos && s.find("gate=GYRO+X_TILT+Y_TILT")!=std::string::npos);
    assert(s.find("Araw=500,-600,4096")!=std::string::npos && s.find("# SKIP ")!=std::string::npos);
    assert(!tick() && calN==1);
    assert(!tick(20001) && calN==0 && trace.resets==2 && trace.broken.mask==GAP);
    v[3]=-32;
    for(int i=1;i<500;i++){assert(!tick());assert(calN==unsigned(i));}
    assert(tick() && calibrated && att.valid && calN==500 && trace.best==500);
    assert(fabsf(bias.x+.9765625f)<.0001f && fabsf(att.roll)<.001f);
    v[3]=5000;assert(tick() && calN==500 && trace.rejects==3);
    assert(report().find("dt_us=20001")!=std::string::npos);
    assert(report().find("gate=DONE")!=std::string::npos);
    correct=false;assert(!tick(260000) && !imuOk && report().find("imu=FAIL")!=std::string::npos);
    // Worst-case field lengths, including all flags and large counters.
    Snapshot worst={trace,500,true,UINT_MAX};
    Reading big={ {-32767,-32767,-32767,-32767,-32767,-32767}, 2000000000,UINT_MAX,499,63,REJECTED};
    worst.tr.rejected=big;worst.tr.rejects=worst.tr.resets=UINT_MAX;
    char msg[384];sampleLine(msg,sizeof(msg),"REJECT",big,worst);
    assert(msg[strlen(msg)-1]=='\n');
    assert(!strcmp(barID,"SKIP"));probeDevices();
    assert(answer.find("MAG=40 BAR=50 0x76=50 0x77=NA")!=std::string::npos);
    b76=-1;b77=80;probeDevices();assert(!strcmp(barID,"50") && !strcmp(probeResult,"OK"));
    b77=-1;probeDevices();assert(!strcmp(barID,"NA") && !strcmp(probeResult,"CHECK"));
    b76=0;probeDevices();assert(!strcmp(barID,"00"));
    scl=false;probeDevices();assert(!strcmp(barID,"LOW") && !strcmp(magID,"LOW"));
    puts("PASS 6 gates, simultaneous flags, exact streak loss, repeated rejection, invalid samples, timing gaps, 500-sample recovery, scale, IMU failure, width and barometer states");
}
