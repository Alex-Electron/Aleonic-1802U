/* Writes a prepared list of changes into the flash chip before the old firmware starts, checks every step, then lets it start as usual, or waits for the cable.
   It is loaded into RAM in place of the module (same header, same stub), nothing of it stays. The list is made by tools/jobs.py, the talking is done by tools/install.py.
   Of the old firmware's routines only those that send one command and that fill one page are used: its range eraser 82020910 runs on over the whole chip,
   calibration included, when a range does not end where it expects, and its sector eraser 820203e0 erases twice as long as write protection is on (both emulated on 22.12.2026). */
#include "../boot/map.h"
#include "../boot/slot.h"
typedef unsigned u32; typedef unsigned char u8;
#define W(a) (*(volatile u32*)(a))
#define B(a) (*(volatile u8*)(a))
#define FLASH 0xa8000000u                              /* the chip, read past the cache */
#define PROGRAM(a,p,n) ((u32(*)(u32,const void*,u32))0x820204d9u)(a,p,n)      /* inside one page of 256 bytes */
#define EMPTY()        ((void(*)(void))0x82020001u)()  /* the controller has sent everything */
#define CLEAR()        ((void(*)(void))0x82020015u)()  /* its two buffers */
#define FILL(p,n)      ((void(*)(const void*,u32,u32,u32))0x82020045u)(p,n,0,1)
#define SEND(c,a)      ((void(*)(u32,u32,u32,u32))0x82020091u)(c,a,0,0)
#define STATUS()       ((u32(*)(u32))0x8202013du)(0)
#define CHIP(i)        W(0x82051274u+4*(i))
enum { SAY=0xf1a50000u,DONE=0x10,ALREADY=0x11,READY=0x12,BAD=0xe000 };      /* events: progress 1..9, a result, or BAD|reason<<8|step; a value follows 5, 6, 7 and 8 */
typedef struct { u32 at,old,now; } Sector;             /* checksum before, checksum after; both the same: must be exactly this, and is only looked at */
typedef struct { u32 at,n,from; } Step;                /* n = 0: erase the sector; else n bytes from the job's place `from` on */
enum { MODULE=1,PAIR=2,UNPAIR=3,RESTORE=4,START=5,BODY=6,BODY2=7 };     /* write a slot; the pair (no erase); zeros over the pair (no erase); the old sector as it was; the start part, with a blank pair */
typedef struct { u32 magic,kind,slot,mode,sectors,steps,from,end,night; Sector sector[40]; Step step[]; } Job;      /* from, end, night: sum of the old firmware's program area */
#define JOB ((const Job*)(MODULE_AT+0x1400))
#define AGAIN (JOB->mode&1)                             /* repeats a job that was interrupted */
#define STAY  (JOB->mode&2)                             /* afterwards nothing starts: the computer resets the chip over the cable for the next step */
#define WATCHDOG W(0xa1a02008u)                        /* bit 3: it runs, writing bit 16 starts its time anew. It is off after a reset, the start part leaves it off when a computer has asked for the monitor (resident.c), and nothing else limits the time here: the 27 s of the ROM monitor are a loop in the ROM (81e00500) that is not running any more */
/* the start is switched over: the version in use is not touched any more, whatever the list says */
static int ours(void){ return W(FLASH+0x3fff8)==RESIDENT_AT && W(FLASH+0x3fffc)==~RESIDENT_AT; }
static int seen(const Sector *s){ return s->old==s->now; }
static void job(void);
extern char image_size[],bss_end[];
__attribute__((section(".header"),used)) const void *const header[5]={(void*)MODULE_MAGIC,0,image_size,bss_end,(void*)job};
static void more_time(void){ if(WATCHDOG&8)WATCHDOG=0x10000; }
static void event(u32 v){ for(u32 n=0;n<200000 && !(W(0xa1a3f008u)&1);n++); W(0xa1a3f008u)=v; }
static u32 __attribute__((noinline)) crc(u32 c,u32 a,u32 n){                       /* of n bytes in the chip; c: 0, or the last result to go on with */
    c=~c; for(u32 e=a+n;a<e;a+=4){ c^=W(FLASH+a); for(u32 i=0;i<32;i++)c=(c>>1)^(0xedb88320u&-(c&1)); }
    return ~c;
}
/* the number of a version, judged as the start part does it (resident.c): 0 when a single bit of head or module is wrong */
static u32 seq(u32 slot){
    const volatile Head *h=(const volatile Head*)UNCACHED(slot); u32 a=slot-0x88000000u,n=h->size;
    if(h->magic!=SLOT_MAGIC || h->good!=SLOT_GOOD || h->seq!=~h->seq_inv || n<20 || n>SLOT_SIZE-SLOT_IMAGE || n&3)return 0;
    more_time(); return crc(crc(0,a,36),a+SLOT_IMAGE,n)==h->crc?h->seq:0;
}
/* where the only sectors begin that this program can change; 0: nowhere, because the version in this place is the one that a power-on starts */
#define BODY_LOW 0x2b2000u                             /* the big part of the own firmware: behind Night, below the log of the state */
#define BODY_ROOM 0x3e000u
#define BODY2_LOW 0x340000u                            /* second chunk in empty flash below 0x380000 guard */
#define BODY2_ROOM 0x17000u
static u32 room(u32 kind,u32 s){
    u32 n;
    if(kind>=BODY)return kind==BODY?BODY_LOW:BODY2_LOW;
    if(kind!=MODULE)return 0x3f000u;
    if(s!=SLOT_A && s!=SLOT_B)return 0;
    if(s==SLOT_B && seq(SLOT_A))return s-0x88000000u;    /* the own firmware's loader may be replaced while it is the one in use: its head goes first, and from then on 0.36A in slot A is what a power-on starts */
    return ours() && (n=seq(s))!=0 && n>=seq(SLOT_A+SLOT_B-s)?0:s-0x88000000u;
}
static int listed(u32 s){ for(u32 i=0;i<JOB->sectors;i++)if(JOB->sector[i].at==s)return !seen(JOB->sector+i); return 0; }
static u32 sum(u32 c,u32 a,u32 e){ for(;a<e;a+=4)c=(c<<1|c>>31)+W(FLASH+a); return c; }      /* as the start part does it. 32 words of zeros and 32 of ones are the same to it, so for the rest of the chip another one: */
static u32 mix(u32 c,u32 a){ for(u32 e=a+4096;a<e;a+=4){ c=(c^W(FLASH+a))*0x9e3779b1u; c^=c>>16; } more_time(); return c; }
/* of the whole chip without the sectors of the job: nothing else may change */
static u32 __attribute__((noinline)) rest(void){ u32 c=0; for(u32 s=0;s<0x400000u;s+=4096)if(!listed(s))c=mix(c,s); return c; }
/* of the old firmware's program: exactly the one this job was made for */
static u32 __attribute__((noinline)) area(void){ u32 c=0; for(u32 s=JOB->from;s<JOB->end;s+=4096)c=mix(c,s); return c; }
static void begin(void){ EMPTY(); CLEAR(); EMPTY(); SEND(0xff,0); EMPTY(); CLEAR(); }      /* out of the fast reading mode */
static u32 finish(u32 n){ u32 s; do s=STATUS(); while((s&1) && --n); SEND(0xa3,0); return s&0xff; }      /* wait, then back into it */
static void erase(u32 a){ begin(); SEND(6,a); CLEAR(); SEND(0x20,a); finish(2000000); }      /* 4 KB, as 820203e0 does it, but once; typical 0.1 s */
static u32 reg(u32 c){ W(0xa1a25018u)=1; EMPTY(); ((void(*)(u32,u32,u32,u32))0x82020091u)(c,0,0,1); EMPTY(); while(W(0xa1a2500cu)&8); return W(0xa1a25010u)&255; }      /* as 8202013c does it for command 05 */
/* 50h: only until power-off; the bits stored in the chip stay as they are. With guard = 14h the upper megabyte, with 10h the upper 512 KB refuses every erase and write */
static u32 protect(u32 bits,u32 upper){
    u8 v[2]={(u8)bits,(u8)(2|upper)};                  /* 2: four data lines, as the old firmware sets it at every start; 40: the complement of the area */
    begin(); SEND(0x50,0); FILL(v,2); SEND(1,0); u32 s=finish(100000); begin(); s|=reg(0x35)<<8; finish(9); return s;
}
static int blank(u32 a,u32 n){ for(;n && B(FLASH+a)==255;n--,a++); return !n; }
static int same(u32 a,const u8 *p,u32 n){ for(;n && B(FLASH+a)==*p;n--,a++,p++); return !n; }
static int fits(u32 a,const u8 *p,u32 n){ for(;n && (B(FLASH+a)&*p)==*p;n--,a++,p++); return !n; }      /* bits can only be cleared */
/* The pair is made worthless before anything else happens to its sector, whatever it holds. The boot code follows every two words that complement each other, 00000000 and ffffffff too;
   and a page program, or an erase in its first part, which clears all bits, may be through with one word and not yet with the other when the power fails. So one bit first, the same in both words:
   once it is clear in both they cannot complement each other any more, whatever happens to the rest */
static int unpair(void){
    for(u32 k=0;k<3;k++){
        u32 v[2]={W(FLASH+0x3fff8u)&~1u,W(FLASH+0x3fffcu)&~1u}; PROGRAM(0x3fff8u,v,8); if((W(FLASH+0x3fff8u)|W(FLASH+0x3fffcu))&1)continue;
        v[0]=v[1]=0; PROGRAM(0x3fff8u,v,8); if(!(W(FLASH+0x3fff8u)|W(FLASH+0x3fffcu)))return 1;
    }
    return 0;
}
static int step(const Step *t,u32 lo,u32 size){            /* the list lies in RAM: what is checked here is what is used in every try */
    const u8 *p=(const u8*)JOB+t->from; u32 a=t->at,n=t->n;
    if(!lo || a<lo || a>=lo+size || n>lo+size-a)return 0;
    for(u32 k=0;k<3;k++){
        if(!n){ if(a&4095)return 0; if(!k && !AGAIN && blank(a,4096))return 1; erase(a); if(blank(a,4096))return 1; }      /* after an interruption a sector may read empty and yet be erased by halves only: once more then */
        else{ if((a&255)+n>256)return 0; if((k || !AGAIN) && same(a,p,n))return 1; if(!fits(a,p,n))return 0; PROGRAM(a,p,n); if(same(a,p,n))return 1; }
    }
    return 0;
}
static u32 work(void){
    u32 bad=0,k,was,fresh=0,odd=0,lo,kind=JOB->kind,slot=JOB->slot,size=kind==MODULE?SLOT_SIZE:kind<BODY?4096u:kind==BODY?BODY_ROOM:BODY2_ROOM;      /* read once: the list lies in RAM */
    u32 pair=kind!=MODULE && kind<BODY,guard=pair?0x422cu:0x210u;   /* pair: everything from 0x40000 on refuses; module/body: the upper 512 KB with settings and calibration */
    if(JOB->magic!=0x33424f4au || !JOB->sectors || JOB->sectors>40 || JOB->steps>600 || kind<MODULE || kind>BODY2 || (JOB->from|JOB->end)&4095 || JOB->end>0x400000u)return 0x100;
    if((CHIP(0)&255)!=0xc8 || (CHIP(1)&255)!=0x60 || (CHIP(2)&255)!=0x16)return 0x200;
    begin(); k=reg(5); k|=reg(0x35)<<8; finish(9); event(SAY|8); event(k);
    if((k&0x7f) || k>>8!=2)return 0xb00;               /* as the first stage has just set it: nothing protected, nothing running, four data lines */
    if(JOB->from<JOB->end){ k=area(); event(SAY|4); event(k); if(k!=JOB->night)return 0xd00; }
    else if(kind!=UNPAIR && kind!=RESTORE)return 0xd01;             /* only the ways back to the old firmware go without this check */
    for(k=0;k<JOB->sectors;k++){
        const Sector *s=JOB->sector+k; u32 c;
        if(s->at&4095)return 0x300|k;
        more_time(); c=crc(0,s->at,4096); if(c==s->now)fresh++; else if(seen(s))return 0x300|k; else if(c!=s->old)odd++;
        if(!seen(s) && (c!=s->now || pair)){ event(SAY|5); event(c); }
    }
    lo=room(kind,slot);
    if(fresh<JOB->sectors)for(k=0;k<JOB->sectors;k++)if(!seen(JOB->sector+k) && (!lo || JOB->sector[k].at<lo || JOB->sector[k].at>=lo+size))return 0x300|k;
    for(k=0;k<JOB->steps;k++)if(!listed(JOB->step[k].at&~4095u))return 0x500|k;
    if((kind==PAIR || kind==START) && (JOB->sectors<3 || !seq(slot) || !seen(JOB->sector+1) || JOB->sector[1].at!=slot-0x88000000u || !seen(JOB->sector+2)))return 0xc00;      /* never without a complete module behind it */
    if(kind==PAIR && sum(1,0x3f000u,0x3f000u+RESIDENT_SUM)!=W(FLASH+0x3f000u+RESIDENT_SUM))return 0xc01;      /* nor without a sound start part */
    was=rest(); event(SAY|6); event(was);
    if(!JOB->steps){ k=rest(); event(SAY|7); event(k); return fresh==JOB->sectors?ALREADY:!odd?READY:0x400; }      /* a rehearsal: looks only */
    if(fresh==JOB->sectors && !(AGAIN && lo))return ALREADY;      /* after a power failure a bit may read right today and wrong tomorrow: AGAIN writes everything anew, except in a version that is in use */
    if(odd && !AGAIN)return 0x400;
    if((protect(guard&255,guard>>8&0x40)&0x7f7c)!=guard)bad=0x600;
    else{
        event(SAY|2); more_time();
        if(kind>PAIR && kind<BODY && !unpair())bad=0x7ff;      /* zeros over the pair, before every erase of its sector */
        for(k=0;!bad && k<JOB->steps;k++)if(!step(JOB->step+k,lo,size))bad=0x700|k;
        event(SAY|3);
    }
    if((protect(0,0)&0x7f7c)!=0x200 && !bad)bad=0x800;            /* the old firmware writes its settings up there */
    for(k=0;!bad && k<JOB->sectors;k++)if(crc(0,JOB->sector[k].at,4096)!=JOB->sector[k].now)bad=0x900|k;
    k=rest(); event(SAY|7); event(k); if(k!=was)bad=0xa00;
    return bad?bad:DONE;
}
/* Called by the stub where the module would put the flash shadow in place: the old firmware's first stage has set up chip and controller, nothing of
   its second stage runs yet. Whatever has happened, the old firmware starts then, in its own second stage as after every power-on: none of its code has been touched. */
static void job(void){
    u32 sr,lock=W(0xa1a01014u),r; __asm__ volatile("mfc0 %0,$12; nop; nop":"=r"(sr)); __asm__ volatile("mtc0 %0,$12; nop; nop; nop; nop"::"r"(sr&~1u));      /* no interrupt may fetch code from the busy chip: off in the processor and, by reading that register, in the interrupt unit */
    more_time(); event(SAY|1); r=work(); event(SAY|(r<0x100?r:BAD|r)); more_time();
    if(STAY)for(;;)more_time();
    ((void(*)(void))0x88075570u)();                    /* instruction cache: the place of the stub is used by the old firmware's own overlay later */
    __asm__ volatile("mtc0 %0,$12; nop; nop; nop; nop"::"r"(sr)); W(0xa1a01014u)=lock;
    ((void(*)(u32))0x88040a00u)(0);
    for(;;);
}
