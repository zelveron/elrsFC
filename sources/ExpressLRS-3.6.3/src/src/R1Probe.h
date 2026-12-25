// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Bounded transactions for the two optional chips. No I2C controller at boot.
// Open-drain only. If either line is low while idle, leave both as inputs.
// Stop clock stretching after a bounded interval. The legacy probe only reads IDs.
namespace R1Probe {
constexpr int dataPin=33, clkPin=34;
inline void pause(){delayMicroseconds(6);}
// Observe actual low phases without introducing extra edges on the bus.
static uint8_t lowMiss=0;
inline void drive(int p,bool release){
    digitalWrite(p,release?HIGH:LOW);pause();
    if(!release && digitalRead(p))lowMiss|=p==dataPin?1:2;
}
inline bool high(){
    drive(clkPin,true);
    uint32_t t=micros();
    while(!digitalRead(clkPin))if(uint32_t(micros()-t)>80)return false;
    pause();return true;
}
inline bool start(){
    drive(dataPin,true);
    if(!high() || !digitalRead(dataPin))return false;
    drive(dataPin,false);drive(clkPin,false);return true;
}
inline bool writeByte(uint8_t value){
    for(int i=7;i>=0;--i){
        drive(dataPin,(value>>i)&1);
        if(!high())return false;
        drive(clkPin,false);
    }
    drive(dataPin,true);
    if(!high())return false;
    bool ack=!digitalRead(dataPin);drive(clkPin,false);return ack;
}
inline bool readByte(uint8_t &v,bool last=true){
    uint8_t result=0;
    drive(dataPin,true);
    for(int i=0;i<8;++i){
        if(!high())return false;
        result=uint8_t(result*2+digitalRead(dataPin));drive(clkPin,false);
    }
    drive(dataPin,last); // ACK intermediate bytes, NACK last
    if(!high())return false;
    drive(clkPin,false);v=result;return true;
}
inline void idle(){pinMode(dataPin,INPUT);pinMode(clkPin,INPUT);pause();}
struct Bus {
    bool transfer(uint8_t a,uint8_t r,uint8_t *data,unsigned n,bool reading){
        idle();
        if(!digitalRead(dataPin)||!digitalRead(clkPin))return false;
        digitalWrite(clkPin,HIGH);digitalWrite(dataPin,HIGH);
        pinMode(clkPin,OUTPUT_OPEN_DRAIN);pinMode(dataPin,OUTPUT_OPEN_DRAIN);
        bool ok=start() && writeByte(a<<1) && writeByte(r);
        if(ok && reading)ok=start() && writeByte((a<<1)|1);
        for(unsigned i=0;ok && i<n;++i)
            ok=reading?readByte(data[i],i+1==n):writeByte(data[i]);
        drive(clkPin,false);drive(dataPin,false);bool stop=high();drive(dataPin,true);
        idle();return ok && stop;
    }
    bool read(uint8_t a,uint8_t r,uint8_t *d,unsigned n){return transfer(a,r,d,n,true);}
    bool write(uint8_t a,uint8_t r,uint8_t v){return transfer(a,r,&v,1,false);}
};
inline bool readID(uint8_t a,uint8_t r,uint8_t &v){
    return Bus{}.read(a,r,&v,1);
}
}
