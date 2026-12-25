// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdio>
#include <cstdint>
#include "R1Checks.h"
#define PLATFORM_ESP32 1
struct FakePort {
    int reads=0,writes=0;
    void processSerialInput(){++reads;}
    int getMaxSerialWriteSize(){return 77;}
    void sendQueuedData(int size){assert(size==77);++writes;}
};
struct Interface { FakePort **io=nullptr; };
Interface serial0,serial1;
// Generated from the actual receiver sources by tests/run.sh
#include "serial_handler.inc"
static unsigned ticks;
enum {LOW=0,INPUT=1,HIGH=1,OUTPUT_OPEN_DRAIN=19};
static bool stuck=false;
static unsigned changes=0;
static void delayMicroseconds(int t){ticks+=t;}
static unsigned micros(){return ++ticks;}
static int digitalRead(int p){return stuck && p==34?0:1;}
static void digitalWrite(int,int){++changes;}
static void pinMode(int,int){}
#include "R1Probe.h"
int main(){
    handleSerialIO(); // same null pointer as the original panic
    FakePort fake;
    FakePort *p=nullptr;
    serial0.io=&p;handleSerialIO();
    p=&fake;handleSerialIO();
    assert(fake.reads==1 && fake.writes==1);
    serial0.io=nullptr;serial1.io=&p;handleSerialIO();
    assert(fake.reads==2 && fake.writes==2);
    uint32_t saved[6]={},header[6]={0x3f0205e9,0,0,9,0,0};int reads=0;
    auto reader=[&](uint32_t addr,uint32_t *dst,size_t count){
        assert(addr==0x10000 && count==24);++reads;memcpy(dst,header,count);return true;
    };
    assert(R1Checks::imageHeader(reader,saved,true) && reads==3);
    assert(R1Checks::imageHeader(reader,saved,false));
    header[0]=0xffffffff;
    assert(!R1Checks::imageHeader(reader,saved,false));
    header[0]=0x3f0205e9;header[1]=1;
    assert(!R1Checks::imageHeader(reader,saved,false));
    header[3]=5;assert(!R1Checks::imageHeader(reader,saved,true));
    assert(!R1Checks::imageHeader([](uint32_t,uint32_t*,size_t){return false;},saved,true));
    uint8_t id=0;
    stuck=true;
    assert(!R1Probe::readID(0x1e,0x4f,id) && changes==0);
    assert(!R1Probe::high() && ticks<150);
    stuck=false;
    assert(!R1Probe::readID(0x1e,0x4f,id) && changes>1 && ticks<1000);
    puts("PASS receiver null context, null port, valid services, invalid and inconsistent header, I2C low / timeout / NACK");
}
