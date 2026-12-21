// SPDX-License-Identifier: GPL-3.0-only
// Compile real R1USB.h with a mock clock, one-slot queues and an EP1 FIFO.
#include <cstdint>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <deque>
#include <string>
#include <algorithm>
#define RTC_NOINIT_ATTR
#define R1_MAJOR 3
#define pdPASS 1
#define pdTRUE 1
#define pdMS_TO_TICKS(n) n
enum { ESP_RST_POWERON,ESP_RST_EXT,ESP_RST_SW,ESP_RST_PANIC,ESP_RST_INT_WDT,ESP_RST_TASK_WDT,ESP_RST_WDT,ESP_RST_BROWNOUT };
static uint32_t clock_ms,stop_time;
static int reset_type=ESP_RST_POWERON;
static int esp_reset_reason(){return reset_type;}
static uint32_t millis(){return clock_ms;}
struct Stop {};
static void vTaskDelay(int t){clock_ms+=t;if(clock_ms>=stop_time)throw Stop{};}
static std::string wire,input;
static bool online=false;
static void usb_serial_jtag_ll_enable_bus_clock(bool){}
static void usb_serial_jtag_ll_enable_pad(bool){}
static bool usb_serial_jtag_ll_txfifo_writable(){return online;}
static unsigned usb_serial_jtag_ll_write_txfifo(const uint8_t *b,unsigned len){
    assert(online && len>0 && len<64);
    auto n=std::min(17u,len);
    wire.append((const char*)b,n);
    return n;
}
static void usb_serial_jtag_ll_txfifo_flush(){}
static unsigned usb_serial_jtag_ll_read_rxfifo(uint8_t *b,unsigned len){
    assert(len==1);
    if(input.empty())return 0;
    *b=input.front();input.erase(0,1);
    return 1;
}
using QueueHandle_t=std::deque<std::string>*;
static QueueHandle_t xQueueCreate(int,int){return new std::deque<std::string>;}
static void xQueueSend(QueueHandle_t q,const void* p,int){q->emplace_back((const char*)p);}
static void xQueueOverwrite(QueueHandle_t q,const void* p){q->clear();xQueueSend(q,p,0);}
static int xQueueReceive(QueueHandle_t q,void* p,int){
    if(q->empty())return 0;
    assert(q->front().size()<384);
    strcpy((char*)p,q->front().c_str());q->pop_front();return 1;
}
static int xTaskCreatePinnedToCore(void (*)(void*),const char*,int,void*,int,void*,int){return pdPASS;}
#include "R1USB.h"
static void run(unsigned ms){
    stop_time=clock_ms+ms;
    try{R1USB::sendTask(nullptr);}catch(Stop&){}
}
static bool extra(R1USB::Line &line){
    static unsigned step=0;
    if(step++==0){strcpy(line.text,"# RAW Araw=0,0,4096 Graw=-234,3,0\n");return true;}
    if(step==2){strcpy(line.text,"# WHY cal=500/500 resets=0 rejects=0\n");return true;}
    return false;
}
int main(){
    using namespace R1USB;
    assert(start());
    mark(10);online=true;run(900);
    assert(wire.find("stage=radio reset=power")!=std::string::npos);
    mark(15);online=false;wire.clear();
    Line l={};strcpy(l.text,"OLD");publish(l);run(1500);
    assert(wire.empty());
    std::string live=std::string("R1 v3 RF=")+std::string(299,'X')+"\n";
    strcpy(l.text,live.c_str());publish(l);reply("Pins locked");online=true;run(300);
    assert(wire=="# Pins locked\n"+live);
    input="off\n";assert(get()=='o' && get()=='f' && get()=='f' && get()=='\n' && get()==-1);
    wire.clear();run(1800);
    assert(wire.find("FC_STATUS_STALLED")!=std::string::npos);
    delete replies;delete latest;
    reset_type=ESP_RST_PANIC;
    assert(start(extra));assert(prior==15 && !strcmp(reason(),"panic"));
    wire.clear();mark(15);publish(l);run(350);
    assert(wire==live+"# RAW Araw=0,0,4096 Graw=-234,3,0\n# WHY cal=500/500 resets=0 rejects=0\n");
    delete replies;delete latest;
    puts("PASS startup, disconnected host, recent status, reply priority, short FIFO writes, input, stall and reset history");
}
