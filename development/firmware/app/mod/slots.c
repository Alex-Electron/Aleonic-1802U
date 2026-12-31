#include "slots.h"
enum { HEADER=1,END=2,CONTROL=3,DATA6=6,DATA8=8,IDLE=9 };      /* burst types; 0: encryption header, 4, 5: more blocks of a control message */
enum { KEEP=40,OFFER=12,LOST=24,SPEAKS=14 };                    /* reports of 30 ms: 1.2 s, 120 ms, 720 ms, 420 ms */
void slots_clear(Slots *s){
    s->slot=s->end=s->offer=s->offered=s->keep=s->last=s->quiet_cc=s->quiet[0]=s->quiet[1]=s->said[0]=s->said[1]=0;
    for(int i=0;i<2;i++)s->heard[i].known=0;
}
#define NUMBERS(h) (((h)->known&6)==2)                  /* they belong to the call that is running, or to the last one while nobody speaks */
int slots_voice(const Slots *s,int slot){ const Heard *h=&s->heard[slot==2]; return h->known && s->n-h->at<SPEAKS; }
/* what is known of the caller in slot i does not concern this channel; 0 also while its numbers are unknown */
static int foreign(const Slots *s,int i){ const Heard *h=&s->heard[i]; return !s->all && NUMBERS(h) && (h->cc!=s->cc || !s->mine || !s->mine(h->kind,h->to)); }
int slots_speech(const Slots *s){
    int r=0;
    for(int i=0;i<2;i++)if((!s->listen || s->listen==i+1) && slots_voice(s,i+1) && !foreign(s,i)){
        int v=s->said[i]>=4 && (s->all || NUMBERS(&s->heard[i]))?2:1; if(v>r)r=v;
    }
    return r;
}
int slots_empty(const Slots *s){
    for(int i=0;i<2;i++)if((!s->listen || s->listen==i+1) && s->quiet[i]<2 && !(slots_voice(s,i+1) && foreign(s,i)))return 0;
    return 1;
}
int slots_alias(const Heard *h,char *out){               /* one string of bits: 2 format (7, 8, 8, 16 bits a letter), 5 length, then the letters; with 7 bits they begin one bit earlier */
    const uint8_t *p=h->part[0]; unsigned f=p[0]>>6,w=f==3?16:f?8:7,n=p[0]>>1&31,at=f?8:7; int k=0;
    if(h->got&1)for(;n-- && k<16;at+=w){
        unsigned e=at+w,c=0; if(e>224 || !(h->got>>(e-1)/56&1))break;
        for(unsigned i=at;i<e;i++)c=c<<1|(p[i>>3]>>(7-(i&7))&1);
        if(!c)break;
        if(c<0x80 || c>=0xc0)out[k++]=(char)(c>=32 && c<127?c:'?');
    }
    while(k && out[k-1]==' ')k--;
    out[k]=0; return k;
}
static uint32_t id(const uint8_t *p){ return (uint32_t)p[0]<<16|(uint32_t)p[1]<<8|p[2]; }
static void own_colour(uint8_t *r,int voice,unsigned cc){ if(voice)r[9]=(uint8_t)((r[9]&~0x78)|cc<<3); else r[8]=(uint8_t)(cc<<4|(r[8]&15)); }
static void show(uint8_t *r,unsigned slot){ r[0]=(uint8_t)((r[0]&~4)|(slot-1)<<2); }
void slots_report(Slots *s,uint8_t *r,unsigned in,unsigned own_slot,unsigned own_cc){
    unsigned at=(r[0]>>2&1)+1,voice=r[7]==1,type=voice?15:r[8]&15u,cc=voice?r[9]>>3&15u:r[8]>>4;
    unsigned good=voice?r[0xb]==0:r[9]==0,sync=in&IN_SYNC,C=own_slot==2?2:1; const uint8_t *l=r+(voice?0xc:0xb); Heard *h=&s->heard[at-1];
    /* Also age the unselected slot. Voice and slot selection refresh
       Heard.at without identifying a caller. Keep routing independent. */
    for(unsigned i=0;i<2;i++)
        if(s->heard[i].lc_age<SLOT_LC_LIMIT)s->heard[i].lc_age++;
    s->n++; s->cc=(uint8_t)own_cc; if(sync){ if(!voice)s->said[at-1]=0; else if(s->said[at-1]<255)s->said[at-1]++; }
    if(sync){                                          /* the same colour code in all of them: before the first voice frame with a sync, noise may look like an idle burst */
        if(!voice && good && (type==END || type==CONTROL || type==IDLE)){
            if(cc!=s->quiet_cc){ s->quiet_cc=(uint8_t)cc; s->quiet[0]=s->quiet[1]=0; }
            if(s->quiet[at-1]<255)s->quiet[at-1]++;
        }else s->quiet[at-1]=0;
    }
    /* first of all, whatever the rest thinks: a repeater's own slot rule lets the firmware pass over it, on a direct channel it becomes an idle burst */
    if(s->guard && !voice && (type==CONTROL || (type>=DATA6 && type<=DATA8))){
        s->dropped++; if(in&IN_REPEATER)show(r,3-C); else r[8]=(uint8_t)((r[8]&0xf0)|IDLE);
        if(!(in&IN_REPEATER))return;
    }
    if(!s->follow || !sync || in&IN_SENDING)return;
    unsigned lc=good && (voice?r[0xa]==1:type==HEADER);
    unsigned o=l[0]&0x3f;
    if(lc && o!=0 && o!=3 && !(l[1]==0x10 && (o==4 || o==16 || o==32 || o==35))){       /* a talker's name or position: must not open a call or change its numbers */
        lc=0;
        if(voice){ r[0xa]=0; if(o-4<4 && !l[1]){ for(int i=0;i<7;i++)h->part[o-4][i]=l[2+i]; h->got|=(uint8_t)(1<<(o-4)); } }
    }
    if(lc){
        h->lc_age=0;
        h->numbers_at++;
        uint32_t from=id(l+6); if(from!=h->from || !NUMBERS(h))h->got=h->crypt=0;
        if(!voice)h->crypt=0;
        if(!h->crypt)h->crypt=l[2]>>6&1;
        h->kind=o==3 || o==35?3:0; h->to=id(l+3); h->from=from; h->cc=(uint8_t)cc; h->known=(uint8_t)((h->known&1)|2);
    }
    if(!voice && good && type==END){ h->known|=4; h->at=s->n-SPEAKS; }      /* nobody speaks any more */
    /* Algorithm and number of the key come in a header of their own and in the last burst of every superframe. The old firmware makes loud noise of some numbers that it does not have; an algorithm that nobody uses keeps it silent */
    unsigned a=!voice && good && !type?0xb:voice && r[8]==5 && h->crypt&1?0xd:0;
    if(a && r[a]&7){ /* 0: the number of the key was not sent; "encrypted" is all that is known */ h->key=r[a==0xb?0xd:0xc]; h->alg=r[a]&7; h->crypt=s->have && s->have(h->alg,h->key)?2:3; if(h->crypt==3)r[a]=(uint8_t)((r[a]&~7)|3); }
    if(voice || (type==HEADER && good)){ h->at=s->n; if(voice)h->known|=1; }
    if(!(in&IN_REPEATER)){                             /* direct: there is no other slot */
        s->slot=(uint8_t)(in&IN_CALL?at:0); s->end=0;
        if(s->all && (voice || type<=END))own_colour(r,(int)voice,own_cc);
        return;
    }
    unsigned call=in&IN_CALL;
    if(s->slot && !call){ s->last=s->slot; s->keep=KEEP; s->slot=0; s->end=0; }
    if(s->keep)s->keep--;
    if(s->offer){ if(call){ s->slot=s->offer; s->offer=0; h=&s->heard[s->slot-1]; h->at=s->n; }else if(++s->offered>OFFER)s->offer=0; }
    if(call && !s->slot){ s->slot=(uint8_t)C; s->heard[C-1].at=s->n; }
    h=&s->heard[at-1];
    unsigned ours=lc && (s->all || (cc==own_cc && s->mine && s->mine(h->kind,h->to)));
    if(ours && !s->slot && !s->offer && in&IN_LOCK && (!s->listen || s->listen==at) && (!s->keep || at==s->last)){ s->offer=(uint8_t)at; s->offered=0; }
    unsigned q=s->slot?s->slot:s->offer,pass=q?at==q && (voice || type<=END):!voice && good && type==END;      /* without a call only the end of one: clears what a missed end has left */
    show(r,pass?C:3-C);
    if(pass && s->all)own_colour(r,(int)voice,own_cc);             /* the end of a foreign call counts only with the own colour code */
    if(s->slot && (s->n-s->heard[s->slot-1].at>LOST || (lc && !voice && !ours && at==s->slot)))s->end=1;       /* its end was missed; idle bursts would keep the call open for ever */
}
