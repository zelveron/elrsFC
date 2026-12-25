// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>
#include <math.h>
namespace R1Air {
inline uint16_t u16(const uint8_t *p){return p[0]+256u*p[1];}
inline int s16(const uint8_t *p){int v=u16(p);return v>=32768?v-65536:v;}
inline int s8(uint8_t n){return n>=128?int(n)-256:n;}
inline uint32_t u24(const uint8_t *p){return u16(p)+65536u*p[2];}
// BMP388 datasheet section 9, floating-point compensation. Pressure in Pa.
inline bool compensate(const uint8_t *c,const uint8_t *data,float &temp,float &pressure){
    const double x=double(u24(data+3))-u16(c)*256.0;
    const double t=x*(u16(c+2)*(1.0/1073741824.0) + x*s8(c[4])*(1.0/281474976710656.0));
    const double p=u24(data);
    const double offset=u16(c+11)*8.0+t*(u16(c+13)*(1.0/64.0)+t*(s8(c[15])*(1.0/256.0)+t*s8(c[16])*(1.0/32768.0)));
    const double slope=(s16(c+5)-16384)*(1.0/1048576.0)+t*((s16(c+7)-16384)*(1.0/536870912.0)+
                       t*(s8(c[9])*(1.0/4294967296.0)+t*s8(c[10])*(1.0/137438953472.0)));
    const double result=offset+p*(slope+p*((s16(c+17)+s8(c[19])*t)*(1.0/281474976710656.0)+p*s8(c[20])*(1.0/36893488147419103232.0)));
    if(!(t>=-40 && t<=85 && result>=30000 && result<=125000))return false;
    temp=t;pressure=result;return true;
}
struct Sample {
    uint32_t barMs=0,magMs=0;
    float pressure=0,temp=0,alt=0,field[3]={};
    float climb=0;
    uint8_t address=0,lowMiss=0;
    int16_t barID=-1,magID=-1;
    uint8_t bus=0; // 0 idle, 1 open-drain, 2 peripheral, 3 stuck low
};
struct Sensors {
    Sample value;
    uint8_t trim[21]={};
    float origin=0;
    bool mag=false;
    template<class Bus> void start(Bus &bus){
        value.address=0;value.barID=value.magID=-1;
        uint8_t id;
        for(uint8_t addr=0x76;addr<=0x77;addr++){
            if(!bus.read(addr,0,&id,1))continue;
            value.barID=id;
            if(id==0x50 && bus.read(addr,0x31,trim,21) &&
               bus.write(addr,0x1b,0x03) && bus.write(addr,0x1c,0x02) &&
               bus.write(addr,0x1d,0x04) && bus.write(addr,0x1b,0x33)){
                value.address=addr;break; // pressure x4, temperature x1, 12.5 Hz
            }
        }
        if(bus.read(0x1e,0x4f,&id,1))value.magID=id;
        mag=value.magID==0x40 &&
            bus.write(0x1e,0x62,0x10) && bus.write(0x1e,0x60,0x80); // BDU, 10 Hz
    }
    template<class Bus> void poll(Bus &bus,uint32_t now){
        uint8_t data[6],s;
        const auto addr=value.address;
        if(addr && bus.read(addr,3,&s,1) && (s&0x60)==0x60 && bus.read(addr,4,data,6) &&
           compensate(trim,data,value.temp,value.pressure)){
            if(!origin)origin=value.pressure;
            float alt=44330.f*(1.f-powf(value.pressure/origin,0.190295f));
            unsigned dt=now-value.barMs;
            if(value.barMs && dt>0 && dt<600)value.climb+=.2f*((alt-value.alt)*1000.f/dt-value.climb);
            else value.climb=0;
            value.alt=alt;
            value.barMs=now;
        }
        if(mag && bus.read(0x1e,0x67,&s,1) && (s&8) && bus.read(0x1e,0x68,data,6)){
            for(int i=0;i<3;i++)value.field[i]=0.15f*s16(data+2*i); // microtesla
            value.magMs=now;
        }
    }
};
}
