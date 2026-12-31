#ifndef ALEONIC_TIME_SHIFT
#define ALEONIC_TIME_SHIFT
#include "replay.h"
#include "shift_capacity.h"
/* Private speaker delay, single audio IRQ. Foreground commands mask that IRQ.
   Keep one spare block so that even a full queue can play before eviction. */
enum { TS_LIVE, TS_PAUSE, TS_PLAY, TS_FAST };
typedef struct {
#ifdef TS_BANK
    /* Control state remains in zeroed BSS. All audio is written before read. */
    _Static_assert((TS_LIMIT+1)*48+2048<=HQ_STRIDE-LONG_BLOCKS*48,"Time Shift overlap");
#define TS_BLOCK(q,i) (TS_BANK+(i)*48)
#else
    _Alignas(4) uint8_t data[TS_LIMIT+1][48];
#define TS_BLOCK(q,i) ((q)->data[i])
#endif
    uint16_t read,write,count;
    uint8_t mode,lost;
} TimeShift;
static inline void ts_live(TimeShift *q){
    q->mode=q->lost=q->read=q->write=q->count=0;
}
static inline unsigned ts_next(unsigned at){return at==TS_LIMIT?0:at+1;}
static inline void ts_pop(TimeShift *q,int16_t *y){
    rp_unpack(TS_BLOCK(q,q->read),y);
    q->read=ts_next(q->read);
    q->count--;
}
static inline void ts_audio(TimeShift *q,int16_t *y,int accepted){
    if(!q->mode)return;
    if(accepted<0){ts_live(q);return;}
    if(!accepted)for(unsigned i=0;i<RP_N;i++)y[i]=0;
    rp_pack(TS_BLOCK(q,q->write),y);
    q->write=ts_next(q->write);
    q->count++;
    if(q->mode==TS_PAUSE){
        if(q->count>TS_LIMIT){
            q->read=ts_next(q->read);
            q->count--;q->lost=1;
        }
        for(unsigned i=0;i<RP_N;i++)y[i]=0;
        return;
    }
    ts_pop(q,y);
    if(q->mode==TS_FAST && q->count){
        int16_t second[RP_N];
        ts_pop(q,second);
        for(unsigned i=0;i<RP_N/2;i++)y[i]=(y[2*i]+y[2*i+1])/2;
        for(unsigned i=0;i<RP_N/2;i++)y[RP_N/2+i]=(second[2*i]+second[2*i+1])/2;
    }
    if(!q->count)ts_live(q);
}
#endif
