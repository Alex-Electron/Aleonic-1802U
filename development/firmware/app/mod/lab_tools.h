#ifndef ALEONIC_LAB_TOOLS_H
#define ALEONIC_LAB_TOOLS_H
#include "view.h"
enum { RL_LINKS=16 };
typedef struct {
    uint32_t hz,code,start,span;
    uint16_t channel;
    uint8_t lost,wraps;
} RLLink;
typedef struct {
    RLLink item[RL_LINKS];
    uint32_t last;
    uint8_t next,count,tracking,offset,wraps;
} RLHistory;
static const RLLink *rl_link(const RLHistory *h,int offset){
    return h->item+(h->next+RL_LINKS-1-offset)%RL_LINKS;
}
/* Only a known state contributes. Close on pause, even if the next
   contact has the same channel and direction. */
static void rl_track(RLHistory *h,uint32_t ms,int known,int lost,
                     uint16_t channel,uint32_t hz,uint32_t code){
    RLLink *a=h->item+(h->next+RL_LINKS-1)%RL_LINKS;
    if(h->tracking){
        uint32_t d=ms-h->last;
        a->span=d>UINT32_MAX-a->span?UINT32_MAX:a->span+d;
        if(!known || a->channel!=channel || a->hz!=hz || a->code!=code || a->lost!=lost)
            h->tracking=0;
    }
    if(ms<h->last)h->wraps++;
    h->last=ms;
    if(known && !h->tracking){
        if(h->offset && h->offset<RL_LINKS-1)h->offset++;
        h->item[h->next]=(RLLink){hz,code,ms,0,channel,lost,h->wraps};
        h->next=(h->next+1)%RL_LINKS;
        if(h->count<RL_LINKS)h->count++;
        h->tracking=1;
    }
}
static int rl_percent(const RLHistory *h,const RLLink *a){
    uint64_t in=0,total=0;
    for(int i=0;i<h->count;i++){
        const RLLink *b=h->item+i;
        if(b->channel!=a->channel || b->hz!=a->hz || b->code!=a->code)continue;
        total+=b->span;
        if(!b->lost)in+=b->span;
    }
    if(!total)return -1;
    /* Avoid a 64-bit division helper in the freestanding image. */
    int result=0;
    for(uint64_t left=in*100;left>=total;left-=total)result++;
    return result;
}
/* Pick the strongest column in each contiguous region over threshold. */
static int rl_peak(const View *v,int threshold,int rank){
    int best[3]={-1,-1,-1};
    for(int x=0;x<VIEW_COLS;){
        if(v->level[x]<threshold){x++;continue;}
        int c=x++;
        while(x<VIEW_COLS && v->level[x]>=threshold){
            if(v->level[x]>v->level[c])c=x;
            x++;
        }
        for(int i=0;i<3;i++)if(best[i]<0 || v->level[c]>v->level[best[i]]){
            for(int j=2;j>i;j--)best[j]=best[j-1];
            best[i]=c;break;
        }
    }
    return best[rank];
}
static int rl_beep(uint32_t *last,uint32_t ms,int db,int enabled,int blocked){
    if(!enabled || blocked || db < -125 || db>0)return 0;
    unsigned gap=db>=-50?150:150+(-50-db)*12;
    if(ms-*last<gap)return 0;
    *last=ms;return 1;
}
#endif
