#ifndef ALEONIC_LINK_H
#define ALEONIC_LINK_H
#include <stdbool.h>
#include "subaudio.h"
/* One call per 15 ms sign block. epoch changes on retune or source change.
 * Only a fresh detection counts. UI labels can persist after RF disappears. */
typedef struct {
    SubBits detector;
    uint32_t epoch, previous;
    uint16_t selected;
    unsigned hold,elapsed,cycles;
    struct { int16_t hi,lo; } spans[2];
    uint8_t phase, clean, tail, short_runs;
    bool suspect;
    bool started;
    bool valid;
} Gate;
static bool matches(uint16_t code, unsigned id){
    unsigned v=code&0x3fff;
    if(!v || !id)return false;
    switch(code>>14){
    case 1:return id==v;
    case 2:return (id&0xffff)==(0x8000|v);
    case 3:return (id&0x8000) && id>>16==v;
    default:return false;
    }
}
static bool gate_block(Gate *g,uint32_t epoch,uint32_t seq,uint16_t code,
                       bool carrier,const uint8_t *signs){
    if(!carrier || !signs){*g=(Gate){0};return false;}
    if(!g->valid || g->epoch!=epoch || g->selected!=code || g->previous+1!=seq)
    {
        *g=(Gate){0};
        g->epoch=epoch; g->selected=code; g->valid=true;
    }
    g->previous=seq;
    SubBits *d=&g->detector;
    /* Two overlapping 16-block windows restart eight blocks apart.
       Timing excursions veto PARROT only. Keep RX and recording intact. */
    g->suspect=false;
    if(g->hold && !(g->phase&7)){
        unsigned w=(g->phase>>3)&1;
        g->spans[w].hi=g->spans[w].lo=0;
    }
    if(g->hold)g->phase++;
    for(unsigned i=0;i<60;i++){
        bool locked=g->hold && (code>>14)>=2;
        bool rise=d->run && signs[i] && !d->last;
        /* Once locked, the next run must match the oldest bits of the
         * preceding 23-bit word. Drop on a wrong level or edge timing. */
        /* An overlong run is already invalid at block end, even if
         * carrier drops before we ever see its trailing edge. */
        bool edge=d->last!=signs[i];
        /* Count consecutive half cycles of a DCS turn-off tone.
           A data bit takes ~30 samples, a turn-off half cycle ~15. */
        if(edge && g->clean && g->short_runs<8)
            g->short_runs=d->run-12u<=6u ? g->short_runs+1 : 0;
        if(locked && (edge || i==59)){
            unsigned count=((d->run+!edge)*21+312)/625;
            unsigned expected=0;
            while(expected<7 && ((d->bits>>expected)&1)==d->last)expected++;
            /* 4000 samples/s at 134.4 bit/s gives 625/21 samples/bit.
               Track cumulative edge error in 1/21 sample units. Allow
               337 (023N boundary test). An unfinished run can only
               establish a late edge, so commit sums only at transitions. */
            int e=(int)(d->run+!edge)*21-(int)expected*625;
            for(unsigned w=0;w<2;w++){
                int hi=g->spans[w].hi+e,lo=g->spans[w].lo+e;
                if(hi>=338 || (edge && lo<=-338))g->suspect=true;
                if(edge){
                    g->spans[w].hi=hi>0 && hi<338?hi:0;
                    g->spans[w].lo=lo<0 && lo>-338?lo:0;
                }
            }
            if(count>expected || count>6 || (edge && (!count || count<expected))){
                g->hold=0;
                d->match=d->digital=d->nbits=0;
            }
        }
        css_bits(d,signs[i]!=0);
        if(g->hold)g->hold--;
        if(d->digital && !d->age)
            g->hold=matches(code,d->digital)?900:0;
        /* Independent selected CTCSS check. Reject a bad cycle immediately.
         * Average over >=150 ms to separate neighbouring tones. */
        if((code>>14)==1 && (code&0x3fff)){
            unsigned f=code&0x3fff;
            if(g->started)g->elapsed++;
            if(rise){
                if(g->started){
                    ++g->cycles;
                    unsigned a=g->elapsed*f,b=40000*g->cycles;
                    unsigned error=a>b?a-b:b-a;
                    if(error>2*f+b/100 || g->elapsed>=600){
                        g->hold=error*10000<=68*b?720:0;
                        g->cycles=g->elapsed=0;
                    }
                }
                g->started=true;
            }
            if(g->elapsed>680){g->started=false;g->hold=g->cycles=g->elapsed=0;}
        }
        if(d->run>=200)g->hold=0;
        if(locked && !g->hold){
            g->phase=0;
            for(unsigned w=0;w<2;w++)g->spans[w].hi=g->spans[w].lo=0;
        }
    }
    return !code || g->hold;
}

/* Called once per selected DCS block. 1 is sticky, 2 means inhibit
   while verifying the end tone. Never reopen on a later data word. */
static unsigned reply_bad(Gate *g){
    if(g->detector.digital && !matches(g->selected,g->detector.digital))return 1;
    if(g->hold && !g->suspect){
        if(g->tail)return 1;
        if(g->clean<40)g->clean++;
        return 0;
    }
    if(!g->clean)return 0;
    if(g->clean<40 || ++g->tail>18)return 1;
    if(g->short_runs>=8)return 0;
    return g->tail<=3?2:1;
}

#endif
