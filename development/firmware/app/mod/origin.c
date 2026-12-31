#include "origin.h"
/* WINDOW blocks of 2.5 ms: joining a call takes up to 625 ms, so a carrier without frames for 660 ms belongs to the other kind, or is no DMR at all */
enum { WINDOW=264,NONE=-200,ABOVE=8,LOUD=-95,QUICK=4,LONG=6,SHORT=2,RARE=24 };
void origin_start(Origin *o,int direct){ int f=o->floor; *o=(Origin){0}; o->direct=o->first=(uint8_t)(direct!=0); o->floor=(int16_t)(f?f:NONE); }      /* the noise is much the same on the next frequency */
void origin_tuned(Origin *o){ o->runs=0; }
int origin_step(Origin *o,const Sense *s){
    if(!s->ready || !s->dmr)return 0;
    if(!o->runs){ o->runs=1; o->b0=o->last=s->blocks; o->on=o->all=0; o->synced=0; o->low=0; o->top=NONE; return 0; }
    if(s->blocks==o->last)return 0;
    o->last=s->blocks; o->all++; o->on=(uint16_t)(o->on+(s->carrier!=0)); o->synced|=s->sync;
    if(s->rssi!=0x7f && s->rssi>0){ int l=-s->rssi; if(l<o->low)o->low=(int16_t)l; if(l>o->top)o->top=(int16_t)l; }
    if(s->blocks-o->b0<WINDOW)return 0;
    int some=o->on*3>=o->all,strong=o->top>=LOUD || (o->floor!=NONE && o->top>=o->floor+ABOVE),synced=o->synced;      /* a station itself sends half of the time */
    if(o->low)o->floor=(int16_t)(o->floor==NONE || o->low<o->floor?o->low:o->floor+1);
    o->runs=0;
    if(synced){ o->first=o->direct; o->known=1; o->tries=o->bad=o->idle=0; return 0; }
    if(!some){                                                 /* nothing there: wait for the more likely one */
        o->bad=0; if(o->idle<SHORT)o->idle++; else o->tries=0;
        if(o->direct==o->first || o->idle<SHORT)return 0;
    }else{
        /* a clear signal: the other one at once, a few times. Noise that keeps the squelch open, something that is no DMR, or a frequency on which this kind has been heard: only a look now and then; RARE: it has been heard, and now there is only noise */
        o->idle=0; if(++o->bad<(strong && !o->known && o->tries<QUICK?1:o->direct!=o->first?SHORT:o->known && !strong?RARE:LONG))return 0;
        o->bad=0; if(o->tries<QUICK)o->tries++;
    }
    o->direct^=1; return 1;
}
