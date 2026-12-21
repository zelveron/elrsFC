// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Bench-only ID reads for the two optional chips. No I2C controller at boot.
// Open-drain only. If either line is low while idle, leave both as inputs.
// Stop clock stretching after a bounded interval. No writes to sensor settings.
namespace R1Probe {
constexpr int dataPin=33, clkPin=34;
inline void pause(){delayMicroseconds(6);}
inline void drive(int p,bool release){digitalWrite(p,release?HIGH:LOW);pause();}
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
inline bool readByte(uint8_t &v){
    uint8_t result=0;
    drive(dataPin,true);
    for(int i=0;i<8;++i){
        if(!high())return false;
        result=uint8_t(result*2+digitalRead(dataPin));drive(clkPin,false);
    }
    if(!high())return false; // final NACK
    drive(clkPin,false);v=result;return true;
}
inline void idle(){pinMode(dataPin,INPUT);pinMode(clkPin,INPUT);pause();}
inline bool readID(uint8_t a,uint8_t r,uint8_t &v){
    v=0;
    if(!digitalRead(dataPin)||!digitalRead(clkPin))return 0;
    digitalWrite(clkPin,HIGH);digitalWrite(dataPin,HIGH);
    pinMode(clkPin,OUTPUT_OPEN_DRAIN);pinMode(dataPin,OUTPUT_OPEN_DRAIN);
    bool ok=start() && writeByte(a<<1) && writeByte(r) && start() && writeByte((a<<1)|1) && readByte(v);
    drive(clkPin,false);drive(dataPin,false);bool stop=high();drive(dataPin,true);
    idle();return ok && stop;
}
inline uint8_t id(uint8_t a,uint8_t r){
    uint8_t v=0;return readID(a,r,v)?v:0;
}
}
