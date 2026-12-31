#ifndef ALEONIC_PREROLL16_H
#define ALEONIC_PREROLL16_H
#include <stdint.h>
/* One 120-sample block enters and at most one leaves per modem period.
 * Only the first acquisition on a new carrier may recover earlier PCM. */
enum { PRE_WORDS=60, PRE_CAP=28, PRE_NEW=0,PRE_LIVE,PRE_TAIL,PRE_DISCARD };
typedef struct {
    uint32_t samples[PRE_CAP][PRE_WORDS];
    unsigned state,head,count;
    int residual,lo,hi;
    unsigned have,last,bad;
} PreVoice;
static inline void pre_clear(PreVoice *q){
    q->head=q->count=0;q->state=PRE_NEW;
    q->residual=q->lo=q->hi=0;
    q->have=q->last=q->bad=0;
}
/* A stationary tone must admit one common start phase for all edges.
 * Only use earlier PCM if the exact nominal frequency explains the signs.
 * If not, the normal, more tolerant live gate remains in effect. */
static inline void pre_check(PreVoice *q,unsigned f,const uint8_t *bits){
    if(q->state!=PRE_NEW || q->bad)return;
    for(unsigned i=0;i<60;i++){
        unsigned x=bits[i]!=0;
        if(q->have)q->residual+=(int)f;
        if(q->have && x!=q->last){
            if(q->have==1){q->residual=0;q->have=2;}
            else q->residual-=20000;
            if(q->residual>q->hi)q->hi=q->residual;
            if(q->residual<q->lo)q->lo=q->residual;
            if(q->hi-q->lo>=(int)f){q->bad=1;return;}
        }
        if(!q->have)q->have=1;
        if(q->residual>=20000){q->bad=1;return;}
        q->last=x;
    }
}
static inline const volatile uint32_t *pre_pop(PreVoice *q){
    const uint32_t *block=q->samples[q->head];
    if(++q->head==PRE_CAP)q->head=0;
    --q->count;
    return block;
}
static inline const volatile uint32_t *pre_voice(PreVoice *q,const volatile uint32_t *p,
                                  unsigned kind,int carrier,int match,int allow_tail){
    if(!kind){pre_clear(q);return match?p:0;}
    if(!carrier){
        if(allow_tail && (q->state==PRE_LIVE || q->state==PRE_TAIL) && q->count){
            q->state=PRE_TAIL;
            return pre_pop(q);
        }
        pre_clear(q);return 0;
    }
    if(q->state==PRE_TAIL)pre_clear(q);
    if((q->state==PRE_LIVE && !match) ||
       (q->state==PRE_NEW && q->count>=(kind==1?12u:27u))){
        pre_clear(q);q->state=PRE_DISCARD;
    }
    /* No history when a code first appeared late or changed mid-carrier. */
    if(q->state==PRE_DISCARD){
        if(kind==1)return match?p:0;
        if(!match){q->count=0;return 0;}
    }
    unsigned pos=q->head+q->count;
    if(pos>=PRE_CAP)pos-=PRE_CAP;
    for(unsigned j=0;j<PRE_WORDS;j++)q->samples[pos][j]=p[j];
    q->count++;
    /* Late DCS lock has no pre-roll. Hold seven matched blocks so a
       225N/212N change can invalidate pending audio before playback. */
    if(q->state==PRE_DISCARD && q->count<=7)return 0;
    if(!match)return 0;
    if(q->state==PRE_NEW){
        unsigned guard=kind==1?(q->bad?PRE_CAP:4u):10u;
        while(guard-- && q->count>1)(void)pre_pop(q);
    }
    q->state=PRE_LIVE;
    return pre_pop(q);
}
/* Smart unfiltered FM only. Keep at most four clean 15 ms frames
   before BUSY, then drain the same FIFO at the original rate. */
static inline const volatile uint32_t *pre_fm(PreVoice *q,const volatile uint32_t *p,int carrier){
    if(!carrier){
        if(q->state==PRE_LIVE || q->state==PRE_TAIL){
            if(q->count){q->state=PRE_TAIL;return pre_pop(q);}
            pre_clear(q);
        }
        unsigned step=0;
        int last=(int16_t)p[0];
        for(unsigned j=0;j<PRE_WORDS;j++){
            uint32_t word=p[j];
            for(unsigned k=0;k<2;k++,word>>=16){
                int v=(int16_t)word,d=v-last;last=v;
                step+=(unsigned)(d<0?-d:d);
            }
        }
        if(step>=119u*6000u){pre_clear(q);return 0;}
        if(q->count>=4)(void)pre_pop(q);
    }else{
        if(q->state==PRE_TAIL)pre_clear(q);
        q->state=PRE_LIVE;
        if(!q->count)return p;
    }
    unsigned pos=(q->head+q->count)%PRE_CAP;
    for(unsigned j=0;j<PRE_WORDS;j++)q->samples[pos][j]=p[j];
    q->count++;
    return carrier?pre_pop(q):0;
}
#endif
