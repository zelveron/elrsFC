// SPDX-License-Identifier: GPL-3.0-only
// Mini R1 integration. ExpressLRS retains FSPI, radio IRQ, timing and CRSF UART0.
// A separate 250 Hz task owns HSPI, PWM and the native USB commissioning port.
#include "R1Board.h"
#include "R1Flight.h"
#include "R1Sim.h"
#include "R1ServoTest.h"
#include "R1Nav.h"
#include <driver/uart.h>
#include "R1Diag.h"
#include <SPI.h>
#include <nvs.h>
#include "R1Probe.h"
#include "R1AuxBus.h"
#include "R1Checks.h"
#include "R1USB.h"
#include <Preferences.h>
#include <esp_timer.h>
#include <driver/gpio.h>
#include <atomic>
#include <WiFi.h>
#include "options.h"
#include <esp_wifi.h>
#include <esp_netif.h>
#include <ESPAsyncWebServer.h>
#include "R1Page.h"
#include "R1Downlink.h"
using namespace mini;
volatile uint16_t r1RadioVersion=0;
namespace {
constexpr int GATE=3, GREEN=47, IMU_CS_R1=38, LCD_CS_R1=40;
constexpr int outputs[8]={21,5,6,7,8,9,10,11};

enum State : uint8_t { WAIT, BIND, BAD_RF, WRONG_MODEL, RC };
std::atomic<uint8_t> state{WAIT};
std::atomic<bool> bindNow{false},trip{false};
std::atomic<uint32_t> lastFeed{0};
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
Frame received;
SPIClass sensors(HSPI);
Controller fc;
ServoTest surfaceTest;
std::atomic<bool> testBoot{false};
Attitude att;
Mount mount;
bool profile=false,standalone=false,benchTested=false;
#include "R1Support.h"
#include "R1Lab.h"
#include "R1NavTask.h"
bool extended(char *buf,size_t capacity,const Snapshot &s){
    LabStatus v={};
    if(!xQueuePeek(labStatus,&v,0))return false;
    auto& m=v.timing;
    int at=int(strlen(buf))-2;
    if(at<1 || buf[at]!='}')return false;
    int n=snprintf(buf+at,capacity-at,",\"build\":10,\"perf\":[%u,%u,%u,%u,%u,%u,%u,%u,%u],\"hz\":%.1f,\"demand\":[%.1f,%.1f,%.1f],\"hil\":%d,\"st\":[%u,%u,%u,%u]}",
        unsigned(m.ticks),unsigned(m.avg),unsigned(m.peak),unsigned(m.worst),unsigned(m.late),unsigned(m.over),
        unsigned(m.minStack),unsigned(ESP.getFreeHeap()),unsigned(m.count),v.hz,v.demand[0],v.demand[1],v.demand[2],int(labLocked.load()),
        unsigned(v.ticket),unsigned(v.phase),unsigned(v.cause),unsigned(v.radio));
    if(n<1 || size_t(at+n+2)>capacity)return false;
    return navJson(buf+at+n-1,capacity-at-n+1,s);
}
Preferences pref;
bool saveWord(uint32_t word){
    if(!pref.begin(STORE,false))return false;
    bool ok=pref.putUInt("bench",word)==4 && pref.getUInt("bench",~word)==word;
    pref.end();return ok;
}
bool oriented=false,pwmOk=false,servo=false,throttle=false,imuOk=false,calibrated=false;
uint8_t who=0;
char magID[5]="SKIP",barID[5]="SKIP";
const char *probeResult="SKIP";
uint32_t baseline[6]={};
bool flashStable(bool first=false){
    return R1Checks::imageHeader([](uint32_t addr,uint32_t *buf,size_t n){
        return ESP.flashRead(addr,buf,n);
    },baseline,first);
}
uint32_t calN=0,prevUS=0,lastSample=0,good=0,lastLog=0,lastChk=0;
V sumG={},bias={},acc={},gyro={};
R1Diag::Track trace={};
QueueHandle_t rawQueue=nullptr,whyQueue=nullptr;
uint32_t rawPeriod=1000,rawLast=0;
void queueSnapshot(QueueHandle_t q){
    R1Diag::Snapshot snap={trace,(unsigned)calN,imuOk,millis()};
    xQueueOverwrite(q,&snap);
}
// Called only by the low-priority USB sender. The flight loop never waits on USB.
bool diagnosticLine(R1USB::Line &line){
    static R1Diag::Report report={};
    if(!report.page && xQueueReceive(whyQueue,&report.snapshot,0)==pdTRUE)report.page=1;
    if(report.next(line.text,sizeof(line.text)))return true;
    if(logLine(line) || burst.send(line))return true;
    static uint32_t lastDash=0;
    if(watching(usbWatch) && uint32_t(millis()-lastDash)>=100){
        lastDash=millis();
        if(readDashboard(line.text,sizeof(line.text)))return true;
    }
    R1Diag::Snapshot snap;
    if(xQueueReceive(rawQueue,&snap,0)!=pdTRUE)return false;
    R1Diag::sampleLine(line.text,sizeof(line.text),"RAW",snap.tr.live,snap);
    return true;
}
esp_timer_handle_t guard;
void cutoff(void*){
    if((uint32_t)(millis()-lastFeed.load())>80 && gpio_get_level(GPIO_NUM_3)){
        gpio_set_level(GPIO_NUM_3,0);
        trip=true;
    }
}
void regWrite(uint8_t address,uint8_t value) {
    sensors.beginTransaction(SPISettings(1000000,MSBFIRST,SPI_MODE0));
    digitalWrite(IMU_CS_R1,LOW);
    sensors.transfer(address); sensors.transfer(value);
    digitalWrite(IMU_CS_R1,HIGH); sensors.endTransaction();
}
void regRead(uint8_t address,uint8_t* buf,unsigned n){
    sensors.beginTransaction(SPISettings(4000000,MSBFIRST,SPI_MODE0));
    digitalWrite(IMU_CS_R1,LOW);
    sensors.transfer(address|128);
    while(n--) *buf++=sensors.transfer(0);
    digitalWrite(IMU_CS_R1,HIGH); sensors.endTransaction();
}
uint8_t read8(uint8_t address){uint8_t b;regRead(address,&b,1);return b;}
void initSensors(){
    pinMode(LCD_CS_R1,OUTPUT); digitalWrite(LCD_CS_R1,HIGH);
    pinMode(IMU_CS_R1,OUTPUT);digitalWrite(IMU_CS_R1,HIGH);
    sensors.begin(35,37,36,-1);
    if(!sensors.bus())return;
    delay(15);
    regWrite(0x76,0); who=read8(0x75);
    if(who==0x47){
        regWrite(0x11,1);delay(10);
        regWrite(0x76,0);
        regWrite(0x4f,0x26); // gyro +/-1000 degrees/s, 1 kHz
        regWrite(0x50,0x26); // accelerometer +/-8 g, 1 kHz
        regWrite(0x4e,0x0f); // both sensors in low-noise mode
        delay(60);
        imuOk=read8(0x75)==0x47 && read8(0x4f)==0x26 && read8(0x50)==0x26 && (read8(0x4e)&15)==15;
    }
}
// Optional ID-only transaction. Never run this in an enabled session.
void lock();
void probeDevices(){
    lock(); // force a fresh low dwell
    R1Probe::idle();
    int sda=digitalRead(33),scl=digitalRead(34);
    char msg[170],at76[5]="SKIP",at77[5]="SKIP";
    auto readID=[](uint8_t addr,uint8_t reg,char *result){
        uint8_t v=0;
        if(!R1Probe::readID(addr,reg,v)){strcpy(result,"NA");return -1;}
        snprintf(result,5,"%02X",v);return int(v);
    };
    if(sda && scl){
        int m=readID(0x1e,0x4f,magID);
        int a=readID(0x76,0,at76);
        int b=readID(0x77,0,at77);
        strcpy(barID,(a==0x50 || (a>=0 && b!=0x50))?at76:at77);
        probeResult=(m==0x40 && (a==0x50 || b==0x50))?"OK":"CHECK";
    }else{
        strcpy(magID,"LOW");strcpy(barID,"LOW");probeResult="LOW";
    }
    if(!flashStable())r1Halt(22);
    snprintf(msg,sizeof(msg),"I2C %s idle SDA=%d SCL=%d MAG=%s BAR=%s 0x76=%s 0x77=%s (IDs only, expect MAG=40 BAR=50)",probeResult,sda,scl,magID,barID,at76,at77);
    R1USB::reply(msg);
}
bool sample(uint32_t t){
    if(!imuOk)return false;
    if(t-lastChk>250000){
        lastChk=t;
        if(read8(0x75)!=0x47 || (read8(0x4e)&15)!=15 || read8(0x4f)!=0x26 || read8(0x50)!=0x26) {
            imuOk=false; return false;
        }
    }
    if(!(read8(0x2d)&8)){++trace.notReady;return false;}
    uint8_t b[12];regRead(0x1f,b,12);
    const uint32_t dtUS=t-prevUS;
    if(!trace.ingest(b,millis(),dtUS,calN,calibrated))return false;
    const V a=trace.live.a(),w=trace.live.w();
    float dt=dtUS*1e-6f;
    prevUS=t;acc=a;gyro=w;good++;
    if(!calibrated){
        if(trace.live.event==R1Diag::PRIME)return false;
        if(trace.live.mask){
            calN=0;sumG=V{};return false;
        }
        sumG=sumG+w;
        if(++calN<500)return false;
        bias=sumG*(1.f/calN);calibrated=true;
        if(profile && mount.up!=polarity(a.z)){
            oriented=standalone=false;
        }
        mount.up=polarity(a.z);
    }
    att.update(mount.frd(fc.tune.correct(a)),mount.frd(w-bias),dt);
    lastSample=t;
    return true;
}
void pulse(int i,int width){
    ledcWrite(i,(width*16384UL+10000)/20000UL);
}
void lock(){
    digitalWrite(GATE,LOW); servo=throttle=false;
    fc.reset();
}
void status(const char *s){
    R1USB::reply(s);
}
// The AHCT541 has one shared enable. First drop the gate, then remove
// each motor from the LEDC matrix for this boot. No 1000 us idle pulses.
bool isolateMotors(){
    bool ok=true;
    for(int i=0;i<6;i++)if(ServoTest::motor(fc.cfg,i)){
        const int pin=outputs[fc.cfg.header(i)-1];
        ledcWrite(i,0);ledcDetachPin(pin);
        pinMode(pin,OUTPUT);digitalWrite(pin,LOW);
        gpio_num_t p=static_cast<gpio_num_t>(pin);
        if(gpio_set_direction(p,GPIO_MODE_INPUT_OUTPUT)!=ESP_OK ||
           gpio_set_level(p,0)!=ESP_OK || gpio_get_level(p))ok=false;
    }
    return ok;
}
void stopTest(ServoTest::Cause why){
    lock();standalone=false;surfaceTest.stop(why);
}
bool benchSafe(bool healthy){
    return healthy && !trip && pwmOk && !standalone && !profile && !editLock &&
        !pendingMap && !savingMap && !setupMode && !labLocked && !captureState.load() &&
        !bindNow && isfinite(att.roll) && isfinite(att.pitch) && fabsf(att.roll)<10 && fabsf(att.pitch)<10;
}
bool handleTest(const char *s,const Output &out,bool healthy){
    if(!strcmp(s,"ststop") || (surfaceTest.latched() && !strcmp(s,"off"))){
        stopTest(ServoTest::UserStop);return true;
    }
    bool begin=!strncmp(s,"stbegin ",8);
    if(begin || !strncmp(s,"stset ",6)){
        bool eligible=benchSafe(healthy) && !out.armed && !servo && !throttle && watching(usbWatch) &&
            (!begin || (!gpio_get_level(GPIO_NUM_3) && !surfaceTest.active()));
        if(!surfaceTest.packet(s+(begin?8:6),millis(),fc.cfg,begin,eligible)){
            if(surfaceTest.active())stopTest(ServoTest::Packet);
            if(begin)status("ST_ERROR interlock, session or stale telemetry");
        }else if(begin){
            lock();benchTested=false;
            if(!testBoot.exchange(true) && !isolateMotors()){
                trip=true;stopTest(ServoTest::Fault);
                status("ST_ERROR motor pin check failed");
            }
        }
        return true;
    }
    if(!surfaceTest.latched())return false;
    if(!strcmp(s,"dash")||!strcmp(s,"config")||!strcmp(s,"tuning"))return false;
    if(surfaceTest.active())stopTest(ServoTest::Interlock);
    status("ST_ERROR servo-only lock. Restart before other actions");
    return true;
}
void command(const char* s, const Output &out,bool healthy){
    if(handleTest(s,out,healthy))return;
    if(labCommand(s,out,servo))return;
    if(!strcmp(s,"dash")){usbWatch=millis();return;}
    if(!strcmp(s,"config")){storedMap("CONFIG");return;}
    if(!strcmp(s,"blackbox") || !strcmp(s,"logclear")){
        if(servo || out.armed || gpio_get_level(GPIO_NUM_3)){status("Recorder requires locked outputs");return;}
        logRequest(!strcmp(s,"logclear"));return;
    }
    if(!strncmp(s,"set6 ",5)){
        const auto st=state.load();
        if(out.armed || out.linked || servo || standalone || trip || gpio_get_level(GPIO_NUM_3) ||
           (!setupLocked && st!=WAIT && st!=BIND && st!=BAD_RF)){
            status("SAVE_ERROR lock outputs and switch off transmitter");return;
        }
        Settings next;
        if(!next.parse(s+5)){status("SAVE_ERROR invalid map");return;}
        lock();editLock=true;
        if(xQueueSend(usbWrites,&next,0)!=pdTRUE)status("SAVE_ERROR busy");
        return;
    }
    if(!strcmp(s,"wifi")){
        if(!apReady){status("Setup offline. Boot without TX and wait 60 seconds.");return;}
        char text[128];snprintf(text,sizeof(text),"WIFI %s %s http://192.168.4.1/",apName,wifi_ap_password);
        status(text);return;
    }
    if(!strcmp(s,"webcheck") && apReady){webCheck=true;return;}
    if((setupMode || editLock) && strcmp(s,"off") && strcmp(s,"why") && strcmp(s,"i2c")){
        status("Setup locked. Reset to return to receiver mode.");return;
    }
    if(!strcmp(s,"why")){queueSnapshot(whyQueue);return;}
    if(!strcmp(s,"raw") || !strcmp(s,"normal") || !strcmp(s,"quiet")){
        rawPeriod=!strcmp(s,"raw")?250:!strcmp(s,"normal")?1000:0;
        if(rawPeriod){queueSnapshot(rawQueue);rawLast=millis();}
        else xQueueReset(rawQueue);
        status(rawPeriod==250?"RAW 4 Hz":rawPeriod?"RAW 1 Hz":"RAW paused. Use raw or normal to resume");
        return;
    }
    if(!strcmp(s,"i2c")){
        if(servo || standalone || out.armed || out.linked)status("Denied. Use off and turn the transmitter off first");
        else if(busBusy.exchange(true))status("Sensor bus busy. Retry i2c.");
        else {
            if(nativeActive)status("I2C peripheral active. See Diagnostics for IDs.");
            else probeDevices();
            busBusy=false;
        }
        return;
    }
    if(!strcmp(s,"off")){lock();standalone=false;status("Pins locked for this session");return;}
    if(!strcmp(s,"forget")){
        lock();standalone=false;
        if(saveWord(0)){profile=benchTested=false;status("Stored profile cleared");}
        else status("NVS error. Check profile before restarting");
        return;
    }
    if(!strcmp(s,"savebench")){
        if(servo || !benchTested || !oriented || !healthy || !out.ready || out.mode!=Manual || fabsf(att.roll)>10 || fabsf(att.pitch)>10){
            status("Denied. Test servo mode first, disarm, off, idle, CH5 low, MAN, level and READY");return;
        }
        if(saveWord(Profile::pack(mount,fc.rev))){
            profile=true;status("Saved standalone bench PWM for NEXT boot. Use forget to clear");
        }else status("Could not save");
        return;
    }
    if(profile && (!strcmp(s,"nose") || !strcmp(s,"cal") || !strncmp(s,"rev",3))){
        status("Use forget before changing a saved profile");return;
    }
    if(!strcmp(s,"bind") && !servo && !standalone && state==WAIT){
        bindNow=true;status("Binding requested");return;
    }
    if(!strcmp(s,"nose") && !servo && healthy && (gyro-bias).norm()<4.0f){
        if(!mount.learn(acc)){status("Hold nose 30-50 deg up without banking and repeat nose");return;}
        benchTested=false;oriented=true;att.valid=false;fc.reset();status("Axes learned. Return to level and check right bank.");return;
    }
    if(!strcmp(s,"cal") && !servo){
        att.valid=calibrated=oriented=false;sumG=V{};calN=0;fc.reset();
        trace=R1Diag::Track{};xQueueReset(rawQueue);
        status("Recalibrating. History cleared. Stay level and still");return;
    }
    if(!servo && !strncmp(s,"rev",3) && strlen(s)==4 && (s[3]=='1'||s[3]=='2'||s[3]=='4')){
        benchTested=false;fc.rev[s[3]-'1']*=-1;status("Surface sign toggled");return;
    }
    if(!strcmp(s,"servo") || !strcmp(s,"pwm")){
        if(!pwmOk || trip || !healthy || !oriented || !out.ready || !out.linked || out.armed || out.mode!=Manual || fabsf(att.roll)>10 || fabsf(att.pitch)>10){
            status("Denied. Check IMU, nose, level, MAN, link, idle and CH5 low for 1 second");return;
        }
        lock();
        for(int i=0;i<6;i++)if(fc.cfg.header(i))pulse(i,fc.cfg.neutral(i));
        standalone=false;throttle=!strcmp(s,"pwm");servo=true;
        status(throttle?"Bench PWM. Mapped throttle follows armed input":"Bench servo. Mapped throttle fixed at 1000");
        return;
    }
    status("Rejected or unavailable. Commands: raw normal quiet why bind cal nose rev1 rev2 rev4 servo pwm off");
}
void readCommands(const Output &out,bool healthy){
    static char line[336];static size_t len=0;static bool tooLong=false;
    static uint32_t lastByte=0;
    if(len && millis()-lastByte>1200)tooLong=true;
    for(int n=0;n<48;++n){
        int b=R1USB::get();
        if(b<0)break;
        lastByte=millis();
        if(b=='\n'||b=='\r'){
            if(len && !tooLong){line[len]=0;command(line,out,healthy);}
            else if(tooLong){if(surfaceTest.active())stopTest(ServoTest::Packet);status("SAVE_ERROR incomplete or invalid line");}
            len=0; tooLong=false;
        }else if(b>=32 && b<127){
            if(len<sizeof(line)-1)line[len++]=char(b);else tooLong=true;
        }else tooLong=true;
    }
}
void control(void*){
    R1USB::mark(15);
    uint32_t lastSnap=0;
    TickType_t next=xTaskGetTickCount();
    for(;;){
        vTaskDelayUntil(&next,pdMS_TO_TICKS(4));
        uint32_t t=micros();
        bool fresh=sample(t);
        bool healthy=imuOk && calibrated && att.valid && (t-lastSample)<20000 && !trip;
        if(fresh)burst.push(trace.live,t);
        Frame fr;
        portENTER_CRITICAL(&mux);
        fr=received;
        portEXIT_CRITICAL(&mux);
        uint32_t now=millis();
        uint8_t mode=state.load();
        const bool setup=setupMode.load();
        if(setup || editLock){lock();standalone=false;if(setup)setupLocked=true;}
        Output out;
        bool drivingTest=false;
        if(surfaceTest.latched()){
            drivingTest=surfaceTest.step(now,fc,fr,mode==RC,mode==WAIT||mode==BIND,benchSafe(healthy),out);
            if(drivingTest){
                for(int i=0;i<6;i++)if(ServoTest::motor(fc.cfg,i) &&
                    gpio_get_level(static_cast<gpio_num_t>(outputs[fc.cfg.header(i)-1]))){
                    trip=true;drivingTest=false;stopTest(ServoTest::Fault);break;
                }
            }
            if(!drivingTest||trip)digitalWrite(GATE,LOW);
            if(surfaceTest.active()){
                for(int i=0;i<6;i++)if(ServoTest::surface(fc.cfg,i))
                    pulse(i,drivingTest?out.us[i]:fc.cfg.neutral(i));
                if(drivingTest&&!trip)digitalWrite(GATE,HIGH);
                if(trip)digitalWrite(GATE,LOW);
            }
        }else{
            out=fc.step(now,fr,!setup && !editLock && mode==RC,att,healthy,oriented);
            if(trip || (!healthy && !out.armed) || !out.linked)lock();
            if(standalone && !servo && oriented && healthy && pwmOk && out.linked &&
               out.ready && out.mode==Manual && fabsf(att.roll)<10 && fabsf(att.pitch)<10){
                servo=throttle=true;
            }
            if(servo && pwmOk && !trip){
                if(!throttle && out.armed)benchTested=true;
                for(int i=0;i<6;i++)if(fc.cfg.header(i))pulse(i,out.pulse(i,throttle));
                if(!trip)digitalWrite(GATE,HIGH);
                if(trip)digitalWrite(GATE,LOW);
            }else digitalWrite(GATE,LOW);
        }
        lastFeed=now;
        digitalWrite(GREEN,healthy && out.linked);
        if(rawPeriod && uint32_t(millis()-rawLast)>=rawPeriod){
            queueSnapshot(rawQueue);rawLast=millis();
        }
        const char *states[]={"WAIT","BIND","RF_FAIL","MISMATCH","RC"};
        const char *imu=!imuOk?"FAIL":!calibrated?"CAL":!healthy?"STALE":fresh?"OK":"HOLD";
        const char *gate=drivingTest&&!trip?"TEST":!pwmOk?"PWM_ERR":!servo || trip?"LOCK":throttle?"PWM":"SERVO";
        const char *link=setup?(apReady?"WIFI":"AP_START"):states[mode];
        if(now-lastSnap>=50){
            lastSnap=now;
            Snapshot snap={fr,out,att,trace.live,now,good,calN,trace.best,trace.rejects,trace.resets,
                trace.notReady,trace.invalid,trace.outside,stats.load(),oriented?mount.forward:0,mount.up,
                {int8_t(fc.rev[0]),int8_t(fc.rev[1]),int8_t(fc.rev[3])},r1RadioVersion,who,
                link,imu,gate,profile,standalone,trip.load(),bool(pendingMap || editLock),sentTelemetry.load()};
            LabStatus lab={timing,att.cutoff,{out.target[0],out.target[1],out.target[2]},surfaceTest.ticket,uint8_t(surfaceTest.phase),uint8_t(surfaceTest.cause),uint8_t(surfaceTest.radio)};
            xQueueOverwrite(labStatus,&lab);
            xQueueOverwrite(snapshots,&snap);
        }
        if(now-lastLog>=250){
            lastLog=now;
            R1USB::Line record={};
            auto &buf=record.text;
            int n=snprintf(buf,sizeof(buf),
                "R1 v%d RF=%04X %s N=%lu age=%lu IMU=%02X/%s cal=%lu samples=%lu MAG=%s BAR=%s axis=%d,%d R=%.1f P=%.1f CH=%d,%d,%d,%d,%d,%d %s %s OUT=%d,%d,%d,%d %s rev=%d,%d,%d trip=%d saved=%d auto=%d fix=10 hdr=OK cfg=BUILTIN i2c=%s ms=%lu reset=%s prev=%s\n",
                R1_MAJOR,r1RadioVersion,link,(unsigned long)fr.count,(unsigned long)(fr.count?(now-fr.time):99999),
                who,imu,(unsigned long)calN,(unsigned long)good,magID,barID,oriented?mount.forward:0,mount.up,att.roll,att.pitch,
                us(fr.ch[0]),us(fr.ch[1]),us(fr.ch[2]),us(fr.ch[3]),us(fr.ch[4]),us(fr.ch[5]),
                out.linked?modeName(out.mode):"NONE",out.armed?"ARM":out.ready?"READY":"SAFE",
                out.us[0],out.us[1],out.us[2],out.us[3],gate,
                fc.rev[0],fc.rev[1],fc.rev[3],(int)trip.load(),(int)profile,(int)standalone,probeResult,(unsigned long)now,R1USB::reason(),R1USB::name(R1USB::prior));
            if(n>0 && n<(int)sizeof(buf))R1USB::publish(record);
            else status("R1 status formatting failed");
        }
        readCommands(out,healthy);
        timing.finish(t);
    }
}
}
void IRAM_ATTR r1Frame(const uint32_t* ch,uint8_t aux){
    // Run only for decoded, matched control frames. Neither sync nor link stats refresh this timestamp.
    portENTER_CRITICAL_ISR(&mux);
    const uint32_t now=millis();
    if(uint32_t(now-received.time)>=150)received.auxSeen=0;
    for(int i=0;i<12;i++)received.ch[i]=(uint16_t)ch[i];
    if(aux<7){received.auxTime[aux]=now;received.auxSeen|=1u<<aux;}
    received.time=now;
    received.count++;
    portEXIT_CRITICAL_ISR(&mux);
}
void r1BeginPortal(AsyncWebServer &server){
    setupMode=true;
    for(int i=0;i<100 && !setupLocked;i++)delay(2);
    if(!startPortal(server)){
        WiFi.mode(WIFI_OFF);R1USB::reply("AP failed. Check NVS and reset.");
    }
}
bool r1Poll(bool linked,bool binding,bool failed,bool mismatch,uint8_t lq,uint8_t rssi,int8_t snr){
    stats=uint32_t(lq)|(uint32_t(rssi)<<8)|(uint32_t(uint8_t(snr))<<16);
    if(!linked && state.load()==RC){
        portENTER_CRITICAL(&mux);received.auxSeen=0;portEXIT_CRITICAL(&mux);
    }
    state.store(failed?BAD_RF:binding?BIND:mismatch?WRONG_MODEL:linked?RC:WAIT);
    return bindNow.load() && bindNow.exchange(false) && !linked && !binding && !failed && !mismatch;
}
void r1Init(){
    pinMode(GATE,OUTPUT);gpio_set_direction(GPIO_NUM_3,GPIO_MODE_INPUT_OUTPUT);digitalWrite(GATE,LOW);
    pinMode(GREEN,OUTPUT);digitalWrite(GREEN,LOW);
    for(int pin:outputs){pinMode(pin,OUTPUT);digitalWrite(pin,LOW);}
    navigation=xQueueCreate(1,sizeof(NavData));
    labStatus=xQueueCreate(1,sizeof(LabStatus));
    tuningWrites=xQueueCreate(1,sizeof(BenchTuning));
    hilPackets=xQueueCreate(2,sizeof(VirtualPacket));
    maps=xQueueCreate(1,sizeof(Settings));usbWrites=xQueueCreate(1,sizeof(Settings));
    snapshots=xQueueCreate(1,sizeof(Snapshot));
    airData=xQueueCreate(1,sizeof(R1Air::Sample));
    rawQueue=xQueueCreate(1,sizeof(R1Diag::Snapshot));
    whyQueue=xQueueCreate(1,sizeof(R1Diag::Snapshot));
    if(!navigation || !labStatus || !hilPackets || !tuningWrites || !maps || !usbWrites || !snapshots || !airData || !rawQueue || !whyQueue || !R1USB::start(diagnosticLine)){
        // USB task creation failed. Inhibit the buffer and signal on D7.
        for(;;){digitalWrite(GATE,LOW);digitalWrite(GREEN,HIGH);delay(80);digitalWrite(GREEN,LOW);delay(120);}
    }
    digitalWrite(GREEN,HIGH);
    delay(150);
    digitalWrite(GREEN,LOW);
    R1USB::mark(2);
    if(!flashStable(true))r1Halt(17);
    // Do not import standalone output authorization from another firmware revision.
    nvs_handle_t h;
    esp_err_t err=nvs_open(STORE,NVS_READONLY,&h);
    bool haveMap=false;
    if(err==ESP_OK){
        size_t len=sizeof(Settings);
        err=nvs_get_blob(h,"map",&fc.cfg,&len);
        if(err!=ESP_ERR_NVS_NOT_FOUND && (err!=ESP_OK || len!=sizeof(Settings) || !fc.cfg.valid()))r1Halt(19);
        haveMap=err==ESP_OK;
        size_t tl=sizeof(BenchTuning);
        err=nvs_get_blob(h,"tune",&fc.tune,&tl);
        if(err!=ESP_ERR_NVS_NOT_FOUND && (err!=ESP_OK || tl!=sizeof(BenchTuning) || !fc.tune.valid()))r1Halt(19);
        att.trimR=fc.tune.v[6];att.trimP=fc.tune.v[7];
        uint32_t word=0;
        err=nvs_get_u32(h,"bench",&word);nvs_close(h);
        if(err==ESP_OK)profile=oriented=standalone=Profile::unpack(word,mount,fc.rev);
    }
    if(err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND)r1Halt(19);
    if(!haveMap){
        err=nvs_open("elrsfc-fix6",NVS_READONLY,&h);
        if(err==ESP_OK){
            size_t len=sizeof(Settings);
            err=nvs_get_blob(h,"map",&fc.cfg,&len);nvs_close(h);
            if(err==ESP_OK && (len!=sizeof(Settings) || !fc.cfg.valid()))r1Halt(19);
            haveMap=err==ESP_OK;
        }
        if(err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND)r1Halt(19);
    }
    // Import only the layout from Fix 5. Never import its output permission.
    if(!haveMap){
        err=nvs_open("elrsfc-fix5",NVS_READONLY,&h);
        if(err==ESP_OK){
            size_t len=29;
            err=nvs_get_blob(h,"map",&fc.cfg,&len);
            nvs_close(h);
            if(err==ESP_OK && (len!=29 || !fc.cfg.valid()))r1Halt(19);
        }
        if(err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND)r1Halt(19);
    }
    if(!profile && fc.cfg.forward){
        mount.forward=fc.cfg.forward==1?1:fc.cfg.forward==2?-1:fc.cfg.forward==3?2:-2;
        oriented=true;
    }
    xQueueOverwrite(maps,&fc.cfg);
    R1USB::mark(5);
}
[[noreturn]] void r1Halt(uint32_t id){
    digitalWrite(GATE,LOW);trip=true;
    R1USB::mark(id);
    for(;;){digitalWrite(GATE,LOW);delay(100);}
}
bool r1TestBoot(){return testBoot.load();}
void r1Start(){
    surfaceTest.ticket=esp_random()|1u;
    if(!flashStable())r1Halt(20);
    R1USB::mark(3);
    initSensors();
    if(!flashStable())r1Halt(21);
    // The AHCT541 stays inhibited until the bench accepts an explicit output command.
    R1USB::mark(13);
    pwmOk=true;
    for(int i=0;i<6;i++){
        if(!fc.cfg.header(i))continue;
        double hz=ledcSetup(i,50,14);
        if(hz<49 || hz>51)pwmOk=false;
        ledcAttachPin(outputs[fc.cfg.header(i)-1],i);pulse(i,fc.cfg.neutral(i));
    }
    esp_timer_create_args_t cfg={};cfg.callback=cutoff;cfg.name="R1 gate";
    lastFeed=millis();
    if(esp_timer_create(&cfg,&guard)!=ESP_OK || esp_timer_start_periodic(guard,10000)!=ESP_OK)pwmOk=false;
    if(!pwmOk)r1Halt(23);
    R1USB::mark(14);
    if(xTaskCreatePinnedToCore(navWorker,"R1Nav",6144,nullptr,1,nullptr,0)!=pdPASS)r1Halt(16);
    if(xTaskCreatePinnedToCore(labWorker,"R1Lab",8192,nullptr,1,nullptr,0)!=pdPASS)r1Halt(16);
    if(xTaskCreatePinnedToCore(airTask,"R1Air",8192,nullptr,1,nullptr,0)!=pdPASS)r1Halt(16);
    if(xTaskCreatePinnedToCore(control,"MiniR1",12288,nullptr,4,nullptr,1)!=pdPASS)r1Halt(16);
}

void r1Stage(uint32_t id){ R1USB::mark(id); }

uint8_t r1Downlink(uint8_t *payload,uint32_t now){
    static uint32_t last=0;
    static unsigned slot=0;
    if(!fc.cfg.downlink || !snapshots || setupMode || editLock || now-last<160)return 0;
    last=now;
    Snapshot snap;
    R1Air::Sample air;
    if(!xQueuePeek(snapshots,&snap,0) || now-snap.now>130)return 0;
    xQueuePeek(airData,&air,0);
    if(slot%8==7 && snap.out.linked){
        NavData d;
        if(xQueuePeek(navigation,&d,0)&&d.pos.fresh(millis())&&d.pos.course>=0){
            ++slot;++sentTelemetry;return mini::gpsPacket(payload,d.pos);
        }
    }
    const auto n=mini::downlink(payload,slot++%4,snap,air);
    if(n)++sentTelemetry;
    return n;
}
