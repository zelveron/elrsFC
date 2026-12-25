// SPDX-License-Identifier: GPL-3.0-only
// Only the 250 Hz task owns this session. Commands address roles, never GPIOs.
#pragma once
#include "R1Flight.h"
namespace mini {
struct ServoTest {
    enum Phase : uint8_t { Idle, Settling, Running, Stopped };
    enum Cause : uint8_t { Ok, UserStop, Expired, Radio, Interlock, Packet, Motion, Limit, Fault };
    uint32_t ticket=0,started=0,heard=0,echo=0;
    Phase phase=Idle;
    Cause cause=Ok;
    bool radio=false,confirmed=false;
    int target[6]={},position[6]={};
    bool active()const{return phase==Settling||phase==Running;}
    bool latched()const{return phase!=Idle;}
    static bool motor(const Settings &c,int i){return i==2 || (i==4 && c.airframe==3);}
    static bool surface(const Settings &c,int i){return i>=0&&i<6&&c.header(i)&&!motor(c,i);}
    static int extent(const Settings &c,int i,bool positive){
        return (5*(positive?c.plus[i]:c.minus[i])*c.travel[i]+50)/100;
    }
    void stop(Cause why){
        if(latched())phase=Stopped;
        cause=why;confirmed=false;
        if(++ticket==0)++ticket;
    }
    static bool number(const char *&p,uint32_t &n,bool last){
        n=0;
        if(*p<'0'||*p>'9')return false;
        do{
            unsigned d=*p++-'0';
            if(n>(UINT32_MAX-d)/10)return false;
            n=10*n+d;
        }while(*p>='0'&&*p<='9');
        if(last)return *p==0;
        return *p++==',';
    }
    // The status time is supplied by the board, independent of the PC clock.
    // A stale browser or a USB buffer full of repeats cannot extend the lease.
    bool packet(const char *p,uint32_t now,const Settings &c,bool begin,bool eligible){
        uint32_t id=0,stamp=0;
        if(!eligible || !number(p,id,false)||!id||id!=ticket||!number(p,stamp,false) ||
           uint32_t(now-stamp)>320 || !c.valid())return false;
        if(begin){
            uint32_t mode=0;
            if(active()||!number(p,mode,true)||mode>1)return false;
            phase=Settling;cause=Ok;radio=mode;confirmed=false;started=now;
            for(int i=0;i<6;i++){position[i]=motor(c,i)?0:c.neutral(i);target[i]=0;}
        }else{
            if(!active() || uint32_t(now-heard)>=400 || int32_t(stamp-echo)<=0)return false;
            int next[6];
            for(int i=0;i<6;i++){
                const bool neg=*p=='-';if(neg)++p;
                uint32_t n=0;
                if(!number(p,n,i==5)||n>1000||(n && (radio||!surface(c,i)||phase!=Running)))return false;
                next[i]=neg?-int(n):int(n);
            }
            memcpy(target,next,sizeof(next));confirmed=true;
        }
        heard=now;echo=stamp;
        return true;
    }
    // Direct requires the radio to stay absent. Transmitter control never arms
    // the flight controller. Use only the existing Manual surface mixer.
    bool step(uint32_t now,const Controller &fc,const Frame &f,bool live,bool waiting,
              bool safe,Output &out){
        const Settings &c=fc.cfg;
        out=Output{};out.twin=c.airframe==3;
        for(int i=0;i<6;i++)out.us[i]=motor(c,i)?0:c.neutral(i);
        out.linked=live&&f.usable(now,c.modeChannel-1)&&uint32_t(now-f.time)<c.timeout;
        if(!active())return false;
        if(!safe){stop(Interlock);return false;}
        if(uint32_t(now-heard)>=400){stop(Expired);return false;}
        if(uint32_t(now-started)>=120000){stop(Limit);return false;}
        if(radio){
            if(!out.linked || (c.flapPort&&!f.current(c.flapChannel-1,now))){stop(Radio);return false;}
            int m=f.ch[c.modeChannel-1],raw=f.ch[c.input[2]-1];
            if(f.ch[4]>=500 || (c.pilot[2]?1984-raw:raw)>256 ||
               c.modes[m<660?0:m>1324?2:1]!=Manual){stop(Motion);return false;}
            float u[]={stick(f.ch[c.input[0]-1]),stick(f.ch[c.input[1]-1]),stick(f.ch[c.input[3]-1])};
            const float zero[3]={};
            fc.mix(out,u,zero,c.flapPort?stick(f.ch[c.flapChannel-1]):0);
        }else if(!waiting||live){stop(Radio);return false;}
        if(phase==Settling){
            // Require at least one fresh round trip, a quiet gate and neutral
            // surface registers before the first physical enable.
            if(!confirmed || uint32_t(now-started)<(radio?1000u:80u))return false;
            phase=Running;
        }
        for(int i=0;i<6;i++){
            if(!surface(c,i))continue;
            int mid=c.neutral(i);
            int requested=radio?out.us[i]:mid+lroundf(target[i]*extent(c,i,target[i]>0)/1000.f);
            int high=mid+extent(c,i,true),low=mid-extent(c,i,false);
            if(requested<low)requested=low;
            if(requested>high)requested=high;
            // A single 4 ms tick can change travel by at most 4 us.
            int d=requested-position[i];
            position[i]+=d>4?4:d< -4?-4:d;
            out.us[i]=position[i];out.pilot[i]=position[i]-mid;
        }
        return true;
    }
};
}
