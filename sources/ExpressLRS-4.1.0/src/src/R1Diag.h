// SPDX-License-Identifier: GPL-3.0-only
// Plain data records only. The IMU task never formats sensor lines or waits for USB.
#pragma once
#include "R1Flight.h"
#include <stdio.h>
#include <string.h>
namespace R1Diag {
using mini::V;
enum { RATE=1, GRAV=2, ZLOW=4, XTILT=8, YTILT=16, GAP=32 };
enum Event { EMPTY, PRIME, PASSING, REJECTED, DONE, INVALID16, OUTOFRANGE };
struct Reading {
    int16_t v[6];
    uint32_t ms,dt;
    unsigned before,mask;
    Event event;
    V a() const {return {v[0]/4096.f,v[1]/4096.f,v[2]/4096.f};}
    V w() const {return {v[3]/32.768f,v[4]/32.768f,v[5]/32.768f};}
};
inline int16_t signedWord(const uint8_t *p){
    const int x=256*int(p[0])+int(p[1]);
    return int16_t(x<32768?x:x-65536);
}
inline unsigned failures(V a,V w,uint32_t dt){
    return (w.norm()>3.f?RATE:0) | (fabsf(a.norm()-1.f)>.08f?GRAV:0) |
           (fabsf(a.z)<.96f?ZLOW:0) | (fabsf(a.x)>.10f?XTILT:0) |
           (fabsf(a.y)>.10f?YTILT:0) | (dt>20000?GAP:0);
}
inline const char *describe(const Reading &r,char (&text)[48]){
    const char *const names[]={"NO_DATA","FIRST","PASS","REJECT","DONE","INVALID16","RANGE"};
    if(!r.mask)return names[r.event];
    const char *const codes[]={"GYRO","NORM","Z_LOW","X_TILT","Y_TILT","GAP"};
    text[0]=0;
    for(unsigned i=0;i<6;i++)if(r.mask&(1u<<i)){
        if(text[0])strcat(text,"+");
        strcat(text,codes[i]);
    }
    return text;
}
struct Track {
    Reading live,broken,rejected,skipped;
    unsigned fail[6],rejects,resets,best,notReady,invalid,outside;
    bool primed;
    // On skipped reads the caller preserves the last usable timestamp and streak.
    bool ingest(const uint8_t *b,uint32_t ms,uint32_t dt,unsigned count,bool done){
        live=Reading{};
        live.ms=ms;live.before=count;live.dt=dt;
        bool bad=false;
        for(int i=0;i<6;++i){live.v[i]=signedWord(b+2*i);bad|=(live.v[i]==-32768);}
        if(bad){live.event=INVALID16;++invalid;skipped=live;return false;}
        V a=live.a();
        float norm=a.norm();
        if(norm<.05f || norm>7.95f){live.event=OUTOFRANGE;++outside;skipped=live;return false;}
        if(done){live.event=DONE;return true;}
        if(!primed){primed=true;live.dt=0;live.event=PRIME;return true;}
        live.mask=failures(a,live.w(),dt);
        if(live.mask){
            live.event=REJECTED;
            for(unsigned i=0;i<6;++i)if(live.mask&(1u<<i))++fail[i];
            ++rejects;rejected=live;
            if(count){++resets;broken=live;}
        }else{
            if(count+1>best)best=count+1;
            live.event=(count+1==500)?DONE:PASSING;
        }
        return true;
    }
};
struct Snapshot {
    Track tr;
    unsigned count;
    bool imuOK;
    uint32_t ms;
};
inline void sampleLine(char *p,size_t n,const char *label,const Reading &r,const Snapshot &s){
    char text[48]={},last[48]={};
    if(r.event==EMPTY){
        snprintf(p,n,"# %s NO_DATA imu=%s noReady=%u invalid=%u range=%u\n",
            label,s.imuOK?"READY":"FAIL",s.tr.notReady,s.tr.invalid,s.tr.outside);
        return;
    }
    const V a=r.a(),w=r.w();
    // Uncorrected native sensor XYZ. The reason belongs to this exact reading.
    snprintf(p,n,"# %s ms=%lu age_ms=%lu dt_us=%lu Araw=%d,%d,%d Graw=%d,%d,%d "
        "A_g=%.4f,%.4f,%.4f G_dps=%.3f,%.3f,%.3f |A|=%.4f |G|=%.3f "
        "before=%u gate=%s cal=%u resets=%u rejects=%u last=%s imu=%s\n",
        label,(unsigned long)r.ms,(unsigned long)(s.ms-r.ms),(unsigned long)r.dt,
        r.v[0],r.v[1],r.v[2],r.v[3],r.v[4],r.v[5],
        a.x,a.y,a.z,w.x,w.y,w.z,a.norm(),w.norm(),r.before,describe(r,text),
        s.count,s.tr.resets,s.tr.rejects,s.tr.rejects?describe(s.tr.rejected,last):"NONE",s.imuOK?"READY":"FAIL");
}
inline void reportLine(char *p,size_t n,const Snapshot &s){
    const Track &t=s.tr;
    snprintf(p,n,"# WHY ms=%lu imu=%s cal=%u/500 best=%u resets=%u rejects=%u "
        "GYRO=%u NORM=%u Z_LOW=%u X_TILT=%u Y_TILT=%u GAP=%u noReady=%u invalid=%u range=%u\n",
        (unsigned long)s.ms,s.imuOK?"READY":"FAIL",s.count,t.best,t.resets,t.rejects,
        t.fail[0],t.fail[1],t.fail[2],t.fail[3],t.fail[4],t.fail[5],t.notReady,t.invalid,t.outside);
}
// One callback emits at most one line. The timestamp and counters use one snapshot.
struct Report {
    Snapshot snapshot;
    unsigned page;
    bool next(char *p,size_t n){
        const Track &t=snapshot.tr;
        while(page){
            switch(page++){
            case 1:reportLine(p,n,snapshot);return true;
            case 2:if(t.resets){sampleLine(p,n,"BREAK",t.broken,snapshot);return true;}break;
            case 3:if(t.rejects && !t.rejected.before){sampleLine(p,n,"REJECT",t.rejected,snapshot);return true;}break;
            case 4:if(t.invalid || t.outside){sampleLine(p,n,"SKIP",t.skipped,snapshot);return true;}break;
            case 5:sampleLine(p,n,"NOW",t.live,snapshot);page=0;return true;
            default:page=0;break;
            }
        }
        return false;
    }
};
}
