/* Sound of the microphone on its way to the speech coder of DMR: 120 numbers at 8 kHz in and out, 2.5 ms later. No hardware here.
   low cut 130 Hz (hum, wind, steps) -> equaliser -> speech level as in mic.h, waits in the pauses -> compressor (shape.h) -> peaks held under full strength, softly and in advance.
   Other than for FM: no pre-emphasis, no dense peaks; the coder wants the voice as it is */
#ifndef ALEONIC_SAY_H
#define ALEONIC_SAY_H
#include <stdint.h>
#include "shape.h"
enum { SAY_N=120, SAY_AHEAD=20, SAY_TOP=30000, SAY_GOAL=4200 };      /* goal: mean of the loud pieces, about -16 dB */
typedef struct { int32_t x1,x2,y1,y2; int gain,env,voiced,hold,peak,at; int32_t late[SAY_AHEAD]; Shape shape; } Say;
static inline void say_init(Say *m){ uint8_t *p=(uint8_t*)m; for(unsigned i=0;i<sizeof*m;i++)p[i]=0; m->gain=2048; m->hold=32768; }
static inline void say_piece(Say *m,const int16_t in[SAY_N],int16_t out[SAY_N]){
    static int32_t v[SAY_N]; int total=0,peak=0;
    for(int i=0;i<SAY_N;i++){
        int a=in[i]<0?-in[i]:in[i]; if(a>peak)peak=a;
        int32_t x=in[i]*8; int64_t w=(int64_t)15242*(x-2*m->x1+m->x2)+(int64_t)30406*m->y1-(int64_t)14181*m->y2;      /* Butterworth, 2nd order, 1/16384 */
        int32_t y=(int32_t)((w+8192)>>14); m->x2=m->x1; m->x1=x; m->y2=m->y1; m->y1=y; v[i]=y=shape_tone(&m->shape,y); total+=(y<0?-y:y)>>3;
    }
    m->peak=peak;
    int mean=total/SAY_N,from=m->gain,to=from;
    if(mean>=60 && mean*6>m->env){
        if(mean>m->env)m->env+=(mean-m->env+1)/2; else m->env-=(m->env-mean)/48;
        if(m->voiced<4)m->voiced++;
        int goal=SAY_GOAL*1024/(m->env?m->env:1); if(goal>8192)goal=8192; if(goal<128)goal=128;      /* +18 .. -18 dB */
        if(goal<from)to+=(goal-from)/2; else if(m->voiced>=4)to+=(goal-from+15)/16;
    }else if(m->env>60)m->env-=m->env/256;
    m->gain=to;
    for(int i=0;i<SAY_N;i++){
        int g=from+(to-from)*(i+1)/SAY_N; int64_t s=(int64_t)v[i]*g>>13; v[i]=(int32_t)(s>400000?400000:s<-400000?-400000:s);
    }
    shape_press(&m->shape,v,SAY_N,SAY_GOAL,400000,1);
    for(int i=0;i<SAY_N;i++){
        int32_t e=v[i],a=e<0?-e:e;
        int need=a>SAY_TOP?(int)((uint32_t)SAY_TOP*32768u/(uint32_t)a):32768;      /* 30000*32768 fits into 32 bits */
        if(need<m->hold)m->hold-=(m->hold-need)/4+1; else { m->hold+=24; if(m->hold>32768)m->hold=32768; }      /* down within the 20 numbers, back up in 0.17 s */
        int32_t o=(int32_t)((int64_t)m->late[m->at]*m->hold>>15); m->late[m->at]=e; if(++m->at==SAY_AHEAD)m->at=0;
        out[i]=(int16_t)(o>32000?32000:o<-32000?-32000:o);
    }
}
#endif
