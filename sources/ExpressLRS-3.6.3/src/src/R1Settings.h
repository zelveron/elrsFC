// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace mini {
// Keep the password a single printable ASCII token in the USB WIFI reply.
inline bool validApKey(const char *s){
    size_t n=0;
    for(;s[n];++n)
        if(n>=63 || s[n]<'!' || s[n]>'~')return false;
    return n>=8;
}
template<typename Store> bool syncApKey(Store &store,const char *key){
    char saved[64]={};
    if(store.getString("wifi",saved,sizeof(saved)) && !strcmp(saved,key))return true;
    return store.putString("wifi",key)==strlen(key) &&
        store.getString("wifi",saved,sizeof(saved)) && !strcmp(saved,key);
}
enum FlightMode : uint8_t { Manual, Gyro, Acro, Level, Hold };
inline const char *modeName(uint8_t m){
    const char *const names[]={"MAN","GYRO","ACRO","LEVEL","HOLD"};
    return m<5?names[m]:"UNKNOWN";
}

// Human-facing channels and connector numbers are one-based. Only standard
// packets refresh all four primary sticks and the CH5 arm bit on every frame.
struct Settings {
    uint8_t input[4]={1,2,3,4};
    uint8_t modeChannel=6, modes[3]={Manual,Gyro,Acro};
    uint8_t port[5]={1,2,3,4,0};  // A E T R and optional second aileron
    uint8_t pilot[5]={0,0,0,0,1}, feedback[5]={0,0,0,0,1};
    uint8_t bank=25, pitch=15, rates[3]={150,100,90}, gain=100;
    // Schema 6 keeps the original 29 bytes as a migration prefix.
    uint8_t airframe=0, flapPort=0, flapChannel=7, flapReverse=0;
    uint8_t differential=0, forward=0, timeout=150, downlink=1;
    uint8_t pid[3][3]={{100,0,0},{100,0,0},{100,0,0}}; // P %, I %/s, D milliseconds
    uint8_t trim[6]={100,100,100,100,100,100}; // 100 = zero
    uint8_t minus[6]={70,70,100,70,70,70},plus[6]={70,70,100,70,70,70}; // 5 us steps
    uint8_t travel[6]={100,100,100,100,100,100};
    uint8_t secondaryPilot=0, secondaryFC=0;
    uint8_t header(unsigned i)const{return i==5?flapPort:port[i];}
    int neutral(unsigned i)const{return (i==2 || (i==4 && airframe==3))?1000:1400+trim[i];}
    bool valid() const {
        unsigned used=0;
        for(auto ch:input){
            if(ch<1 || ch>4 || (used&(1u<<ch)))return false;
            used|=1u<<ch;
        }
        if(modeChannel<6 || modeChannel>12)return false;
        used=0;
        for(auto m:modes){
            if(m>Hold || (used&(1u<<m)))return false;
            used|=1u<<m;
        }
        if(!(used&1))return false; // manual must be reachable
        if(airframe>3 || differential>80 || forward>4 || timeout<60 || timeout>150 ||
           downlink>1 || secondaryPilot>1 || secondaryFC>1 || flapReverse>1 ||
           flapChannel<6 || flapChannel>12 || (flapPort && flapChannel==modeChannel))return false;
        if(airframe==3 && !port[4])return false;
        if(airframe==1 && (port[1] || !port[4]))return false;
        if(airframe!=1 && (!port[1] || !port[3]))return false;
        if(!port[0] || !port[2])return false;
        for(auto &axis:pid)if(axis[0]>200 || axis[1]>100 || axis[2]>30)return false;
        used=0;
        for(int i=0;i<6;i++){
            if(i<5 && (pilot[i]>1 || feedback[i]>1))return false;
            unsigned j=header(i);
            if(j>8 || (j && (used&(1u<<j))))return false;
            if(j)used|=1u<<j;
            if(trim[i]>200 || minus[i]<20 || minus[i]>100 || plus[i]<20 || plus[i]>100 ||
               travel[i]<10 || travel[i]>100)return false;
            if(i==2 && (trim[i]!=100 || minus[i]!=100 || plus[i]!=100 || travel[i]!=100))return false;
            if(i!=2 && !(i==4 && airframe==3) && (neutral(i)-5*minus[i]<1000 || neutral(i)+5*plus[i]>2000))return false;
        }
        for(auto r:rates)if(r<30 || r>240)return false;
        return !feedback[2] && bank>=5 && bank<=45 && pitch>=5 && pitch<=30 && gain>=25 && gain<=150;
    }
    // Strict decimal wire format. Reject extra, missing or overflowing values.
    bool parse(const char *s){
        Settings next;
        auto bytes=reinterpret_cast<unsigned char*>(&next);
        for(unsigned i=0;i<sizeof(next);i++){
            if(*s<'0' || *s>'9')return false;
            unsigned v=0;
            do{v=v*10+(*s++-'0');if(v>255)return false;}while(*s>='0' && *s<='9');
            bytes[i]=uint8_t(v);
            if(i+1<sizeof(next) && *s++!=',')return false;
        }
        if(*s || !next.valid())return false;
        *this=next;return true;
    }
    void csv(char (&buf)[320]) const {
        auto bytes=reinterpret_cast<const unsigned char*>(this);
        int pos=0;
        for(unsigned i=0;i<sizeof(*this);i++)
            pos+=snprintf(buf+pos,sizeof(buf)-pos,"%s%u",i?",":"",unsigned(bytes[i]));
    }
};
static_assert(sizeof(Settings)==72,"Update the settings schema and dashboard together");
struct BootWindow {
    bool seen=false, entered=false;
    bool due(uint32_t uptime,bool connected){
        seen|=connected;
        if(seen || entered || uptime<60000)return false;
        entered=true;return true;
    }
};
}
