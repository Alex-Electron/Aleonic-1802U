#ifndef ALEONIC_ACTIVITY_H
#define ALEONIC_ACTIVITY_H
#include "scan.h"
#include "lab_tools.h"
#include "slots.h"
#include "sweep.h"
enum { RL_CAP=32, RL_ROWS=RL_CAP+4, RL_ZONE=4, RL_CALLS=24, RL_MIN=20 };
/* Even a single-channel sweep at 16 ms yields at most 3751 samples/min.
   Two 12-bit counters keep all 60 minutes without reducing the stack. */
typedef struct __attribute__((packed)) { unsigned total:12,busy:12; } RLBucket;
_Static_assert(sizeof(RLBucket)==3,"zone history budget");
static void rl_add(RLBucket *b,int busy){
    if(b->total<4095){b->total++;b->busy+=!!busy;}
}
typedef struct { uint32_t total,busy; } RLCount;
typedef struct {
    uint32_t hz,start,span,sub,from,to,event;
    uint16_t channel;
    uint8_t mode:4,slot:4;
    uint8_t peak,cc,kind,audio,wraps;
} RLCall;
#ifdef APP_DISCOVERY
#include "discovery.h"
extern uint8_t rf_wide;
#endif
typedef struct {
    uint32_t channels[RL_CAP],fresh,signal;
    uint8_t bank,mode,probe;
    RLHistory history;
    RLBucket bin[RL_ROWS][60];
    uint32_t pin[4],pending,epoch,last,serial;
    RLCall calls[RL_CALLS],live;
    uint8_t minute,head,count,active,valid,busy;
    uint8_t tab,row,window,offset,rank,epoch_wraps;
#ifdef RL_LAST
    uint8_t saving,observed_ts;
    uint32_t save_event,save_channel,save_hz;
#endif
    int16_t dbm[RL_CAP];
    uint32_t recent;
    uint8_t history_bars,points;
    int16_t crest[RL_CAP],peak_row;
    uint8_t age[RL_CAP];
    int16_t pass_dbm[RL_CAP],pass_crest[RL_CAP];
    uint16_t member[RL_CAP];
    uint8_t used,last_peak; /* One-based, zero until a clear pass. */
    int16_t listen_db;
    struct ZoneStat { uint32_t last; uint16_t calls,tone; } stats[RL_CAP];
} RadioLab;
typedef struct { uint8_t row[32][RL_CAP],next,count,show,sweeps,peak[RL_CAP]; int16_t floor,held_floor; } ZoneWater;
static uint8_t water_shift; /* 0..3, retained until power off */
_Static_assert(sizeof(ZoneWater)<=2048,"plot overlay");
static ZoneWater *zone_water(void);
static int rl_width(const RadioLab *r){
    return r->bank>=RL_ZONE?r->used:!r->bank?16:r->bank==3?5:RL_CAP;
}
static const uint8_t rl_minutes[]={5,15,30,60};
static uint32_t rl_freq(const RadioLab *r,int i){
    if((unsigned)i>=RL_ROWS)return 0;
    if(i>=RL_CAP)return r->pin[i-RL_CAP];
    if(i>=rl_width(r))return 0;
    if(!r->bank)return 446006250u+12500u*i;
    if(r->bank>=RL_ZONE)return r->channels[i];
    unsigned k=(r->bank-1)*RL_CAP+i;
    return k<69?433075000u+25000u*k:0;
}
static void rl_clock(RadioLab *r,uint32_t now_ms){
    uint32_t n=(now_ms-r->epoch)/60000;
    uint32_t next=r->epoch+n*60000;
    if(next<r->epoch)r->epoch_wraps++;
    r->epoch=next;
    if(n>60)n=60;
    while(n--){
        r->minute=(r->minute+1)%60;
        for(int i=0;i<RL_ROWS;i++)r->bin[i][r->minute]=(RLBucket){0};
    }
    if(now_ms-r->last>450)r->valid=r->active=0;
}
static void rl_observe(RadioLab *r,uint32_t hz,int busy){
    if(!hz)return;
    for(int i=0;i<RL_ROWS;i++)if(hz==rl_freq(r,i)){
        RLBucket *b=&r->bin[i][r->minute];
        rl_add(b,busy);
        return;
    }
}
/* Only exact bins of a completed linear range. Count threshold crossings,
   not membership in the truncated list of local maxima. */
static inline __attribute__((always_inline)) void rl_range(RadioLab *r,const Sweep *swp,uint32_t base,uint32_t step,uint32_t end){
    if(!step || step==8333)return;
    for(int row=0;row<RL_ROWS;row++){
        uint32_t hz=rl_freq(r,row);
        if(!hz || hz<base || (hz-base)%step)continue;
        uint32_t k=(hz-base)/step;
        if(k<swp->first || k>end || k>=swp->count)continue;
        int threshold=swp->fixed?swp->fixed:sweep_noise(swp,k)+swp->above;
        rl_observe(r,hz,sweep_level(swp,k)>=threshold);
    }
}
static RLCount rl_sum(const RadioLab *r,int i){
    RLCount c={0};
    for(int j=0;j<rl_minutes[r->window];j++){
        RLBucket b=r->bin[i][(60+r->minute-j)%60];
        c.total+=b.total; c.busy+=b.busy;
    }
    return c;
}
/* Compare fractions exactly without a 64-bit division on MIPS. */
static int rl_rank(const RadioLab *r,int pos,int *count){
    int order[RL_ROWS],n=0;
    RLCount score[RL_ROWS];
    for(int i=0;i<RL_ROWS;i++){
        RLCount a=score[i]=rl_sum(r,i);
        if(a.total<RL_MIN)continue;
        int j=n++;
        while(j){
            RLCount b=score[order[j-1]];
            if((uint64_t)b.busy*a.total<=(uint64_t)a.busy*b.total)break;
            order[j]=order[j-1];j--;
        }
        order[j]=i;
    }
    *count=n;
    return n?order[pos%n]:-1;
}
static RLCall *rl_event(RadioLab *r,int offset){
    return &r->calls[(r->head+RL_CALLS-1-offset)%RL_CALLS];
}
static int rl_speech(const Sense *s){
    /* Calling and voice can both outlive DMR sync. */
    return s->dmr ? s->sync && (s->open || s->voice>=2) : s->open;
}
static void rl_duration(RLCall *call,uint32_t ms){
    /* With regular RX samples a decreasing elapsed time means overflow. */
    uint32_t elapsed=ms-call->start;
    call->span=elapsed<call->span?UINT32_MAX:elapsed;
}
static void rl_sample(RadioLab *r,uint32_t ms,uint32_t hz,uint16_t ch,
                      const Sense *s,uint32_t sub,int ts,const Heard *h,int periodic){
    rl_clock(r,ms);
    if(!hz || !s->ready || s->rssi<=0 || s->rssi==127){
        r->valid=r->active=0;return;
    }
    int speech=rl_speech(s);
    r->busy=speech || (s->dmr && s->sync);
    /* Extra edge/peak reports must not weight the occupancy sample. */
    if(periodic){rl_observe(r,hz,r->busy);r->last=ms;}
    if(!speech && r->active && r->live.mode==(s->dmr?3:1) &&
       r->live.channel==ch && r->live.hz==hz){
        rl_duration(rl_event(r,0),ms);
#ifdef APP_DISCOVERY
        discover(rl_event(r,0),rf_wide);
#endif
    }
    RLCall a={.hz=hz,.channel=ch,.mode=s->dmr?3:1,.peak=(uint8_t)s->rssi,.start=ms,
              /* The minute boundary can still precede counter rollover. */
              .wraps=r->epoch_wraps+(ms<r->epoch)};
    if(speech && !s->dmr)a.sub=sub;
    if(speech && s->dmr && s->sync && ts>=1 && ts<=2 && h && (h->known&7)==3){
        a.slot=ts;a.cc=h->cc;a.from=h->from;a.to=h->to;a.kind=h->kind;
    }
    r->live=a;r->valid=1;
    if(!speech){r->active=0;return;}
#ifdef RL_LAST
    /* Keep an anonymous slot transition out of a later LC's event.
       The observed slot alone is never shown as decoded identity. */
    if(s->dmr && r->observed_ts!=ts)r->active=0;
    r->observed_ts=ts;
#endif
    RLCall *old=rl_event(r,0);
    if(!r->active || old->hz!=hz || old->channel!=ch || old->mode!=a.mode ||
       (old->slot && a.slot && (old->slot!=a.slot || old->from!=a.from ||
        old->to!=a.to || old->kind!=a.kind || old->cc!=a.cc))){
        if(r->offset && r->offset<RL_CALLS-1)r->offset++;
        if(!++r->serial)r->serial++;
        a.event=r->serial;
        r->calls[r->head]=a;r->head=(r->head+1)%RL_CALLS;
        if(r->count<RL_CALLS)r->count++;
    }else{
        rl_duration(old,ms);
        if(a.peak<old->peak)old->peak=a.peak;
        if(a.sub)old->sub=a.sub;
        if(a.slot){old->slot=a.slot;old->cc=a.cc;old->from=a.from;old->to=a.to;old->kind=a.kind;}
    }
    r->active=1;
#ifdef APP_DISCOVERY
    discover(rl_event(r,0),rf_wide);
#endif
}
#endif
