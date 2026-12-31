/* One writer, audio IRQ. No UART, allocation, or raw samples in this log.
   Compare the two already published input blocks, NEVER the live modem slot. */
#include "own.h"
#include "aleonic_rx.h"
extern volatile u8 css_monitor;
enum { RT_ZERO=1, RT_SAME=2, RT_WAIT=4, RT_PAIR=8, RT_MUTE=16, RT_START=32, RT_RX_EMPTY=64, RT_SILENT=128,
       RT_LATE=256, RT_HALF=512, RT_INVALID=1024, RT_EDGE=2048, RT_LOST=4096, RT_DRAIN=8192 };
typedef struct { u32 tick,hz,input,dac,flags,detail; } RxEvent;
typedef struct {
    u32 frames,mon,accepted,playing,total,counts[14];
    u32 last_in,last_dac,last_seq,last_late,last_drop,last_starve,active,hz,monitor,pending,prior;
    RxEvent events[128];
} RxTrace;
volatile RxTrace rx_trace;
void trace_input(const volatile u32 *now,u32 n,u32 peak,int fresh){
    volatile RxTrace *r=&rx_trace;
    if(fresh || rf_am){ r->pending=0; r->hz=0; return; }
    if(!peak){r->pending|=RT_ZERO;return;}
    const volatile u32 *prev=(const volatile u32 *)(0xa2200000u+((n-1)&1023)*256);
    if(prev[61]!=n-1)return;
    for(u32 j=0;j<60;j++)if(now[j]!=prev[j])return;
    r->pending|=RT_SAME;
}
/* Only a timing observation: a RT_WAIT followed by a RT_PAIR may be harmless.
   Inspect both sides of the FIFO and never fabricate/drop a frame here. */
void trace_output(AleonicRx *q,u32 seq,u32 half,u32 pos){
    volatile RxTrace *r=&rx_trace;
    u32 hz=rf_hz,in=live[L_SOUND],dac=live[L_PLAYED],late=live[L_LATE];
    u32 active=q->have_id,mon=css_monitor;
    u32 f=r->pending;r->pending=0;
    if(rf_am || core_state!=CORE_RX){r->active=0;return;}
    if(active || r->active){
        r->frames++;r->mon+=mon;r->playing+=q->playing;
        if(!active || !r->active || hz!=r->hz || r->monitor!=mon || dac-r->last_dac!=1){
            f=RT_EDGE;
        }else{
            u32 n=in-r->last_in;
            if(!n)f|=RT_WAIT;
            if(n>1)f|=RT_PAIR;
            if(n>seq-r->last_seq)f|=RT_MUTE;
            if(!q->count)f|=RT_RX_EMPTY;
            if(!q->playing)f|=RT_START;
            if(q->playing && !live[L_LOUDEST])f|=RT_SILENT;
            if(late!=r->last_late)f|=RT_LATE;
            if(q->dropped!=r->last_drop)f|=RT_LOST;
            if(q->underruns!=r->last_starve)f|=RT_DRAIN;
            if(pos>=480)f|=RT_INVALID;
            else if((pos>=240)==half)f|=RT_HALF;
        }
        /* Keep counting sustained conditions, but preserve their onset
           in the 128-event ring. Keep every edge, DMA miss, drain and
           pair even if two occurrences have identical flags. */
        if(f)for(u32 i=0;i<14;i++)if(f&(1u<<i))r->counts[i]++;
        if(f && (f!=r->prior || (f&(RT_EDGE|RT_PAIR|RT_LATE|RT_DRAIN|RT_LOST)))){
            u32 id=r->total;
            volatile RxEvent *e=r->events+(id&127);
            e->tick=TICKS;e->hz=hz;e->input=in;e->dac=dac;e->flags=f;
            e->detail=(mon<<31)|(q->playing<<30)|(half<<29)|(q->count<<16)|(pos&65535)|
                ((u32)!!W(0xa1b00080u)<<28)|((u32)!!(*(volatile u8*)0xa1b0001fu)<<27)|
                ((u32)!!sound_shut<<26)|((u32)!!rf_wide<<25);
            r->total=id+1;
        }
        r->prior=f;
    }
    r->active=active;r->monitor=mon;r->hz=hz;r->last_in=in;r->last_dac=dac;
    r->accepted=seq;r->last_seq=seq;r->last_late=late;
    r->last_drop=q->dropped;r->last_starve=q->underruns;
}
