#ifndef ALEONIC_BATTERY_H
#define ALEONIC_BATTERY_H
#include <stdint.h>
/* Observe Night's eight-sample sum. Never drive charger GPIOs.
   The cradle feeds the pack through its own contacts; no pin of the radio shows it. Measured 24.12.2026:
   put in +160 within two seconds, taken out -166 within one, noise 5,
   speaker 10. Only show estimated charging after a large sustained rise.
   Do not arm on small drifts or a short rebound. At startup require three
   substantial 30-second increases. Removal remains more sensitive. */
#define BATTERY_STEP 112
typedef struct {
    uint32_t at, total, prev;
    uint16_t last[3];                                  /* one, two and three seconds ago */
    uint8_t count, rises, mark, seen;
} BatteryTrend;
static inline unsigned battery_update(BatteryTrend *b,uint32_t now,uint32_t sum,
                                       int enabled,int connected,unsigned state){
    if(enabled){
        *b=(BatteryTrend){.mark=(connected && state==1)?1:0};
        return b->mark;
    }
    if(sum<8*250 || sum>8*1023 || (now-b->at>5000))
        *b=(BatteryTrend){.at=now};
    if(now-b->at<1000)return b->mark;
    b->at=now;
    int was=b->last[2],d=(int)sum-was,e=b->last[0]-was,step=b->seen<10?0:d>=BATTERY_STEP && e>=BATTERY_STEP?2:d<=-64 && e<=-64?1:0;
    b->last[2]=b->last[1]; b->last[1]=b->last[0]; b->last[0]=(uint16_t)sum;
    if(b->seen<10)b->seen++;
    if(step){
        b->mark=step==2?2:0; b->rises=0; b->prev=b->total=0; b->count=0;
        b->last[1]=b->last[2]=(uint16_t)sum;           /* one step counts once */
        return b->mark;
    }
    b->total+=sum;
    if(++b->count==30){
        unsigned avg=b->total/30;
        b->total=0; b->count=0;
        if(b->mark){                                   /* full, the voltage stands still: the mark stays. Falling: taken out unseen */
            if(avg+24<b->prev){ b->mark=0; b->rises=0; b->prev=avg; }
            else if(avg>b->prev)b->prev=avg;
            return b->mark;
        }
        if(!b->prev || avg<b->prev+28)b->rises=0;
        else if(++b->rises==3)b->mark=2;
        b->prev=avg;
    }
    return b->mark;
}
/* Display only. Night 880d1280 before the upward latch at 880d1620.
   The radio continues to use its original battery protection logic. */
static inline unsigned battery_pct(unsigned adc,unsigned empty,unsigned full,unsigned fallback){
    if(empty<250 || full>1023 || full<=empty+55 || adc<250 || adc>1023 || fallback>100)
        return fallback;
    if(adc<=empty)return 0;
    if(adc>=full)return 100;
    unsigned d=adc-empty;
    if(d<=43)return 10-(43-d)*10/44;
    if(d<=55)return 20-(55-d)*10/13;
    unsigned p=((43*d+2841)*d+1694)>>15;
    return p<21?21:p>100?100:p;
}
#endif
