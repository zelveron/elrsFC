// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "R1Diag.h"
#include "R1Air.h"

namespace mini {
struct Snapshot {
    Frame frame;
    Output out;
    Attitude pose;
    R1Diag::Reading reading;
    uint32_t now,samples,cal,best,rejects,resets,notReady,invalid,range,radioStats;
    int forward,up;
    int8_t linkage[3];
    uint16_t rf;
    uint8_t who;
    const char *state,*imu,*gate;
    bool saved,automatic,tripped,pending;
    uint32_t txCount;
};

// Executed by the USB sender or HTTP task, never by the sensor/control loop.
inline bool telemetry(char *buf,size_t size,const Snapshot &s,const R1Air::Sample &air,const Settings &cfg){
    const auto &f=s.frame;
    const auto &a=s.pose;
    const auto &o=s.out;
    const auto &r=s.reading;
    char config[320],reason[48],bar[72]="null",mag[64]="null";
    cfg.csv(config);
    if(air.barMs && int32_t(s.now-air.barMs)<600 && int32_t(s.now-air.barMs)>-100)
        snprintf(bar,sizeof(bar),"[%.2f,%.2f,%.2f,%d]",air.pressure/100,air.temp,air.alt,air.address);
    if(air.magMs && int32_t(s.now-air.magMs)<600 && int32_t(s.now-air.magMs)>-100)
        snprintf(mag,sizeof(mag),"[%.2f,%.2f,%.2f]",air.field[0],air.field[1],air.field[2]);
    int ch[12]={};
    if(!strcmp(s.state,"RC"))for(int i=0;i<12;++i)if(f.current(i,s.now))ch[i]=us(f.ch[i]);
    const auto &u=o.us,&p=o.pilot,&d=o.correction;
    const int n=snprintf(buf,size,
        "{\"r1\":6,\"elrs\":%d,\"ms\":%lu,\"state\":\"%s\",\"rf\":\"%04X\",\"link\":%d,"
        "\"packets\":%lu,\"age\":%lu,\"lq\":%d,\"rssi\":%d,\"snr\":%d,"
        "\"imu\":\"%s\",\"id\":\"%02X\",\"cal\":%lu,\"best\":%lu,\"samples\":%lu,"
        "\"faults\":[%lu,%lu,%lu,%lu,%lu],\"sampleAge\":%lu,\"dt\":%lu,\"check\":\"%s\","
        "\"raw\":[%d,%d,%d,%d,%d,%d],\"axis\":[%d,%d],\"att\":[%.2f,%.2f,%.2f,%.2f,%.2f],"
        "\"bar\":%s,\"mag\":%s,\"bus\":[%d,%d,%d,%d],\"ch\":[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d],"
        "\"mode\":\"%s\",\"arm\":\"%s\",\"gate\":\"%s\",\"trip\":%d,\"saved\":%d,\"auto\":%d,"
        "\"request\":\"%s\",\"reason\":\"%s\",\"pending\":%d,\"tx\":%lu,\"yaw\":%.2f,"
        "\"out\":[%d,%d,%d,%d,%d,%d],\"pilot\":[%d,%d,%d,%d,%d,%d],\"fc\":[%d,%d,%d,%d,%d,%d],"
        "\"rev\":[%d,%d,%d],\"cfg\":[%s]}\n",
        R1_MAJOR,(unsigned long)s.now,s.state,s.rf,o.linked,
        (unsigned long)f.count,(unsigned long)(f.count?s.now-f.time:0),int(s.radioStats&255),
        -int((s.radioStats>>8)&255),int(int8_t(s.radioStats>>16)),
        s.imu,s.who,(unsigned long)s.cal,(unsigned long)s.best,(unsigned long)s.samples,
        (unsigned long)s.rejects,(unsigned long)s.resets,(unsigned long)s.notReady,(unsigned long)s.invalid,
        (unsigned long)s.range,(unsigned long)(s.now-r.ms),(unsigned long)r.dt,R1Diag::describe(r,reason),
        r.v[0],r.v[1],r.v[2],r.v[3],r.v[4],r.v[5],s.forward,s.up,a.roll,a.pitch,a.p,a.q,a.yawRate,
        bar,mag,air.bus,air.barID,air.magID,air.lowMiss,ch[0],ch[1],ch[2],ch[3],ch[4],ch[5],ch[6],ch[7],ch[8],ch[9],ch[10],ch[11],
        o.linked?modeName(o.mode):"NONE",o.armed?"ARM":o.ready?"READY":"SAFE",s.gate,s.tripped,s.saved,s.automatic,
        o.linked?modeName(o.requested):"NONE",reasonName(o.reason),s.pending,(unsigned long)s.txCount,a.relativeYaw,
        u[0],u[1],u[2],u[3],u[4],u[5],p[0],p[1],p[2],p[3],p[4],p[5],d[0],d[1],d[2],d[3],d[4],d[5],
        s.linkage[0],s.linkage[1],s.linkage[2],config);
    return n>0 && size_t(n)<size;
}
}
