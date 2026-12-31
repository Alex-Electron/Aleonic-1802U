#include "scan.h"
enum { MEASURE,TUNE,NEXT,TUNING,ABORT,LATER };               /* want: what the next step has to do */
enum { RESTARTED=1,WAS_OPEN=2,IS_OPEN=4,LEVEL=8,AGAIN=16,COUNTS=32,SYNCED=64 };     /* seen */
#define NONE (-200)

static int skipped(const Scan *s,unsigned i){ return s->skip && (s->skip[i>>3]>>(i&7)&1); }
/* to the next item to visit in direction d, which may be the same one; with nothing left the scan is off */
static int seek(Scan *s,int d){
    unsigned i=s->item;
    for(unsigned n=s->count;n;n--){
        if(d>0){ if(++i>=s->count)i=0; }
        else i=(i && i<=s->count?i:s->count)-1;
        if(!skipped(s,i)){ s->item=(uint16_t)i; s->retried=0; return 1; }
    }
    s->state=SCAN_OFF; return 0;
}
static int advance(Scan *s){
    unsigned old=s->item;
    if(!seek(s,s->dir))return DO_NOTHING;
    s->looks++;
    if(s->dir>0?s->item<=old:s->item>=old)s->passes++;
    s->want=TUNING; return DO_TUNE;
}
static int failed(Scan *s){ s->dbm=NONE; return ++s->fails>=5; }
void scan_start(Scan *s,uint16_t first,uint32_t now){
    (void)now;                                         /* all timing starts in scan_tuned */
    s->state=SCAN_OFF; s->passes=0; s->fails=0; s->dbm=s->floor=NONE; s->dir=1;
    if(!s->count)return;
    s->busy=0; s->heard=0;
    s->item=(uint16_t)((first && first<s->count?first:s->count)-1);
    if(seek(s,1)){ s->state=SCAN_WAIT; s->want=TUNE; }
}
void scan_tuned(Scan *s,uint32_t now,int ok){
    if(s->state!=SCAN_WAIT || s->want!=TUNING)return;
    if(ok<0){                                          /* the end of a call or an answer of the old channel is still being dealt with */
        if(!s->busy){ s->busy=1; s->late=now; }
        s->t0=now; s->want=now-s->late>=5000?(s->busy=0,failed(s)?ABORT:NEXT):LATER; return;
    }
    s->busy=0;
    if(ok){ s->t0=now; s->seen=0; s->heard=0; s->want=MEASURE; }
    else s->want=failed(s)?ABORT:NEXT;
}
static int hold(Scan *s,const Sense *in,uint32_t now){
    int leave=s->longest_ms && now-s->held_since>=s->longest_ms;
    /* we do not retune during a hold: not ready means that the receiver was stopped, and then nothing is heard */
    int q=!in->ready || (s->by_level && !in->dmr?in->rssi==0x7F || -in->rssi<s->threshold-3:!in->open);
    if(!in->dmr && in->css_kind && !in->css_match)q=1;
    if(in->dmr){                                       /* a receiver that has stopped would show the last call for ever */
        if(in->blocks!=s->blocks){ s->blocks=in->blocks; s->moved=now; }
        if(now-s->moved>=SCAN_STALE_MS)q=1;
    }
    if(q && !s->quiet)s->quiet_since=now;
    s->quiet=(uint8_t)q;
    if(q && now-s->quiet_since>=s->hang_ms)leave=1;
    if(!leave)return DO_NOTHING;
    s->state=SCAN_WAIT; s->want=NEXT; return DO_LEFT;
}
static int found(Scan *s,uint32_t now){
    s->fails=0;
    if(s->stop){ s->state=SCAN_HOLD; s->held_since=now; s->quiet=0; s->moved=now; }
    else s->want=NEXT;
    return DO_FOUND;
}
/* One DMR channel. Only a voice counts: a repeater keeps its carrier and its frames on air long after a call. All in received blocks of 2.5 ms, because
   the receiver starts at no fixed time after the switch. Reasons: Research/dmr-scan.md */
static int dmr(Scan *s,const Sense *in,uint32_t now){
    /* no carrier for 100 ms; a carrier without frames 660 ms: joining a running call takes up to 625; the same but no stronger than the other empty channels 400 ms: noise keeps the
       squelch of the radio core open nearly all the time (22.12.2026), and one frame with a sync comes at least every 360 ms; frames without a voice 625 ms; voice that is not a call yet 900 ms */
    enum { NOTHING=40,CARRIER=264,NOISE=160,VOICE=250,CALL=360,LOUD=-88 };     /* LOUD: noise is never so strong */
    if(!in->ready || in->blocks==s->blocks || !(s->seen&COUNTS)){
        if(in->ready && !(s->seen&COUNTS)){ s->seen|=COUNTS; s->b0=s->blocks=in->blocks; s->carried=0; s->moved=now; return DO_NOTHING; }
        if(now-(s->seen&COUNTS?s->moved:s->t0)<300)return DO_NOTHING;
        if(!s->retried){ s->retried=1; s->want=TUNING; return DO_TUNE; }      /* no blocks: the receiver does not run */
        if(failed(s)){ s->state=SCAN_OFF; return DO_ABORT; }
        return advance(s);
    }
    s->blocks=in->blocks; s->moved=now;
    uint32_t n=in->blocks-s->b0;
    if(in->rssi!=0x7F){ s->seen|=LEVEL; s->dbm=(int16_t)-in->rssi; }else if(!(s->seen&LEVEL))s->dbm=NONE;
    if(in->carrier){
        /* opened is otherwise only used on an analogue visit. */
        if(!s->carried)s->opened=n;
        s->carried=n;
    }
    if(in->sync){
        s->heard=1; if(!(s->seen&SYNCED)){ s->seen|=SYNCED; s->synced=n; }
        if(in->open)return found(s,now);
        if(n-s->synced<(in->voice?CALL:VOICE) && !in->empty)return DO_NOTHING;
    }else{
        /* One 360 ms sync interval plus 30 ms margin. Never cut the
           acquisition window after any digital evidence. */
        int early=s->mixed==2 && n>=48 && in->carrier && n-s->opened>=36;
        if(s->mixed && s->carried && (n>=156 || early) && !(s->seen&SYNCED) && !in->voice && !in->open){
            s->fails=0;return advance(s);
        }
        if((n-s->carried<NOTHING || !(s->seen&LEVEL)) && n<(s->floor!=NONE && s->seen&LEVEL && s->dbm<=s->floor+5?NOISE:CARRIER))return DO_NOTHING;
        if(!(s->seen&SYNCED) && s->seen&LEVEL && s->dbm<LOUD)s->floor=(int16_t)(s->floor==NONE || s->dbm<s->floor-8?s->dbm:s->dbm<=s->floor+8?(3*s->floor+s->dbm)/4:s->floor);
    }
    s->fails=0; return advance(s);
}
int scan_observable(const Scan *s,const Sense *in){
    if(s->state==SCAN_OFF || s->want!=MEASURE || !in->ready)return 0;
    if(in->dmr)return (s->seen&COUNTS) && in->blocks!=s->blocks;
    return (s->seen&RESTARTED) && in->rssi!=0x7f;
}
int scan_step(Scan *s,const Sense *in,uint32_t now){
    if(s->state==SCAN_OFF)return DO_NOTHING;
    if(s->item>=s->count){ s->state=SCAN_WAIT; s->want=NEXT; }      /* the caller has shortened the list */
    if(s->state==SCAN_HOLD)return hold(s,in,now);
    switch(s->want){
    case TUNE: s->want=TUNING; return DO_TUNE;
    case NEXT: return advance(s);
    case TUNING: return DO_NOTHING;
    case LATER: if(now-s->t0<50)return DO_NOTHING; s->want=TUNING; return DO_TUNE;
    case ABORT: s->state=SCAN_OFF; return DO_ABORT;
    }
    if(in->dmr)return dmr(s,in,now);
    s->fresh=0;
    if(in->ready){
        /* before the receiver restarted, level and squelch are still those of the last frequency */
        if(in->rssi==0x7F){
            /* restarted again after a level: the squelch begins anew, so the dwell does too. Once only, or a restless receiver would keep us here */
            if((s->seen&(LEVEL|AGAIN))==LEVEL){ s->seen=AGAIN; s->t0=now; }
            s->seen|=RESTARTED;
        }
        if(s->seen&RESTARTED){
            if(!in->open)s->seen&=(uint8_t)~IS_OPEN;
            else if(!(s->seen&IS_OPEN)){ s->seen|=WAS_OPEN|IS_OPEN; s->opened=now; }
            s->fresh=in->rssi!=0x7F;
            /* the first level comes 60 ms after the restart: count the dwell from there at the earliest, so that a late
               restart does not eat the time the squelch needs. A 0x7F left over from the last tune cannot mislead this */
            if(s->fresh && !(s->seen&LEVEL)){ s->seen|=LEVEL; if(now-s->t0>60)s->t0=now-60; }
        }
    }
    uint32_t t=now-s->t0;
    int hit;
    if(!s->fresh){
        if(t<200)return DO_NOTHING;
        /* One bounded grace period before retry: cutting live analogue
           audio here discards a short recording. Never qualify without RSSI.
           IS_OPEN is set only after RESTARTED; ready excludes stale state. */
        if(t<320 && !s->retried && in->ready && (s->seen&(IS_OPEN|AGAIN))==IS_OPEN &&
           !s->by_level && (!in->css_kind || in->css_match))return DO_NOTHING;
        if(!s->retried){ s->retried=1; s->want=TUNING; return DO_TUNE; }
        if(failed(s)){ s->state=SCAN_OFF; return DO_ABORT; }
        return advance(s);
    }
    if(in->css_kind){
        /* An RSSI override cannot qualify a code. Do not penalise empty
         * channels. Bound a chattering carrier from the original tune. */
        const unsigned dwell=in->css_kind==1?250:470;
        hit=in->css_match && in->carrier && in->open && (s->seen&IS_OPEN) &&
            t>=70 && now-s->opened>=10;
        if(!hit && (t<120 || (in->carrier && t<dwell+120)))return DO_NOTHING;
    }
    else if(s->by_level)hit=-in->rssi>=s->threshold;
    else if(t>=70 && (s->seen&IS_OPEN) && now-s->opened>=10)hit=1;
    else if(t>=(s->seen&WAS_OPEN?150u:120u))hit=(s->seen&IS_OPEN)!=0;
    else return DO_NOTHING;
    s->dbm=(int16_t)-in->rssi; s->fails=0;
    return hit?found(s,now):advance(s);
}
void scan_next(Scan *s,int dir){
    if(s->state==SCAN_OFF)return;
    s->dir=dir<0?-1:1; s->busy=0;
    if(seek(s,s->dir)){ s->state=SCAN_WAIT; s->want=TUNE; }
}
void scan_look(Scan *s,int hit,int dbm){
    if(s->state!=SCAN_WAIT)return;
    s->dbm=(int16_t)dbm; s->busy=s->retried=0; if(!hit)advance(s);
    s->want=TUNE;
}
void scan_stop(Scan *s){ s->state=SCAN_OFF; }
