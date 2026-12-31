#ifndef ALEONIC_LEVEL31_H
#define ALEONIC_LEVEL31_H
#include <stdint.h>
#include "dynamics.h"
/* Speech envelope in mean absolute PCM, gain in Q10.
   Settings are single byte writes by the main task, sampled once per frame. */
extern volatile uint8_t fm_agc[5];
typedef struct { int gain; unsigned voiced,quiet,env; } Level31;
static inline int level31_target(Level31 *s,unsigned mean,unsigned peak,unsigned changes,int noise){
    volatile uint8_t *v=dynamics[0];
    int target=s->gain?s->gain:1024;
    unsigned high=rx_amp(50*v[1]),low=rx_amp(-50*v[2]);
    unsigned decay=rx_ms(v[3]);
    int voice=!noise && mean>=240 && peak>=500 && changes>=9 && changes<=59;
    if(voice || mean>1750){
        s->quiet=0;
        if(voice && s->voiced<4)s->voiced++;
        if(mean>=s->env)s->env=mean;
        else s->env-=(s->env-mean)*15/decay;
        int goal=(int)(rx_amp(50*v[0]-3600)*32768u/s->env);
        if(goal>(int)high)goal=(int)high;
        if(goal<(int)low)goal=(int)low;
        if(goal<target)target=goal;
        else if(s->voiced>=2 && voice)target+=(goal-target+1)/2;
    }else if(++s->quiet>=80){
        s->quiet=80;       /* the gain stays as the speech has left it: going back to 1 made the hiss in the pauses rise and fall */
    }
    if(target>(int)high)target=(int)high;
    if(target<(int)low)target=(int)low;
    return target;
}
#endif
