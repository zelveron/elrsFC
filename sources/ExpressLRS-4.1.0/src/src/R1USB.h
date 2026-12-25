// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Mini R1, ESP32-S3, Arduino-ESP32 2.0.17. Native USB Serial/JTAG.
// No HWCDC.begin() or TinyUSB on this endpoint. The application owns EP1.
// One low-priority task transmits short USB packets. The FC never waits for
// a host. Queue only the newest status, including while the USB host is away.
#include <Arduino.h>
#include <esp_system.h>
#include <hal/usb_serial_jtag_ll.h>
#include <atomic>
#include <freertos/queue.h>

namespace R1USB {
struct Line { char text[2112]; };
static bool (*more)(Line &)=nullptr;
static QueueHandle_t latest=nullptr, replies=nullptr;
static std::atomic<uint32_t> stage{0};
static RTC_NOINIT_ATTR volatile uint32_t retained;
static uint32_t prior=0;
static const char *names[]={"unknown","start","settings","imu","optional-i2c","compiled-layout","elrs-config","crsf","devices","binding","radio","radio-timer","start-devices","pwm","fc-task","running","fc-task-failed","STOP-flash-early","STOP-layout","STOP-storage","STOP-flash-radio","STOP-flash-imu","STOP-flash-i2c","STOP-pwm","STOP-radio-init"};
static const char* name(uint32_t id){
    return id<sizeof(names)/sizeof(*names)?names[id]:names[0];
}
static void mark(uint32_t id){
    retained=0x52314200u|id;
    stage.store(id);
}
static const char* reason(){
    switch(esp_reset_reason()){
        case ESP_RST_POWERON:return "power";
        case ESP_RST_EXT:return "external";
        case ESP_RST_SW:return "software";
        case ESP_RST_PANIC:return "panic";
        case ESP_RST_INT_WDT:return "interrupt-wdt";
        case ESP_RST_TASK_WDT:return "task-wdt";
        case ESP_RST_WDT:return "watchdog";
        case ESP_RST_BROWNOUT:return "brownout";
        default:return "other";
    }
}
static void sendTask(void*){
    Line msg={};
    unsigned pos=0,length=0;
    uint32_t lastBoot=0,lastChange=0,lastLive=millis(),lastByte=millis();
    for(;;){
        uint32_t now=millis(),s=stage.load();
        // A partial line from an old USB session is never a current reading.
        if(pos<length && now-lastByte>180){pos=length=0;}
        if(pos==length && usb_serial_jtag_ll_txfifo_writable()){
            pos=length=0;
            if(xQueueReceive(replies,&msg,0)==pdTRUE){
                length=strlen(msg.text);
            }else if(xQueueReceive(latest,&msg,0)==pdTRUE){
                length=strlen(msg.text);
                lastLive=now;
            }else if(s==15 && more && more(msg)){
                length=strlen(msg.text);
            }else if((s!=15 || now-lastLive>=1200) && (s!=lastChange || now-lastBoot>=800)){
                snprintf(msg.text,sizeof(msg.text),"\n# R1-FIX10 v%d stage=%s reset=%s prev=%s ms=%lu%s\n",
                         R1_MAJOR,name(s),reason(),name(prior),(unsigned long)now,s==15?" FC_STATUS_STALLED":"");
                length=strlen(msg.text);lastBoot=now;lastChange=s;
            }
        }
        if(pos<length && usb_serial_jtag_ll_txfifo_writable()){
            unsigned amount=length-pos;
            if(amount>60)amount=60;
            unsigned n=usb_serial_jtag_ll_write_txfifo((const uint8_t*)msg.text+pos,amount);
            if(n){usb_serial_jtag_ll_txfifo_flush();pos+=n;lastByte=now;}
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}
static bool start(bool (*callback)(Line &)=nullptr){
    more=callback;
    if(esp_reset_reason()!=ESP_RST_POWERON && (retained&0xffffff00u)==0x52314200u)prior=retained&255u;
    mark(1);
    // The ROM and ESP-IDF secondary console already use the integrated PHY.
    usb_serial_jtag_ll_enable_bus_clock(true);
    usb_serial_jtag_ll_enable_pad(true);
    latest=xQueueCreate(1,sizeof(Line));
    replies=xQueueCreate(3,sizeof(Line));
    return latest && replies && xTaskCreatePinnedToCore(sendTask,"R1USB",10240,nullptr,1,nullptr,0)==pdPASS;
}
static void reply(const char *s){
    Line ack={};
    snprintf(ack.text,sizeof(ack.text),"# %s\n",s);
    xQueueSend(replies,&ack,0);
}
static void publish(const Line &msg){xQueueOverwrite(latest,&msg);}
static int get(){
    uint8_t b=0;
    return usb_serial_jtag_ll_read_rxfifo(&b,1)==1?(int)b:-1;
}
}
