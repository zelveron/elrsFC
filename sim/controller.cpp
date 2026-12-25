// SPDX-License-Identifier: GPL-3.0-only
#include "R1Sim.h"
static mini::VirtualRig rig;
static int values[13];
extern "C" {
__attribute__((export_name("put"))) void put(int i,int value){
    if(i>=0 && i<13)values[i]=value;
    if(i>=100 && i<172)reinterpret_cast<unsigned char*>(&rig.c.cfg)[i-100]=value;
    if(i>=200 && i<220)rig.c.tune.v[i-200]=value;
}
__attribute__((export_name("step"))) int step(){
    return rig.c.cfg.valid() && rig.c.tune.valid() && rig.batch(values);
}
__attribute__((export_name("get"))) int get(int i){return rig.get(i);}
}
