// SPDX-License-Identifier: GPL-3.0-only
// The only inputs are synthetic body accelerations, angular rates and sticks.
// No references to live controller, radio, PWM, storage or output gate.
#pragma once
#include "R1Flight.h"
namespace mini {
struct VirtualRig {
    Controller c;
    Attitude a;
    Frame f;
    Output result;
    uint32_t time=0;
    // A 20 ms zero-order hold on virtual inputs runs five controller ticks.
    void tick(int mode,int x,int y,int z,int t,int faults,V accel,V rates){
        time+=4;
        const bool dwell=time<=1008;
        if(!(faults&1)){
            f.time=time;f.count++;f.auxSeen=127;
            for(auto &stamp:f.auxTime)stamp=time;
            for(auto &ch:f.ch)ch=992;
            int input[]={x,y,dwell?-1000:t*2-1000,z};
            for(int i=0;i<4;++i){
                int k=i==2 && c.cfg.pilot[2]?-1:1;
                f.ch[c.cfg.input[i]-1]=992+k*input[i]*819/1000;
            }
            f.ch[4]=time<=1004?172:1811;
            int m=dwell?0:mode;
            // The simulator's synthetic switch always has a Manual low slot.
            c.cfg.modes[0]=0;c.cfg.modes[1]=m?m:1;c.cfg.modes[2]=m==2?1:2;
            f.ch[c.cfg.modeChannel-1]=m?992:172;
        }
        if(!(faults&2))a.update(accel,rates,.004f);
        result=c.step(time,f,!(faults&1),a,!(faults&2),true);
    }
    bool batch(const int *v){
        // seq, mode, x y z, throttle, faults, ax ay az (mg), p q r (deci-deg/s)
        if(v[0]<0 || v[1]<0 || v[1]>4 || v[5]<0 || v[5]>1000 || v[6]<0 || v[6]>7)return false;
        for(int i=2;i<13;i++)if(v[i]>((i<5)?1000:20000)||v[i]<((i<5)?-1000:-20000))return false;
        if(!v[0]){a=Attitude{};c.reset();f=Frame{};time=0;}
        if(v[0]>1800000 || time!=uint32_t(v[0])*20u)return false;
        V acc={v[7]*.001f,v[8]*.001f,v[9]*.001f};
        V rates={v[10]*.1f,v[11]*.1f,v[12]*.1f};
        if(v[6]&4){rates.x=-rates.x;acc.y=-acc.y;}
        for(int i=0;i<5;i++)tick(v[1],v[2],v[3],v[4],v[5],v[6],acc,rates);
        return true;
    }
    int get(int i)const{
        if(i<0)return 0;
        if(i<6)return result.us[i];
        if(i==6)return int(result.armed);
        if(i==7)return result.reason;
        if(i<11)return lroundf(result.target[i-8]*10);
        if(i==11)return lroundf(a.roll*10);
        if(i==12)return lroundf(a.pitch*10);
        return 0;
    }
};
}
