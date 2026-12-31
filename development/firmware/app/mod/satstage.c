#include "satstage.h"
/* One serialized producer. 0..255 data, 256 EOF, 257 idle, 258 abort, 259 begin.
   Stop on rejection and drain the remainder outside this parser.
   No implicit restart or concurrent streams. */
static u8 staging[APP_SAT_CAPACITY];
static struct {
    u32 pos,last,crc,used;
    union { u32 word[5]; u8 bytes[20]; } h;
} r;
static __attribute__((noinline)) void discard(void){
    while(r.used) staging[--r.used]=0;
    r.pos=0;
}
static __attribute__((noinline)) void update(u32 crc){
    for(int j=0;j<8;j++)crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
    r.crc=crc;
}
int stream44(u32 c){
    u32 t=millis(),i=r.pos;
    if(!i){
        if(c!=259)return 0;
        r.last=t;
        r.crc=~0u;
        r.pos=1;
        return 1;
    }
    int ok=0;
    if(t-r.last>=5000) goto done;
    if(c==257)return 0;
    if(c>=256){
        ok=c==256 && i==24 && r.crc==0xdebb20e3u &&
           app_sat_plan(staging,r.h.word[2]);
        goto done;
    }
    update(r.crc^c);
    r.last=t;
    /* 1..12 header, 13..18 block tag, 19 data, 20..23 trailer, 24 ready */
    if(i<19){
        r.h.bytes[i-1]=c;
        if(i==12 && ((r.h.word[0]!=0x31524453u) | (!r.h.word[1]) |
                     (r.h.word[2]-8u>sizeof staging-8u)))goto done;
        if(i==18 && (r.h.word[3]!=r.h.word[1] || (r.h.word[4]&65535)!=r.used))goto done;
    }else if(i==19){
        staging[r.used++]=c;
        if(r.used!=r.h.word[2])i=(r.used&127)?18:12;
    }else if(i>=24)goto done;
    r.pos=i+1;
    return 1;
done:
    discard();
    return ok;
}

/* Host writes one complete SDR1 frame into uncached RAM, then publishes
   its byte count. No pointers from the cable. Process at most one block
   per turn. The active plan changes only on a validated EOF. */
typedef struct { u32 request,result; union { u8 wire[8592]; u32 clock[4]; }; } SatInbox;
SatInbox sat_inbox;
extern int sat_clock(u32,u32);
extern void sat_expire(void);
void sat_poll(void){
    static u32 pos,n;
    volatile SatInbox *box=(volatile SatInbox*)((u32)&sat_inbox|0x20000000u);
    u32 count=box->request;
    if(!count && !n){sat_expire();stream44(257);return;}
    /* UTC1 published last, after UTC seconds, milliseconds and inverses. */
    if(!n && count==0x31435455u){
        volatile u32 *q=box->clock;
        u32 sec=q[0],ms=q[1];
        box->result=(q[2]==~sec && q[3]==~ms && sat_clock(sec,ms))?3:2;
        box->request=0;return;
    }
    if(!n){
        box->result=0;
        if(count>sizeof box->wire || !stream44(259))goto reject;
        n=count;
    }
    if(count!=n)goto reject;
    for(u32 j=0;j<128 && pos<n;j++)if(!stream44(box->wire[pos++]))goto reject;
    if(pos<n)return;
    if(!stream44(256))goto reject;
    box->result=1;goto done;
reject:
    stream44(258);box->result=2;
done:
    pos=n=0;box->request=0;
}
