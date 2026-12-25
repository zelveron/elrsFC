// SPDX-License-Identifier: GPL-3.0-only
// Native tests of the shipping parser, session state, mixer and motor pin calls.
#include <cassert>
#include <atomic>
#include <cstdio>
#include <string>
#include "R1ServoTest.h"
using namespace mini;
using std::to_string;
namespace {
using gpio_num_t=int;
constexpr int ESP_OK=0, GPIO_MODE_INPUT_OUTPUT=3, OUTPUT=1, LOW=0,HIGH=1,GATE=3,GPIO_NUM_3=3;
constexpr int outputs[]={21,5,6,7,8,9,10,11};
constexpr int RC=4,WAIT=0,BIND=1;
Controller fc; ServoTest surfaceTest;Attitude att; Output out;
std::atomic<bool> testBoot{false};std::atomic<int> captureState{0};
bool trip=false,pwmOk=true,standalone=false,profile=false,editLock=false,pendingMap=false,
     savingMap=false,setupMode=false,labLocked=false,bindNow=false,servo=false,throttle=false,benchTested=false;
uint32_t now=10000,usbWatch=1;
bool attached[25]={},high[25]={},fail=false;int signals[25]={};
void status(const char*){}
uint32_t millis(){return now;}
bool watching(uint32_t){return true;}
void lock(){high[GATE]=false;servo=throttle=false;fc.reset();}
void ledcWrite(int i,int v){assert(!high[GATE]&&v==0);signals[outputs[fc.cfg.header(i)-1]]=v;}
void ledcDetachPin(int p){assert(!high[GATE]);attached[p]=false;}
void pinMode(int,int){}
void digitalWrite(int p,int v){high[p]=v;}
int gpio_set_level(int p,int v){high[p]=v;return 0;}
int gpio_get_level(int p){return high[p];}
int gpio_set_direction(int,int){return fail?-1:0;}
void pulse(int i,int width){
 assert(i!=2&&!(i==4&&fc.cfg.airframe==3));assert(width>=1000&&width<=2000);
 int pin=outputs[fc.cfg.header(i)-1];assert(attached[pin]);signals[pin]=width;
}
#include "servo_commands.inc"
void tick(const Frame &fr,int mode=WAIT,bool healthy=true){
 bool drivingTest=false;
 assert(surfaceTest.latched());
 #include "servo_output.inc"
 assert(!out.armed&&!throttle&&!servo);
 for(int i=0;i<6;i++)if(i==2||(i==4&&fc.cfg.airframe==3)){
     int p=outputs[fc.cfg.header(i)-1];
     assert(!attached[p]&&!signals[p]&&!out.us[i]);
 }
 assert(high[GATE]==(surfaceTest.phase==ServoTest::Running));
}
void init(const Settings &s){
 fc=Controller{};fc.cfg=s;assert(s.valid());out=Output{};
 trip=fail=profile=editLock=setupMode=false;testBoot=false;
 surfaceTest=ServoTest{};surfaceTest.ticket=3988765432u;
 now=10000;lock();
 for(int i=0;i<6;i++)if(s.header(i)){
    int p=outputs[s.header(i)-1];attached[p]=true;high[p]=false;signals[p]=s.neutral(i);
 }
}
void cmd(const std::string &s){assert(handleTest(s.c_str(),out,true));}
void start(int radio=0){cmd("stbegin "+to_string(surfaceTest.ticket)+","+to_string(now-25)+","+to_string(radio));}
void beat(std::string v="0,0,0,0,0,0"){
 cmd("stset "+to_string(surfaceTest.ticket)+","+to_string(now-25)+","+v);
}
Frame neutral(){
 Frame f;f.count=1;f.time=now;f.auxSeen=0x7f;
 for(auto &ch:f.ch)ch=992;
 for(auto &t:f.auxTime)t=now;
 f.ch[4]=f.ch[5]=172;
 f.ch[fc.cfg.input[2]-1]=fc.cfg.pilot[2]?1812:172;return f;
}
void txRun(){
 start(1);
 for(int i=0;i<260;i++){
  now+=4;if(!(i%25))beat();tick(neutral(),RC);
  if(i<249)assert(!high[GATE]);
 }
 assert(high[GATE]);
}
}
int main(){
 int maps=0;
 for(int type=0;type<4;type++)for(int offset=0;offset<8;offset++){
  Settings s;s.airframe=type;
  for(int i=0;i<5;i++)s.port[i]=1+(offset+i)%8;
  if(type==1)s.port[1]=0;
  s.flapPort=1+(offset+5)%8;
  s.trim[0]=120;s.minus[0]=60;s.plus[0]=70;s.travel[0]=75;
  init(s);start();tick(neutral());assert(!high[GATE]);now+=100;beat();tick(neutral());assert(high[GATE]);
  for(int sign:{1,-1,0}){
   for(int i=0;i<145;i++){
    now+=4;
    if(!(i%25))beat(to_string(1000*sign)+",0,0,0,0,0");
    int prev=out.us[0];tick(neutral());assert(abs(out.us[0]-prev)<=4);
   }
   assert(out.us[0]==(sign==1?1783:sign==-1?1295:1520));
  }
  cmd("ststop");assert(!high[GATE]);tick(neutral());
  for(auto s:{"pwm","servo","savebench","hil 0","set6 1","bind","cal"}){cmd(s);tick(neutral());assert(!high[GATE]);}
  start();now+=100;beat();tick(neutral());assert(high[GATE]);
  now+=400;tick(neutral());assert(surfaceTest.cause==ServoTest::Expired);
  init(s);txRun();auto f=neutral();f.ch[0]=1812;tick(f,RC);assert(out.us[0]>1520);
  f.ch[4]=1812;tick(f,RC);assert(!high[GATE]);maps++;
 }
 printf("PASS %d maps, remapped motor pins, dual motor inhibit, trims, endpoints, slew, ESC and ARM lock\n",maps);
 Settings s;s.airframe=3;s.port[4]=7;s.pilot[2]=1;
 for(int n=0;n<7;n++){
  init(s);txRun();auto f=neutral();
  if(n==0)f.ch[2]=172;
  if(n==1)f.ch[5]=992;
  if(n==2)f.time-=150;
  if(n==3)f.auxTime[0]-=351;
  if(n==4)f.ch[4]=992;
  tick(f,n==5?WAIT:RC,n!=6);assert(!high[GATE]);
 }
 for(auto bad:{"1,0,1,0,0,0","0,0,0,0,1,0","1001,0,0,0,0,0","0,0,0,0,0","0,0,0,0,0,0x","4294967296,0,0,0,0,0"}){
  init(s);start();now+=100;beat();tick(neutral());assert(high[GATE]);now+=100;beat(bad);assert(!high[GATE]);
 }
 init(s);start();now+=100;beat();tick(neutral());beat();assert(!high[GATE]);
 init(s);start();now+=100;beat();tick(neutral(),RC);assert(!high[GATE]);
 init(s);start();now+=401;tick(neutral());assert(!high[GATE]);
 init(s);start();now+=100;beat();tick(neutral());setupMode=true;tick(neutral());assert(!high[GATE]);
 init(s);fail=true;start();assert(trip&&!high[GATE]);
 init(s);profile=true;start();assert(!surfaceTest.latched());
 init(s);editLock=true;start();assert(!surfaceTest.latched());
 init(s);cmd("stbegin 3988765432,1,0");assert(!surfaceTest.latched());
 init(s);now=0xffffffd0u;start();now+=100;beat();tick(neutral());assert(high[GATE]);
 for(int i=1;i<=1199;i++){now+=100;beat();tick(neutral());}
 assert(surfaceTest.cause==ServoTest::Limit&&!high[GATE]);
 puts("PASS rejected bad or stale USB, throttle commands, RC loss, wrong mode, reversed throttle, IMU, hardware faults, time wrap and 120 s stop");
}
