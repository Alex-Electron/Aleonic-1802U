#ifndef ALEONIC_DMR_LEVEL_H
#define ALEONIC_DMR_LEVEL_H
#include <stdint.h>
extern volatile uint8_t dmr_curve;
/* One 20 ms frame, no additional queue. Track the upper envelope of
   syllables, hold through pauses and never learn gain from near silence. */
typedef struct { uint32_t source, tick; int gain, envelope, floor, last; unsigned quiet, voiced; } DmrLevel;
#include "dynamics.h"
extern uint8_t dmr_level;
/* Logarithmic interpolation between 16 mantissas per octave. */
static inline int rx_db(unsigned mean){
    static const int16_t table[]={0,53,102,149,194,236,277,315,352,388,422,454,486,517,546,574,602};
    if(!mean)return -9600;
    int db=0;
    while(mean<32768){mean*=2;db-=602;}
    unsigned i=(mean>>11)-16;
    return db+table[i]+((table[i+1]-table[i])*(int)(mean&2047)+1024)/2048;
}
static __attribute__((noinline)) int comp_compute(unsigned digital,unsigned mean,unsigned old,unsigned unused){
    (void)unused;
    volatile uint8_t *v=dynamics[2+digital];
    int over=rx_db(mean)+6000-50*v[0];
    int target=rx_amp(50*v[2]-1200-reduction(over,10+v[1]));
    if(!old || target<=(int)old)return target;
    unsigned ms=rx_ms(v[3]),dt=digital?20:15;
    return old+((target-old)*dt+ms-1)/ms;
}
static inline void level_voice(DmrLevel *s,int16_t *pcm,uint32_t source,uint32_t tick,int conceal){
    if(!s->gain || source!=s->source || tick-s->tick>2458)
        *s=(DmrLevel){.source=source,.gain=1024,.last=1024,.floor=100};
    s->tick=tick;
    int total=0,peak=0;
    for(int i=0;i<160;i++){
        int x=pcm[i],a=x<0?-x:x;
        total+=a;if(a>peak)peak=a;
    }
    int mean=total/160,from=s->gain,to=from;
    /* Atomic snapshot. Only detected speech raises gain. Hold across
       pauses, allow loud unvoiced frames to lower the gain. */
    volatile uint8_t *v=dynamics[1];
    /* Keep the same gain on decoder concealment, including its fade.
       Do not treat reconstructed PCM as fresh envelope evidence. */
    if(conceal)to=s->last;
    else if(dmr_level==2)to=comp_compute(1,mean,from,0);
    else{
        int target=rx_amp(50*v[0]-3600)*32,high=rx_amp(50*v[1]),low=rx_amp(-50*v[2]);
        /* No VAD or amplitude gate. Release slows continuously in pauses. */
        if(mean>s->envelope)s->envelope=mean;
        else {
            int diff=s->envelope-mean;
            s->envelope-=(diff<mean?diff:mean)*20/rx_ms(v[3]);
        }
        if(s->envelope){
        int goal=target*1024/s->envelope;
        to=goal<from?goal:from+(goal-from+3)/4;
        }
    if(to<low)to=low;
    if(to>high)to=high;
    }
    if(!conceal)s->gain=to;
    from=s->last;
    int cap=peak?32767*1024/peak:16384;
    if(cap<1024)cap=1024;
    if(to>cap)to=cap;
    if(from>cap)from=cap;
    s->last=to;
    int ramp=from*160;
    for(int i=0;i<160;i++){
        ramp+=to-from;
        pcm[i]=(int16_t)((int)pcm[i]*(ramp/160)/1024);
    }
    if(meter_pick==2)meter_feed(2,peak,pcm,to,dmr_level);
}
#endif
