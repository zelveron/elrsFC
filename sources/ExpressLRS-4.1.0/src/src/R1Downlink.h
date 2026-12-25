// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "R1Telemetry.h"
#include "R1Nav.h"
namespace mini {
inline uint8_t dlCRC(const uint8_t *p,int n){
    uint8_t crc=0;
    while(n--){
        crc^=*p++;
        for(int i=0;i<8;++i)crc=(crc&128)?(crc<<1)^0xd5:crc<<1;
    }
    return crc;
}
inline uint8_t gpsPacket(uint8_t *p,const Position &g){
    p[0]=0xee;p[1]=17;p[2]=2;
    auto pair=[&](unsigned j,uint16_t v){p[j]=v>>8;p[j+1]=uint8_t(v);};
    auto coord=[&](unsigned j,uint32_t v){pair(j,v>>16);pair(j+2,uint16_t(v));};
    coord(3,uint32_t(g.lat));coord(7,uint32_t(g.lon));
    pair(11,lroundf(g.speed*36));pair(13,lroundf(g.course*100));
    pair(15,lroundf(g.alt+1000));p[17]=g.sats;p[18]=dlCRC(p+2,16);
    return 19;
}
// Match bundled ELRS baro/vario format. Attitude yaw is gyro-relative.
inline uint8_t downlink(uint8_t *p,unsigned slot,const Snapshot &s,const R1Air::Sample &air){
    if(!s.out.linked || strcmp(s.state,"RC"))return 0;
    p[0]=0xee;
    auto word=[&](int i,int v){p[i]=uint16_t(v)>>8;p[i+1]=uint8_t(v);};
    if(slot==1 || slot==3){
        if(!s.forward || !s.pose.valid || (strcmp(s.imu,"OK") && strcmp(s.imu,"HOLD")))return 0;
        p[1]=8;p[2]=0x1e;
        word(3,lroundf(limit(s.pose.pitch,180)*174.532925f));
        word(5,lroundf(limit(s.pose.roll,180)*174.532925f));
        word(7,lroundf(limit(s.pose.relativeYaw,180)*174.532925f));
    }else if(slot==2){
        if(!air.barMs || int32_t(s.now-air.barMs)>=600 || int32_t(s.now-air.barMs)<-100)return 0;
        p[1]=6;p[2]=9;
        int dm=lroundf(air.alt*10);
        if(dm< -10000 || dm>=327670)return 0;
        word(3,dm>22767?0x8000|(dm/10):dm+10000);
        word(5,lroundf(limit(air.climb*100,32767)));
    }else{
        p[2]=0x21;
        p[1]=3+snprintf((char*)p+3,16,"%s%s",modeName(s.out.mode),s.out.armed?"":" SAFE");
    }
    p[p[1]+1]=dlCRC(p+2,p[1]-1);
    return p[1]+2;
}
}
