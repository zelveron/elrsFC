// SPDX-License-Identifier: GPL-3.0-only
// Sensor corrections in board axes. Level reference in aircraft FRD.
struct BenchTuning {
    // offsets/spans in mg, trim in .01 deg, gain %, ramp ms, twin %,
    // hard iron offsets and half spans in counts, compass alignment in deg.
    enum {N=20};
    int16_t v[N]={0,0,0,1000,1000,1000,0,0,100,100,100,180,0,0,0,0,0,0,0,0};
    bool valid() const {
        for(int i=0;i<3;i++){
            if(abs(int(v[i]))>150 || v[3+i]<800 || v[3+i]>1200 ||
               v[i+8]<20 || v[i+8]>180 || abs(int(v[i+13]))>12000)return false;
            if((v[16]||v[17]||v[18]) && (v[i+16]<200||v[i+16]>8000))return false;
        }
        return abs(int(v[6]))<=800 && abs(int(v[7]))<=800 &&
            v[11]>=0 && v[11]<=600 && v[12]>=0 && v[12]<=30 && abs(int(v[19]))<=180;
    }
    V correct(V a)const{
        return {(a.x*1000-v[0])/v[3],(a.y*1000-v[1])/v[4],(a.z*1000-v[2])/v[5]};
    }
    bool parse(const char *s){
        BenchTuning tmp;
        for(int i=0;i<N;i++){
            bool neg=*s=='-'; if(neg)++s;
            if(*s<'0'||*s>'9')return false;
            int a=0;
            do{a=10*a+*s++-'0';if(a>30000)return false;}while(*s>='0'&&*s<='9');
            tmp.v[i]=neg?-a:a;
            if(i+1<N && *s++!=',')return false;
        }
        if(*s||!tmp.valid())return false;
        *this=tmp;return true;
    }
};
struct Attitude {
    float roll=0,pitch=0,p=0,q=0,yawRate=0,relativeYaw=0;
    bool valid=false;
    float qw=1,qx=0,qy=0,qz=0,noise=0,cutoff=30;
    V lastW={},smooth={};
    int16_t trimR=0,trimP=0;
    void update(V a,V w,float dt){
        constexpr float deg=57.2957795f;
        float norm=a.norm();
        if(!isfinite(norm)||!isfinite(w.norm())||!isfinite(dt)){valid=false;return;}
        bool trusted=norm>.86f && norm<1.14f;
        if(!valid || dt>.03f || dt<=0){
            valid=false;if(!trusted)return;
            float r=.5f*atan2f(-a.y,-a.z),t=.5f*atan2f(a.x,sqrtf(a.y*a.y+a.z*a.z));
            qw=cosf(r)*cosf(t); qx=sinf(r)*cosf(t); qy=cosf(r)*sinf(t); qz=-sinf(r)*sinf(t);
            lastW=smooth=w;noise=0;cutoff=30;
        }else{
            noise+=dt/(.10f+dt)*(fminf(180.f,(w-lastW).norm())-noise);lastW=w;
            cutoff=9.f+27.f/(1.f+.05f*noise);
            float k=6.2831853f*dt*cutoff;
            smooth=smooth+(w-smooth)*(k/(1+k));
            V rate=smooth*(1.f/deg);
            if(trusted){
                V g={2*(qw*qy-qx*qz),-2*(qw*qx+qy*qz),2*(qx*qx+qy*qy)-1};
                V e={a.y*g.z-a.z*g.y,a.z*g.x-a.x*g.z,a.x*g.y-a.y*g.x};
                float weight=fmaxf(0,1-fabsf(norm-1)/.14f);
                rate=rate+e*(2.35f*weight/norm);
            }
            V h=rate*(dt*.5f);
            float a0=qw,a1=qx,a2=qy,a3=qz;
            qw-=a1*h.x+a2*h.y+a3*h.z;
            qx+=a0*h.x+a2*h.z-a3*h.y;
            qy+=a0*h.y+a3*h.x-a1*h.z;
            qz+=a0*h.z+a1*h.y-a2*h.x;
            float n=1.f/sqrtf(qw*qw+qx*qx+qy*qy+qz*qz);
            qw*=n;qx*=n;qy*=n;qz*=n;
        }
        roll=deg*atan2f(2*(qw*qx+qy*qz),1-2*(qx*qx+qy*qy))-trimR*.01f;
        pitch=deg*asinf(limit(2*(qw*qy-qz*qx),1))-trimP*.01f;
        relativeYaw=deg*atan2f(2*(qw*qz+qx*qy),1-2*(qy*qy+qz*qz));
        p=smooth.x;q=smooth.y;yawRate=smooth.z;
        valid=isfinite(roll)&&isfinite(pitch)&&isfinite(relativeYaw);
    }
};
