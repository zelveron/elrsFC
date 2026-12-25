// SPDX-License-Identifier: GPL-3.0-only
// Included in the R1Board translation unit. Settings are immutable until reboot.
constexpr const char *STORE="elrsfc-fix9";
std::atomic<bool> setupMode{false},setupLocked{false},apReady{false},busBusy{false};
std::atomic<uint32_t> stats{0},usbWatch{0},webWatch{0};
QueueHandle_t snapshots=nullptr,airData=nullptr;
char apName[24];
bool activeApMatches(){
    wifi_config_t current={};
    return esp_wifi_get_config(WIFI_IF_AP,&current)==ESP_OK &&
        current.ap.authmode==WIFI_AUTH_WPA2_PSK &&
        !strncmp((const char*)current.ap.ssid,apName,sizeof(current.ap.ssid)) &&
        !strncmp((const char*)current.ap.password,wifi_ap_password,sizeof(current.ap.password));
}
std::atomic<bool> editLock{false},savingMap{false},pendingMap{false};
std::atomic<uint32_t> sentTelemetry{0};
QueueHandle_t maps=nullptr,usbWrites=nullptr;
bool saveSettings(const Settings &next);
void storedMap(const char *label){
    Settings saved;
    if(xQueuePeek(maps,&saved,0)!=pdTRUE)return;
    char csv[320],msg[356];saved.csv(csv);
    snprintf(msg,sizeof(msg),"%s %s",label,csv);R1USB::reply(msg);
}
// Bounded RAM history. Freeze on loss of a previously usable link. No flash
// writes and no heap allocation in the control task. USB reads a frozen copy.
struct LogRow{
    uint32_t ms;
    int16_t angles[2],rates[3],rc[6],out[6],requested[3];
    uint8_t mode,reason,flags,lq;
};
constexpr unsigned depth=160;
LogRow logData[depth];
unsigned logHead=0,logSize=0,logLeft=0,logPos=0;
bool logLinked=false,logFrozen=false;
portMUX_TYPE logMux=portMUX_INITIALIZER_UNLOCKED;
void recordSample(){
    Snapshot s;
    if(!xQueuePeek(snapshots,&s,0))return;
    LogRow row={};row.ms=s.now;
    if(s.pose.valid){
        row.angles[0]=lroundf(s.pose.roll*10);row.angles[1]=lroundf(s.pose.pitch*10);
        row.rates[0]=lroundf(s.pose.p*10);row.rates[1]=lroundf(s.pose.q*10);
        row.rates[2]=lroundf(s.pose.yawRate*10);
    }
    for(int i=0;i<6;i++){
        const int j=i==5?fc.cfg.modeChannel-1:i;
        row.rc[i]=s.out.linked && s.frame.current(j,s.now)?us(s.frame.ch[j]):0;
        row.out[i]=s.out.us[i];
    }
    for(int k=0;k<3;k++)row.requested[k]=lroundf(s.out.target[k]*10);
    row.mode=s.out.mode;row.reason=s.out.reason;row.lq=s.radioStats&255;
    row.flags=s.out.linked | s.out.armed<<1 | (!strcmp(s.gate,"LOCK"))<<2 |
        ((!strcmp(s.imu,"OK") || !strcmp(s.imu,"HOLD"))<<3) | (!strcmp(s.gate,"SERVO"))<<4 | (!strcmp(s.gate,"TEST"))<<5;
    portENTER_CRITICAL(&logMux);
    if(!logLeft && !logFrozen){
        logData[logHead]=row;logHead=(logHead+1)%depth;if(logSize<depth)++logSize;
        if((logLinked && !s.out.linked) || s.tripped)logFrozen=true;
        logLinked=s.out.linked;
    }
    portEXIT_CRITICAL(&logMux);
}
void logRequest(bool clear){
    portENTER_CRITICAL(&logMux);
    if(clear){logHead=logSize=logLeft=0;logLinked=logFrozen=false;}
    else {logPos=(logHead+depth-logSize)%depth;logLeft=logSize+1;}
    portEXIT_CRITICAL(&logMux);
    if(clear)R1USB::reply("Recorder restarted");
}
bool logLine(R1USB::Line &line){
    LogRow row={};
    portENTER_CRITICAL(&logMux);
    unsigned n=logLeft;
    if(n>1){row=logData[logPos];logPos=(logPos+1)%depth;}
    if(n)--logLeft;
    portEXIT_CRITICAL(&logMux);
    if(!n)return false;
    if(n==1){strcpy(line.text,"# BB END\n");return true;}
    auto &r=row;
    snprintf(line.text,sizeof(line.text),
        "# BB %u,%lu,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
        n-1,(unsigned long)r.ms,r.angles[0],r.angles[1],r.rates[0],r.rates[1],r.rates[2],
        r.rc[0],r.rc[1],r.rc[2],r.rc[3],r.rc[4],r.rc[5],r.out[0],r.out[1],r.out[2],
        r.out[3],r.out[4],r.out[5],r.mode,r.reason,r.flags,r.lq,r.requested[0],r.requested[1],r.requested[2]);
    return true;
}
bool watching(uint32_t stamp){return stamp && uint32_t(millis()-stamp)<5000;}
bool extended(char *buf,size_t capacity,const Snapshot &s);
bool readDashboard(char *buf,size_t capacity){
    Snapshot s;
    R1Air::Sample air;
    if(!xQueuePeek(snapshots,&s,0) || uint32_t(millis()-s.now)>500)return false;
    xQueuePeek(airData,&air,0);
    return telemetry(buf,capacity,s,air,fc.cfg) && extended(buf,capacity,s);
}
std::atomic<bool> nativeActive{false},webCheck{false};
// Read-only loopback check for benches without a second Wi-Fi client.
void checkServer(){
    esp_netif_t *netif=esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    esp_netif_dhcp_status_t dhcp=ESP_NETIF_DHCP_INIT;
    bool running=netif && esp_netif_dhcps_get_status(netif,&dhcp)==ESP_OK && dhcp==ESP_NETIF_DHCP_STARTED;
    char info[96];
    snprintf(info,sizeof(info),"AP WPA2/key=%s DHCP=%s clients=%u",activeApMatches()?"OK":"ERROR",
             running?"OK":"ERROR",unsigned(WiFi.softAPgetStationNum()));
    R1USB::reply(info);
    WiFiClient client;
    if(!client.connect(IPAddress(192,168,4,1),80,800)){
        R1USB::reply("WEB connection failed");return;
    }
    static_cast<Stream&>(client).setTimeout(800);
    client.print("GET /api/config HTTP/1.0\r\nHost: 192.168.4.1\r\nConnection: close\r\n\r\n");
    String status=client.readStringUntil('\n');
    bool ok=status.indexOf(" 200 ")>=0;
    for(int i=0;i<24 && ok;i++){
        String line=client.readStringUntil('\n');line.trim();
        if(!line.length())break;
    }
    String csv=client.readStringUntil('\n');
    Settings result;
    client.stop();
    R1USB::reply(ok && result.parse(csv.c_str())?"WEB /api/config 200 valid settings":"WEB response failed");
}
void airTask(void*){
    R1Air::Sensors sensors;
    R1Probe::Bus bus;
    R1Probe::NativeBus hardware;
    uint32_t lastTry=0;
    for(;;){
        vTaskDelay(pdMS_TO_TICKS(100));
        recordSample();
        Settings request;
        if(xQueueReceive(usbWrites,&request,0)==pdTRUE){
            if(saveSettings(request))storedMap("STORED");
            else R1USB::reply("SAVE_ERROR write or readback failed");
        }
        if(webCheck.exchange(false))checkServer();
        if(!watching(usbWatch) && !watching(webWatch) && !(fc.cfg.downlink && state.load()==RC))continue;
        if(busBusy.exchange(true))continue;
        uint32_t now=millis();
        auto &v=sensors.value;
        if(!lastTry || (uint32_t(now-lastTry)>5000 &&
           (!v.barMs || !v.magMs || now-v.barMs>3000 || now-v.magMs>3000))){
            lastTry=now;
            if(nativeActive){hardware.stop();nativeActive=false;}
            R1Probe::idle();
            if(!digitalRead(33) || !digitalRead(34)){
                v.bus=3;v.address=0;sensors.mag=false;v.barID=v.magID=-1;
            }else{
                R1Probe::lowMiss=0;v.bus=1;sensors.start(bus);v.lowMiss=R1Probe::lowMiss;
                if(!v.address && !sensors.mag && hardware.start()){
                    v.bus=2;sensors.start(hardware);
                    nativeActive=v.address || sensors.mag;
                    if(!nativeActive)hardware.stop();
                }
            }
            if(v.bus==2 || v.bus==3){
                char summary[100];
                snprintf(summary,sizeof(summary),"AUX %s BMP388=%d LIS2MDL=%d (decimal, -1=no reply)",
                         v.bus==2?"100kHz":"idle-low",v.barID,v.magID);
                if(watching(usbWatch))R1USB::reply(summary);
            }
        }else if(nativeActive)sensors.poll(hardware,now);
        else sensors.poll(bus,now);
        xQueueOverwrite(airData,&v);
        busBusy=false;
    }
}
bool saveSettings(const Settings &next){
    if((!setupLocked && !editLock) || trip || gpio_get_level(GPIO_NUM_3) ||
       !next.valid() || savingMap.exchange(true))return false;
    Preferences store;
    if(!store.begin(STORE,false)){savingMap=false;return false;}
    Settings back;
    // Revoke standalone permission BEFORE committing a changed output map.
    bool ok=store.putUInt("bench",0)==4 && store.getUInt("bench",1)==0 &&
        store.putBytes("map",&next,sizeof(next))==sizeof(next) &&
        store.getBytes("map",&back,sizeof(back))==sizeof(back) &&
        !memcmp(&next,&back,sizeof(next));
    store.end();
    if(ok){xQueueOverwrite(maps,&back);pendingMap=memcmp(&back,&fc.cfg,sizeof(back))!=0;}
    savingMap=false;
    return ok;
}
bool startPortal(AsyncWebServer &server){
    if(!setupLocked || gpio_get_level(GPIO_NUM_3))return false;
    if(!validApKey(wifi_ap_password))return false;
    // Migrate older per-board credentials without changing the map or binding.
    // The build's key is authoritative and unchanged keys incur no flash write.
    Preferences store;
    if(!store.begin(STORE,false))return false;
    bool ok=syncApKey(store,wifi_ap_password);
    store.end();
    if(!ok)return false;
    WiFi.persistent(false);
    snprintf(apName,sizeof(apName),"MiniR1-%06lX",(unsigned long)(ESP.getEfuseMac()>>24)&0xffffffUL);
    IPAddress ip(192,168,4,1);
    if(!WiFi.mode(WIFI_AP) || !WiFi.softAP(apName,wifi_ap_password,1,false,2) ||
       !WiFi.softAPConfig(ip,ip,IPAddress(255,255,255,0)) || !activeApMatches())return false;

    server.on("/",HTTP_GET,[](AsyncWebServerRequest *req){
        auto *res=req->beginResponse_P(200,"text/html; charset=utf-8",r1Page,sizeof(r1Page));
        res->addHeader("Content-Encoding","gzip");
        res->addHeader("Cache-Control","no-store");
        res->addHeader("X-Frame-Options","DENY");
        req->send(res);
    });
    server.on("/api/live",HTTP_GET,[](AsyncWebServerRequest *req){
        webWatch=millis();
        char data[2112];
        if(!readDashboard(data,sizeof(data))){req->send(503,"text/plain","No fresh snapshot");return;}
        req->send(200,"application/json",data);
    });
    server.on("/api/config",HTTP_GET,[](AsyncWebServerRequest *req){
        Settings saved; xQueuePeek(maps,&saved,0);
        char csv[320];saved.csv(csv);
        req->send(200,"text/plain",csv);
    });
    server.on("/api/config",HTTP_POST,[](AsyncWebServerRequest *req){
        if(!setupLocked || gpio_get_level(GPIO_NUM_3) ||
           (req->host()!="192.168.4.1" && req->host()!="192.168.4.1:80") ||
           !req->hasHeader("X-MiniR1") || req->header("X-MiniR1")!="6"){
            req->send(403,"text/plain","Use the board setup page");return;
        }
        auto *arg=req->getParam("map",true);
        Settings next;
        if(!arg || arg->value().length()>319 || arg->value().length()!=strlen(arg->value().c_str()) ||
           !next.parse(arg->value().c_str())){
            req->send(400,"text/plain","Invalid channel, mode, sign, tuning or duplicate port");return;
        }
        if(!saveSettings(next)){req->send(500,"text/plain","Storage error. Check settings before reset.");return;}
        req->send(200,"text/plain","Saved. PWM permission cleared. Reset with SW2 to apply.");
    });
    server.begin();apReady=true;
    return true;
}
