/* Equaliser and speech compressor for sending, FM and DMR alike. No hardware here. Everything off or flat: not one bit is changed.
   Equaliser: behind the low cut, before the speech level, so a band turned up does not make the whole louder.
   Compressor: behind the speech level. Quiet syllables come nearer to the loud ones; more than 27 dB under them it is the room, and that is not lifted.
   The whole becomes louder as well (FM 2.5, 4.5, 6.5 dB, DMR 1.5, 3, 4.5 dB into the limiter behind it, which holds the peaks). */
#ifndef ALEONIC_SHAPE_H
#define ALEONIC_SHAPE_H
#include <stdint.h>
#include "shape_tab.h"
extern uint8_t tx_comp,tx_eq[3];                /* 0 off, 1 low, 2 middle, 3 high; bands 0..6 = -9..+9 dB, 3 = flat */
enum { SHAPE_STEP=40 };                         /* 5 ms */
typedef struct { int32_t x[3][2],y[3][2]; int env,gain; } Shape;          /* gain 1/2048; 0 = not yet */
static inline int32_t shape_tone(Shape *m,int32_t s){
    for(int k=0;k<3;k++){
        int n=tx_eq[k]; if(n==3 || n>6)continue;
        const int32_t *c=shape_eq[k][n];
        int64_t w=(int64_t)c[0]*s+(int64_t)c[1]*m->x[k][0]+(int64_t)c[2]*m->x[k][1]-(int64_t)c[3]*m->y[k][0]-(int64_t)c[4]*m->y[k][1];
        m->x[k][1]=m->x[k][0]; m->x[k][0]=s; s=(int32_t)((w+4096)>>13); m->y[k][1]=m->y[k][0]; m->y[k][0]=s;
    }
    return s;
}
/* n numbers, a multiple of 40; loud: mean of the loud syllables in the same unit, at least 64; top: nothing larger comes out; way: 0 FM, 1 DMR */
static inline void shape_press(Shape *m,int32_t *v,int n,int loud,int32_t top,int way){
    if(!tx_comp || tx_comp>3){ m->gain=0; return; }
    const uint16_t *t=shape_lift[way][tx_comp-1];
    for(;n>0;n-=SHAPE_STEP,v+=SHAPE_STEP){
        int32_t sum=0; for(int i=0;i<SHAPE_STEP;i++)sum+=(v[i]<0?-v[i]:v[i])>>4; int a=sum*16/SHAPE_STEP;
        if(a>m->env)m->env+=(a-m->env)*3/4; else m->env-=(m->env-a)/20;                       /* up within the 5 ms, down in 0.1 s */
        /* place in the table: 2 log2(4 loud/env), in 1/64 */
        int e=m->env<1?1:m->env,p=0; uint32_t q=(uint32_t)loud*4u; while(q>=(uint32_t)e*2u && p<10*128){ e*=2; p+=128; }
        if(q<(uint32_t)e)p=0; else p+=(int)((q-(uint32_t)e)/(((uint32_t)e>>7)+1u));           /* straight between the octaves: at most 0.5 dB beside */
        if(p>20*64-1)p=20*64-1;
        int i0=p>>6,g=t[i0]+((int)t[i0+1]-t[i0])*(p&63)/64,from=m->gain?m->gain:g;
        for(int i=0;i<SHAPE_STEP;i++){ int64_t s=(int64_t)v[i]*(from+(g-from)*(i+1)/SHAPE_STEP)>>11; v[i]=(int32_t)(s>top?top:s<-top?-top:s); }
        m->gain=g;
    }
}
#endif
