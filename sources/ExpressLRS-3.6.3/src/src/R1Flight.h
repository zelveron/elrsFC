// SPDX-License-Identifier: GPL-3.0-only
// elrsFC Mini R1. Fixed-wing commissioning controller. Host-testable core.
#pragma once
#include <stdint.h>
#include <math.h>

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
struct Attitude {
    float roll=0,pitch=0,p=0,q=0;
    bool valid=false;
    void update(V a,V w,float dt) {
        const float deg=57.29578f;
        float norm=a.norm();
        bool trusted=norm>0.86f && norm<1.14f;
        float ar=atan2f(-a.y,-a.z)*deg, ap=atan2f(a.x,sqrtf(a.y*a.y+a.z*a.z))*deg;
        if(!valid || dt>0.03f || dt<=0) {
            valid=trusted;
            roll=ar; pitch=ap; p=w.x; q=w.y;
            return;
        }
        const float r=roll/deg;
        float s=sinf(r), c=cosf(r);
        roll+=dt*(w.x+(w.y*s+w.z*c)*tanf(limit(pitch,80)/deg));
        pitch+=dt*(w.y*c-w.z*s);
        while(roll>180)roll-=360;
        while(roll<-180)roll+=360;
        if(trusted){
            float er=ar-roll;
            if(er>180)er-=360;
            if(er<-180)er+=360;
            float blend=dt/(0.42f+dt);
            roll+=blend*er;
            pitch+=blend*(ap-pitch);
        }
        p+=(w.x-p)*dt/(0.024f+dt);
        q+=(w.y-q)*dt/(0.024f+dt);
        valid=isfinite(roll) && isfinite(pitch) && isfinite(p) && isfinite(q);
    }
};
struct Frame {
    uint32_t time=0;
    uint32_t count=0;
    uint16_t ch[6]={};
    bool usable(uint32_t now) const {
        if(!count || (uint32_t)(now-time)>=150) return false;
        for(int i=0;i<6;i++) if(ch[i]<80 || ch[i]>1905) return false;
        return true;
    }
};
inline int us(int raw) {return 1500+((raw-992)*5)/8;}
inline float stick(int ch){
    float a=limit((ch-992)/820.0f,1.0f);
    return fabsf(a)<0.035f?0:(a-polarity(a)*0.035f)/0.965f;
}
struct Output {
    int us[4]={1500,1500,1000,1500};
    bool linked=false,assist=false,armed=false,ready=false;
};
// Throttle interlock. A continuous one-second low switch + low throttle dwell
// and then a deliberate CH5 rising edge are required after every fault.
struct Controller {
    bool armed=false,low=false,permitted=false;
    uint32_t since=0;
    int rev[4]={1,1,1,1};
    void reset(){armed=low=permitted=false;}
    Output step(uint32_t now,const Frame &f,bool live,const Attitude &att,bool imuOk,bool oriented){
        Output out;
        out.linked=live && f.usable(now);
        out.assist=out.linked && f.ch[5]>1300;
        if(!out.linked || !imuOk || !att.valid ||
           (out.assist && (!oriented || fabsf(att.pitch)>65 || fabsf(att.roll)>80))) {
            reset(); return out;
        }
        bool idle=f.ch[2]<=256;
        if(f.ch[4]<500){
            armed=false;
            if(!idle) { reset(); return out; }
            if(!low){low=true;since=now;}
            permitted=(uint32_t)(now-since)>=1000;
        } else if(f.ch[4]>1500){
            if(!armed && permitted && idle) armed=true;
            low=permitted=false;
        } else reset();
        out.ready=permitted; out.armed=armed;
        if(!armed)return out;
        float roll=stick(f.ch[0]),pitch=stick(f.ch[1]),yaw=stick(f.ch[3]);
        if(out.assist) {
            roll=limit(0.042f*(roll*25.0f-att.roll)-0.0048f*att.p,1);
            pitch=limit(0.065f*(pitch*15.0f-att.pitch)-0.0060f*att.q,1);
        }
        out.us[0]=1500+lroundf(350*roll)*rev[0];
        out.us[1]=1500+lroundf(350*pitch)*rev[1];
        out.us[2]=1500+(int)limit(us(f.ch[2])-1500,500);
        out.us[3]=1500+lroundf(350*yaw)*rev[3];
        return out;
    }
};
}
