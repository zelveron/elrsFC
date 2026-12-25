// SPDX-License-Identifier: GPL-3.0-only
// elrsFC Mini R1. Fixed-wing commissioning controller. Host-testable core.
#pragma once
#include <stdint.h>
#include "R1Settings.h"
#include <math.h>
#include <stdlib.h>

namespace mini {
inline float limit(float a,float m) {return a > m ? m : (a < -m ? -m : a);}

struct V {
    float x,y,z;
    float norm() const {return sqrtf(x*x+y*y+z*z);}
    V operator-(V v) const {return {x-v.x,y-v.y,z-v.z};}
    V operator+(V v) const {return {x+v.x,y+v.y,z+v.z};}
    V operator*(float s) const {return {x*s,y*s,z*s};}
};
inline int polarity(float v) {return v>0?1:-1;}
// Signed forward axis selecting sensor +X,-X,+Y,-Y. Sensor +Z points up for top-up.
struct Mount {
    int forward=1;
    int up=1;
    bool learn(V a) {
        if(a.norm()<0.92f || a.norm()>1.08f || fabsf(a.z)<0.45f) return false;
        if(fabsf(a.x)>0.43f && fabsf(a.y)<0.14f) forward=polarity(a.x);
        else if(fabsf(a.y)>0.43f && fabsf(a.x)<0.14f) forward=2*polarity(a.y);
        else return false;
        up=polarity(a.z);
        return true;
    }
    V frd(V v) const {
        float k=forward>0?1:-1;
        return (forward==1||forward==-1) ? V{k*v.x,-up*k*v.y,-up*v.z}
            : V{k*v.y,up*k*v.x,-up*v.z};
    }
};
// Stored only after an explicit USB commissioning command. The upper bits
// distinguish an R1 profile from erased or unrelated data in NVS.
struct Profile {
    static uint32_t pack(const Mount &m,const int *rev){
        return 0x52413100U | ((m.forward==2 || m.forward==-2)?1:0)
             | (m.forward<0?2:0) | (m.up<0?4:0)
             | (rev[0]<0?8:0) | (rev[1]<0?16:0) | (rev[3]<0?32:0);
    }
    static bool unpack(uint32_t key,Mount &m,int *rev){
        if((key&0xffffffc0U)!=0x52413100U)return false;
        m.forward=(key&1?2:1)*(key&2?-1:1);
        m.up=key&4?-1:1;
        rev[0]=key&8?-1:1; rev[1]=key&16?-1:1; rev[3]=key&32?-1:1;
        return true;
    }
};
#include "R1Estimate.h"
struct Frame {
    uint32_t time=0,count=0,auxTime[7]={};
    uint16_t ch[12]={};
    uint8_t auxSeen=0;
    bool current(int i,uint32_t now) const {
        if(!count || uint32_t(now-time)>=150 || ch[i]<80 || ch[i]>1905)return false;
        return i<5 || ((auxSeen&(1u<<(i-5))) && uint32_t(now-auxTime[i-5])<350);
    }
    bool usable(uint32_t now,int modeIndex=5) const {
        for(int i=0;i<5;i++)if(!current(i,now))return false;
        return current(modeIndex,now);
    }
};
inline int us(int raw) {return 1500+((raw-992)*5)/8;}
inline float stick(int ch){
    float a=limit((ch-992)/820.0f,1.0f);
    return fabsf(a)<0.035f?0:(a-polarity(a)*0.035f)/0.965f;
}

enum Reason : uint8_t { Clear, NoLink, StaleControl, BadIMU, MountUnknown, Envelope, ManualLatch, FlapStale, BadArm };
inline const char *reasonName(unsigned code){
    const char *const codes[]={"OK","NO_LINK","STALE_RC","IMU","MOUNT","ANGLE","MAN_LATCH","FLAP_STALE","ARM_SWITCH"};
    return code<9?codes[code]:"UNKNOWN";
}
struct Output {
    int us[6]={1500,1500,1000,1500,1500,1500};
    int pilot[6]={},correction[6]={};
    uint8_t mode=Manual,requested=Manual,reason=Clear;
    bool twin=false;
    float target[3]={};
    bool linked=false,assist=false,armed=false,ready=false;
    int pulse(int role,bool allowThrottle) const {
        return (role==2 || (role==4 && twin)) && !allowThrottle?1000:us[role];
    }
};
struct RateLoop {
    float integral=0,prev=0,deriv=0;
    bool primed=false;
    // Normalized rates. Filter D on measurement, bound I and stop winding
    // further into saturation. Separate the signed stick and feedback terms.
    void run(float stickIn,float measured,float dt,const uint8_t *g,float &pilot,float &feedback){
        float err=stickIn-measured;
        if(!primed || dt<=0 || dt>.03f){integral=deriv=0;dt=0;primed=true;}
        if(dt>0)deriv+=( (measured-prev)/dt-deriv )*dt/(.025f+dt);
        prev=measured;
        float p=g[0]*.01f, d=limit(deriv*g[2]*.001f,.4f);
        if((p*err+integral-d)*polarity(err)<1.f)
            integral=limit(integral+err*dt*g[1]*.01f,.3f);
        pilot=stickIn*p;
        feedback=-measured*p+integral-d;
    }
};
struct Controller {
    Settings cfg;
    BenchTuning tune;
    float hold[2]={};
    bool capture[2]={},haveLast=false;
    int lastUs[6]={},fromUs[6]={};
    uint32_t changeAt=0;
    bool ramp=false;
    bool armed=false,low=false,permitted=false,fallback=false;
    uint32_t since=0,prevMs=0;
    uint8_t prevMode=Manual;
    RateLoop loop[3];
    int rev[4]={1,1,1,1};
    void clearPID(){for(auto &l:loop)l=RateLoop{};prevMode=Manual;}
    void reset(){ramp=haveLast=false;armed=low=permitted=fallback=false;clearPID();}
    void mix(Output &o,const float *u,const float *v,float flap)const{
        for(int i=0;i<6;i++){
            if(i==2 || (i==4 && cfg.airframe==3) || !cfg.header(i))continue;
            const bool elevon=cfg.airframe==1 && (i==0||i==4);
            const bool tail=cfg.airframe==2 && (i==1||i==3);
            const int axis=(i==1 || tail)?1:i==3?2:0;
            float a=i==5?flap:u[axis], b=i==5?0:v[axis];
            if(elevon || tail){
                int other=elevon?1:2;
                // Roll is primary on the wing. Pitch is primary on a V-tail.
                float side=(i==4 || i==3)?-1.f:1.f;
                a=(a+side*u[other]*(cfg.secondaryPilot?-1:1))*.5f;
                b=(b+side*v[other]*(cfg.secondaryFC?-1:1))*.5f;
            }
            const int linkage=i<4?rev[i]:1;
            float p=a*linkage*((i==5?cfg.flapReverse:cfg.pilot[i])?-1:1);
            float f=i==5?0:b*linkage*(cfg.feedback[i]?-1:1);
            float total=p+f;
            float scale=cfg.travel[i]*.01f*5*(total<0?cfg.minus[i]:cfg.plus[i]);
            if(!elevon && (i==0 || i==4) && total<0)scale*=1-cfg.differential*.01f;
            o.pilot[i]=lroundf(p*scale); o.correction[i]=lroundf(f*scale);
            o.us[i]=cfg.neutral(i)+lroundf(limit(total,1)*scale);
        }
    }
    Output step(uint32_t now,const Frame &f,bool live,const Attitude &att,bool imuOk,bool oriented){
        Output out;out.twin=cfg.airframe==3;
        for(int i=0;i<6;i++)out.us[i]=cfg.neutral(i);
        const int mi=cfg.modeChannel-1;
        out.linked=live && f.usable(now,mi) && uint32_t(now-f.time)<cfg.timeout;
        if(!out.linked){out.reason=live?StaleControl:NoLink;reset();return out;}
        out.requested=out.mode=cfg.modes[f.ch[mi]<660?0:f.ch[mi]>1324?2:1];
        bool healthy=imuOk && att.valid && isfinite(att.pitch) && isfinite(att.roll) &&
            isfinite(att.p) && isfinite(att.q) && isfinite(att.yawRate);
        if(out.mode==Manual && healthy)fallback=false;
        if(!healthy)out.reason=BadIMU;
        else if(out.mode!=Manual && !oriented)out.reason=MountUnknown;
        else if((out.mode==Level || out.mode==Hold) && (fabsf(att.pitch)>65 || fabsf(att.roll)>80))out.reason=Envelope;
        else if(fallback)out.reason=ManualLatch;
        if(out.reason!=Clear){
            // No new arm on bad sensors. Preserve an existing valid RC path.
            if(!armed){reset();return out;}
            fallback=true;out.mode=Manual;
        }
        out.assist=out.mode!=Manual;
        const int raw=f.ch[cfg.input[2]-1];
        const int throttle=cfg.pilot[2]?1984-raw:raw;
        const bool idle=throttle<=256;
        if(f.ch[4]<500){
            armed=false;clearPID();
            if(!idle || out.requested!=Manual || !healthy){reset();return out;}
            if(!low){low=true;since=now;}
            permitted=uint32_t(now-since)>=1000;
        }else if(f.ch[4]>1500){
            if(!armed && permitted && idle && out.requested==Manual && healthy)armed=true;
            low=permitted=false;
        }else {reset();out.reason=BadArm;out.linked=false;}
        out.ready=permitted;out.armed=armed;
        if(!armed){haveLast=ramp=false;return out;}
        float dt=uint32_t(now-prevMs)*.001f;prevMs=now;
        if(out.mode!=prevMode){
            clearPID();capture[0]=capture[1]=true;
            ramp=haveLast && out.mode!=Manual && tune.v[11]>0;
            changeAt=now;
            for(int i=0;i<6;i++)fromUs[i]=lastUs[i];
        }
        prevMode=out.mode;
        const float rates[]={att.p,att.q,att.yawRate};
        const float damping[]={.0048f,.006f,.004f};
        float u[3],v[3]={};
        for(int i=0;i<3;i++){
            int role=i==2?3:i;
            float command=stick(f.ch[cfg.input[role]-1]);
            u[i]=command;
            if(out.mode==Gyro)v[i]=-rates[i]*damping[i];
            else if(out.mode==Acro){
                out.target[i]=command*cfg.rates[i];
                loop[i].run(command,rates[i]/cfg.rates[i],dt,cfg.pid[i],u[i],v[i]);
            }else if((out.mode==Level || out.mode==Hold) && i<2){
                float actual=i?att.pitch:att.roll, bound=i?cfg.pitch:cfg.bank;
                if(out.mode==Hold){
                    if(command!=0)capture[i]=true;
                    else{
                        if(capture[i])hold[i]=limit(actual,bound);
                        capture[i]=false;command=hold[i]/bound;
                    }
                }
                float k=i?.065f:.042f;
                u[i]=command*k*(i?cfg.pitch:cfg.bank);
                v[i]=-k*(i?att.pitch:att.roll)-rates[i]*damping[i];
            }
            float gain=cfg.gain*.0001f*tune.v[i+8];
            if(out.mode==Acro || ((out.mode==Level || out.mode==Hold) && i<2))u[i]*=gain;
            v[i]*=gain;
        }
        float flap=0;
        if(cfg.flapPort){
            if(f.current(cfg.flapChannel-1,now))flap=stick(f.ch[cfg.flapChannel-1]);
            else if(out.reason==Clear)out.reason=FlapStale;
        }
        mix(out,u,v,flap);
        out.us[2]=1500+(int)limit(us(throttle)-1500,500);

        if(out.twin){
            int base=out.us[2],span=base<1500?base-1000:2000-base;
            int delta=lroundf(stick(f.ch[cfg.input[3]-1])*tune.v[12]*.01f*span);
            out.us[2]+=delta;out.us[4]=base-delta;out.pilot[4]=out.us[4]-1000;
        }
        out.pilot[2]=out.us[2]-1000;
        if(now-changeAt>=unsigned(tune.v[11]) || out.mode==Manual)ramp=false;
        for(int i=0;i<6;i++){
            if(ramp && i!=2 && !(i==4 && out.twin) && cfg.header(i)){
                float f=float(now-changeAt)/tune.v[11];
                out.us[i]=fromUs[i]+lroundf(f*(out.us[i]-fromUs[i]));
            }
            lastUs[i]=out.us[i];
        }
        haveLast=true;
        return out;
    }
};
}
