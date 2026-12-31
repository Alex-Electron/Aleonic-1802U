/* Sound of the microphone on its way to the FM transmitter: 120 numbers at 8 kHz in, 120 out, 10 ms later. No hardware here.
   low cut (sub-audio tones keep their band) -> equaliser -> speech level -> compressor (shape.h) -> pre-emphasis 750 us, the opposite of fm_voice.h -> limiter that looks 5 ms ahead.
   The second processor holds the peaks at 1000 in narrow and in wide (there it doubles afterwards), the sub-audio tone included.
   limit must be 1000 less the share of the tone; the limiter here then keeps its slow level and its clipper from ever working on speech. */
#ifndef ALEONIC_MIC_H
#define ALEONIC_MIC_H
#include <stdint.h>
#include "mic_hp.h"
#include "shape.h"
enum { MIC_N=120, MIC_AHEAD=40 };
#ifndef MIC_DRIVE
#define MIC_DRIVE 2731                          /* smaller: denser and louder speech */
#define MIC_BACK 64
#endif
typedef struct {
    int32_t x[4][2],y[4][2];                    /* low cut, 1/16 */
    int gain,env,voiced;                        /* speech level, 1024 = as it comes */
    int32_t pre,was[5];
    int32_t late[2*MIC_AHEAD]; uint16_t need[2*MIC_AHEAD],low[MIC_AHEAD]; uint32_t sum; int at,hold;
    Shape shape;
    int peak;                                   /* loudest number of the last piece as it came, for a level bar */
} Mic;
static inline void mic_init(Mic *m){
    uint8_t *p=(uint8_t*)m; for(unsigned i=0;i<sizeof*m;i++)p[i]=0;
    m->gain=2048;                               /* what the owner's voice needs at 5 to 10 cm; the program goes on from the transmission before */
    m->hold=32768; for(int i=0;i<2*MIC_AHEAD;i++)m->need[i]=32767; for(int i=0;i<MIC_AHEAD;i++)m->low[i]=32767; m->sum=32767u*MIC_AHEAD;
}
/* limit: largest number that may come out */
static inline void mic_piece_mode(Mic *m,const int16_t in[MIC_N],int16_t out[MIC_N],int limit,int parrot){
    static int32_t v[MIC_N]; int total=0,peak=0,full=limit*58/64;      /* what is left covers the places between that are not looked at */
    for(int i=0;i<MIC_N;i++){
        int a=in[i]<0?-in[i]:in[i]; if(a>peak)peak=a;
        int32_t s=in[i]*16;
        for(int k=0;k<4;k++){
            const short *c=mic_hp[k];
            int64_t w=(int64_t)c[0]*s+(int64_t)c[1]*m->x[k][0]+(int64_t)c[2]*m->x[k][1]-(int64_t)c[3]*m->y[k][0]-(int64_t)c[4]*m->y[k][1];
            m->x[k][1]=m->x[k][0]; m->x[k][0]=s; s=(int32_t)((w+8192)>>14); m->y[k][1]=m->y[k][0]; m->y[k][0]=s;
        }
        v[i]=s=shape_tone(&m->shape,s); s/=16; total+=s<0?-s:s;
    }
    m->peak=peak;
    /* speech level: follows the loud syllables, waits in the pauses, so the noise of the room does not come up */
    int mean=total/MIC_N,from=m->gain,to=from;
    if(mean>=120 && mean*6>m->env){
        if(mean>m->env)m->env+=(mean-m->env+1)/2; else m->env-=(m->env-mean)/48;
        if(m->voiced<4)m->voiced++;
        int goal=3000*1024/(m->env?m->env:1); if(goal>6144)goal=6144; if(goal<256)goal=256;
        if(goal<from)to+=(goal-from)/2; else if(m->voiced>=4)to+=(goal-from+15)/16;
    }else if(m->env>120)m->env-=m->env/256;
    m->gain=to;
    for(int i=0;i<MIC_N;i++){
        int g=from+(to-from)*(i+1)/MIC_N;
        int32_t s=(int32_t)((int64_t)v[i]*g>>10);              /* 1/16 */
        v[i]=s>1600000?1600000:s<-1600000?-1600000:s;          /* 100000 as sound: far above anything the limiter lets through, and the products below stay in 32 bits */
    }
    shape_press(&m->shape,v,MIC_N,3000*16,1600000,0);
    for(int i=0;i<MIC_N;i++){
        int32_t s=v[i];
        int32_t e=(int32_t)((int64_t)((7*(s/16)-6*(m->pre/16))/5)*(limit*(65536/MIC_DRIVE))>>16); m->pre=s;       /* 1 at 1 kHz; a normal voice reaches the limit in its peaks */
        int a=e<0?-e:e,h;
        /* Repeated FM already passed through a receiver. Reduce crest factor
           before the existing lookahead, leaving the DCS/CTCSS budget intact. */
        if(parrot && tx_comp && a>2*limit){
            a=2*limit+(a-2*limit)/4;
            e=e<0?-a:a;
        }
        /* the loudest place lies between two numbers when the sound is high: look at the middle of the step two places back as well */
        h=(150*(m->was[1]+m->was[2])-25*(m->was[0]+m->was[3])+3*(e+m->was[4]))/256; if(h<0)h=-h; if(h>a)a=h;
        m->was[4]=m->was[3]; m->was[3]=m->was[2]; m->was[2]=m->was[1]; m->was[1]=m->was[0]; m->was[0]=e;
        int n=a>full?(int)((uint32_t)full*32767u/(uint32_t)a):32767;
        int at=m->at; m->late[at]=e; m->need[at]=(uint16_t)n;
        int low=n; for(int k=1;k<MIC_AHEAD;k++){ int j=at-k; if(j<0)j+=2*MIC_AHEAD; if(m->need[j]<low)low=m->need[j]; }
        m->hold+=MIC_BACK*(tx_comp>3?1:1+tx_comp); if(m->hold>low)m->hold=low;               /* down at once, back up in 32768/MIC_BACK numbers, with the compressor two to four times as fast; the mean below makes both smooth */
        int l=at%MIC_AHEAD; m->sum+=(uint32_t)m->hold-m->low[l]; m->low[l]=(uint16_t)m->hold;
        int j=at-(MIC_AHEAD-1); if(j<0)j+=2*MIC_AHEAD;
        int g2=(int)(m->sum/MIC_AHEAD),o=(int)((int64_t)m->late[j]*g2>>15);
        out[i]=(int16_t)(o>limit?limit:o<-limit?-limit:o);
        m->at=at+1==2*MIC_AHEAD?0:at+1;
    }
}
static inline void mic_piece(Mic *m,const int16_t in[MIC_N],int16_t out[MIC_N],int limit){
    mic_piece_mode(m,in,out,limit,0);
}
#endif
