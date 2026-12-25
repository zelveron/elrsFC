// SPDX-License-Identifier: GPL-3.0-only
// Included in board namespace. Controller never waits on the USB endpoint.
struct Metrics{
    uint32_t prev=0,ticks=0,peak=0,worst=0,late=0,over=0,minStack=0;
    uint32_t sum=0,avg=0,period=0,count=0;
    void finish(uint32_t t){
        uint32_t cost=micros()-t,delta=prev?t-prev:4000;
        prev=t;++ticks;sum+=cost;period+=delta;
        if(delta>worst)worst=delta;
        if(cost>peak)peak=cost;
        if(cost>=4000)++over;
        if(delta>6000)++late;
        if(!(ticks%250)){
            avg=sum/250;sum=0;count=period;period=0;
            minStack=uxTaskGetStackHighWaterMark(nullptr);
        }
    }
};
Metrics timing;
struct LabStatus{Metrics timing;float hz;float demand[3];uint32_t ticket;uint8_t phase,cause,radio;};
QueueHandle_t labStatus=nullptr,tuningWrites=nullptr,hilPackets=nullptr;
struct VirtualPacket{int v[13];};
std::atomic<bool> labLocked{false};
std::atomic<int> captureState{0};
struct Burst{
    int16_t raw[256][6];
    uint32_t stamp=0,elapsed=0,worst=0;
    int n=0,pos=0;
    void push(const R1Diag::Reading &s,uint32_t t){
        if(captureState.load()!=1)return;
        if(!n){stamp=t;worst=0;pos=0;}
        else if(s.dt>worst)worst=s.dt;
        memcpy(raw[n++],s.v,sizeof(s.v));
        if(n==256){elapsed=t-stamp;n=0;captureState=2;}
    }
    bool send(R1USB::Line &line){
        if(captureState.load()!=2)return false;
        int j=snprintf(line.text,sizeof(line.text),"# FFT %d,%lu,%lu",pos,(unsigned long)elapsed,(unsigned long)worst);
        for(int i=0;i<8;i++)for(auto x:raw[pos++])j+=snprintf(line.text+j,sizeof(line.text)-j,",%d",int(x));
        strcpy(line.text+j,"\n");
        if(pos==256)captureState=0;
        return true;
    }
} burst;
void tuningReply(const char *label,const BenchTuning &t){
    char line[200];int n=snprintf(line,sizeof(line),"%s ",label);
    for(int i=0;i<BenchTuning::N;i++)n+=snprintf(line+n,sizeof(line)-n,"%s%d",i?",":"",int(t.v[i]));
    R1USB::reply(line);
}
bool labCommand(const char *cmd,const Output &out,bool enabled){
    if(!strcmp(cmd,"tuning")){tuningReply("TUNING",fc.tune);return true;}
    if(!strcmp(cmd,"spectrum")){
        if(enabled||out.armed||trip || captureState.load())R1USB::reply("FFT_BUSY lock outputs or wait");
        else captureState=1;
        return true;
    }
    bool hil=!strncmp(cmd,"hil ",4);
    if(!hil && strncmp(cmd,"tune9 ",6))return false;
    if(enabled || out.armed || out.linked || standalone || trip || gpio_get_level(GPIO_NUM_3) || state.load()==RC){
        R1USB::reply("LAB_ERROR requires SAFE LOCK transmitter off");return true;
    }
    if(hil){
        VirtualPacket packet;
        const char *p=cmd+4;
        for(int i=0;i<13;i++){
            char *end=nullptr;long n=strtol(p,&end,10);
            if(end==p||n< -20000||n>1800000||(i<12?*end!=',':*end!=0)){
                R1USB::reply("LAB_ERROR packet");return true;
            }
            packet.v[i]=n;p=end+1;
        }
        labLocked=true;editLock=true;
        if(!xQueueSend(hilPackets,&packet,0))R1USB::reply("LAB_ERROR HIL busy");
    }else{
        BenchTuning t;
        if(!t.parse(cmd+6)){R1USB::reply("LAB_ERROR invalid tuning");return true;}
        editLock=true;
        if(!xQueueSend(tuningWrites,&t,0))R1USB::reply("LAB_ERROR busy");
    }
    return true;
}
void labWorker(void*){
    VirtualRig rig;
    for(;;){
        VirtualPacket pkt;
        if(xQueueReceive(hilPackets,&pkt,pdMS_TO_TICKS(20))==pdTRUE && labLocked && editLock && !gpio_get_level(GPIO_NUM_3)){
            if(!pkt.v[0]){rig.c.cfg=fc.cfg;rig.c.tune=fc.tune;}
            if(!rig.batch(pkt.v)){R1USB::reply("LAB_ERROR restart simulation");continue;}
            char s[168];int n=snprintf(s,sizeof(s),"HIL %d",pkt.v[0]);
            for(int i=0;i<13;i++)n+=snprintf(s+n,sizeof(s)-n,",%d",rig.get(i));
            R1USB::reply(s);
        }
        BenchTuning t,back;
        if(xQueueReceive(tuningWrites,&t,0)==pdTRUE){
            if(!editLock||trip||gpio_get_level(GPIO_NUM_3)||savingMap.exchange(true)){
                R1USB::reply("LAB_ERROR storage busy");continue;
            }
            Preferences p;
            bool ok=p.begin(STORE,false)&&p.putUInt("bench",0)==4&&p.getUInt("bench",1)==0&&
                    p.putBytes("tune",&t,sizeof(t))==sizeof(t)&&
                    p.getBytes("tune",&back,sizeof(back))==sizeof(back)&&!memcmp(&t,&back,sizeof(t));
            p.end();savingMap=false;
            if(ok)tuningReply("TUNED",back);
            else R1USB::reply("LAB_ERROR write or verify");
        }
    }
}
