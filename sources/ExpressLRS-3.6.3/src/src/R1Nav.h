// SPDX-License-Identifier: GPL-3.0-only
// M80Q receiver. No state in this file can write to real control outputs.
#pragma once
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "R1Flight.h"
namespace mini {
struct Position {
    int32_t lat=0,lon=0; // 1e-7 degree
    float alt=0,speed=0,course=-1,hdop=-1,accuracy=-1;
    uint32_t stamp=0,utc=0,good=0,bad=0;
    uint8_t sats=0,source=0;
    bool valid=false;
    bool fresh(uint32_t now)const{return valid && uint32_t(now-stamp)<2200;}
};
class Receiver {
    char text[120]={},ggaUtc[7]={},rmcUtc[7]={};
    uint8_t n=0,state=0,cls=0,id=0,ckA=0,ckB=0,buf[92]={};
    uint16_t len=0,pos=0;
    uint32_t ggaStamp=0,rmcStamp=0;
    bool haveGga=false,haveRmc=false;
    Position gga,rmc;
    void add(uint8_t b){ckA+=b;ckB+=ckA;}
    static int32_t i32(const uint8_t *p){
        return int32_t(uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24);
    }
    static bool numeric(const char *s,double &x){
        if(!*s || (*s!='-' && (*s<'0'||*s>'9')))return false;
        char *end;x=strtod(s,&end);return !*end&&isfinite(x);
    }
    static bool coord(const char *s,const char *h,bool lat,int32_t &out){
        double d; if(!numeric(s,d)||d<0||d>18060||!h[0]||h[1])return false;
        const char *sides=lat?"NS":"EW";
        if(h[0]!=sides[0]&&h[0]!=sides[1])return false;
        int degrees=int(d/100);double m=d-100*degrees;
        d=degrees+m/60;
        if(m>=60 || d>(lat?90:180))return false;
        out=int32_t(lround(d*1e7))*(h[0]==sides[1]?-1:1);return true;
    }
    void apply(Position p,uint32_t now){
        p.valid=p.valid && p.sats>=4 && p.lat>=-900000000 && p.lat<=900000000 &&
            p.lon>=-1800000000 && p.lon<=1800000000 && p.alt>=-1000 && p.alt<50000 &&
            p.speed>=0 && p.speed<500 && p.course>=-1 && p.course<=360;
        p.good=fix.good+1;p.bad=fix.bad;p.stamp=now;fix=p;
    }
    void decodeUbx(uint32_t now){
        if(cls!=1||id!=7||len!=92)return;
        Position p;p.source=2;
        p.valid=buf[20]==3 && (buf[21]&1);p.sats=buf[23];p.lon=i32(buf+24);p.lat=i32(buf+28);
        p.alt=i32(buf+36)*.001f;p.accuracy=i32(buf+40)*.001f;p.speed=i32(buf+60)*.001f;
        p.course=i32(buf+64)*1e-5f;if(p.course<0)p.course+=360;
        p.valid=p.valid&&p.accuracy>=0&&p.accuracy<=50;
        p.utc=(buf[11]&2)?10000*buf[8]+100*buf[9]+buf[10]:999999;
        haveGga=haveRmc=false;apply(p,now);
    }
    static int nibble(char x){return x>='0'&&x<='9'?x-'0':x>='A'&&x<='F'?x-'A'+10:-1;}
    void sentence(uint32_t now){
        text[n]=0;
        char *star=strchr(text,'*');
        if(!star||strlen(star)!=3){++fix.bad;return;}
        int sum=0;for(char *a=text;a<star;a++)sum^=*a;
        if(nibble(star[1])!=sum/16||nibble(star[2])!=sum%16){++fix.bad;return;}
        *star=0;char *f[24]={text};int count=1;
        for(char *a=text;a<star && count<24;a++)if(*a==','){*a=0;f[count++]=a+1;}
        if(strlen(f[0])!=5)return;
        bool g=!strcmp(f[0]+2,"GGA");
        if(!g&&strcmp(f[0]+2,"RMC"))return;
        if(fix.source==2&&now-fix.stamp<1600)return;
        if(count<10 || strlen(f[1])<6 || strspn(f[1],"0123456789")!=6){
            ++fix.bad;fix.valid=false;return;
        }
        Position p;double a=0,b=0,c=0;
        int j=g?2:3;
        bool coords=coord(f[j],f[j+1],true,p.lat)&&coord(f[j+2],f[j+3],false,p.lon);
        if(g){
            haveGga=coords && (!strcmp(f[6],"1")||!strcmp(f[6],"2")||!strcmp(f[6],"4")||!strcmp(f[6],"5"))
                && numeric(f[7],a)&&a>=4&&a<=99&&numeric(f[8],b)&&b>0&&b<=10&&numeric(f[9],c)&&c>=-1000&&c<50000;
            if(!haveGga){fix.valid=false;return;}
            p.sats=uint8_t(a);p.hdop=b;p.alt=c;gga=p;ggaStamp=now;memcpy(ggaUtc,f[1],6);
        }else{
            haveRmc=coords && !strcmp(f[2],"A") && numeric(f[7],a) && a>=0 && a<970 &&
                (!*f[8]||(numeric(f[8],b)&&b>=0&&b<=360));
            if(!haveRmc){fix.valid=false;return;}
            p.speed=a*.514444;p.course=*f[8]?float(b):-1;rmc=p;rmcStamp=now;memcpy(rmcUtc,f[1],6);
        }
        if(haveGga&&haveRmc&&!strcmp(ggaUtc,rmcUtc)&&now-ggaStamp<1200&&now-rmcStamp<1200){
            haveGga=haveRmc=false;
            gga.source=1;gga.utc=atoi(ggaUtc);gga.speed=rmc.speed;gga.course=rmc.course;
            gga.valid=llabs((int64_t)gga.lat-rmc.lat)<1000 && llabs((int64_t)gga.lon-rmc.lon)<1000;
            apply(gga,now);
        }
    }
public:
    Position fix;
    void push(uint8_t b,uint32_t now){
        if(state<2 && b=='$'){n=0;state=1;return;}
        if(state<2 && b==0xb5){state=2;return;}
        switch(state){
        case 0:break;
        case 1:
            if(b=='\r'||b=='\n'){sentence(now);state=0;}
            else if(n>=sizeof(text)-1||b<32||b>126){state=0;++fix.bad;}
            else text[n++]=char(b);
            break;
        case 2:state=b==0x62?3:0;ckA=ckB=0;break;
        case 3:add(b);cls=b;state++;break;
        case 4:add(b);id=b;state++;break;
        case 5:add(b);len=b;state++;break;
        case 6:add(b);len|=uint16_t(b)<<8;pos=0;state=len>1024?0:len?7:8;break;
        case 7:add(b);if(pos<sizeof(buf))buf[pos]=b;if(++pos==len)state++;break;
        case 8:if(b!=ckA){++fix.bad;state=0;}else state++;break;
        case 9:if(b==ckB)decodeUbx(now);else ++fix.bad;state=0;break;
        }
    }
};
struct Compass {
    int16_t raw[3]={};
    uint32_t stamp=0;
    bool ready=false;
    bool unpack(const uint8_t *b,uint8_t status,uint32_t now){
        if((status&3)!=1){if(status&2)ready=false;return false;}
        for(int i=0;i<3;i++)raw[i]=int16_t(b[2*i]+256*b[2*i+1]);
        stamp=now;ready=raw[0]||raw[1]||raw[2];return ready;
    }
    // Retain adequate calibration range at 0.3 uT/LSB. The dashboard and the
    // calibration store both use these scaled IST counts (4 per native LSB).
    bool unpackIst(const uint8_t *b,uint8_t status,uint32_t now){
        ready=false;
        if((status&3)!=1||(b[6]&8))return false;
        int16_t v[3];
        for(int i=0;i<3;i++){
            int a=int16_t(b[2*i]+256*b[2*i+1]);
            if(a < -5000 || a>5000)return false;
            v[i]=int16_t(a*4);
        }
        if(!(v[0]||v[1]||v[2]))return false;
        memcpy(raw,v,sizeof(v));stamp=now;ready=true;return true;
    }
    float heading(const BenchTuning& k,const Attitude &a,uint32_t now)const{
        if(!ready||now-stamp>350||!a.valid||!k.v[16]||fabsf(a.pitch)>75)return -1;
        float v[3];
        for(int i=0;i<3;i++)v[i]=float(raw[i]-k.v[13+i])/k.v[16+i];
        float norm=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
        if(norm<.36f||norm>1.96f)return -1;
        constexpr float rad=.01745329252f;
        float r=a.roll*rad,p=a.pitch*rad,yaw=k.v[19]*rad;
        float x=v[0]*cosf(yaw)-v[1]*sinf(yaw), y=v[1]*cosf(yaw)+v[0]*sinf(yaw);
        float n=x*cosf(p)+sinf(p)*(y*sinf(r)+v[2]*cosf(r)),e=y*cosf(r)-v[2]*sinf(r);
        if(n*n+e*e<.01f)return -1;
        float angle=atan2f(-e,n)/rad;
        return angle<0?angle+360:angle;
    }
};
// Only configure a known identity on the dedicated J12 bus. Neither bus
// transaction nor compass math runs on the physical controller's task.
struct ExternalMag {
    uint8_t address=0;
    uint32_t attempt=0,readAt=0;
    template<class Bus>
    void poll(Bus &bus,Compass &c,uint32_t now){
        if(!address){
            if(attempt && uint32_t(now-attempt)<2500)return;
            attempt=now;readAt=now;c.ready=false;c.stamp=0;
            uint8_t id=0;
            if(bus.read(0x0d,0x0d,&id,1)&&id==0xff){
                if(bus.write(0x0d,11,1)&&bus.write(0x0d,9,0x15))address=0x0d;
            }else if(bus.read(0x0e,0,&id,1)&&id==0x10){
                if(bus.write(0x0e,0x0a,0)&&bus.write(0x0e,0x42,0xc0)&&
                   bus.write(0x0e,0x41,0x24)&&bus.write(0x0e,0x0a,1))address=0x0e;
            }
            return;
        }
        if(uint32_t(now-readAt)<40)return;
        readAt=now;
        uint8_t st=0,v[7]={};
        bool ist=address==0x0e;
        bool ok=bus.read(address,ist?2:6,&st,1);
        if(ok&&(st&3)){
            ok=bus.read(address,ist?3:0,v,ist?7:6);
            if(ok&&ist){
                c.unpackIst(v,st,now);
                ok=bus.write(address,0x0a,1);
            }else if(ok)c.unpack(v,st,now);
        }
        if(!ok || uint32_t(now-(c.stamp?c.stamp:attempt))>4000){
            c.ready=false;address=0;attempt=now;
        }
    }
};

}
