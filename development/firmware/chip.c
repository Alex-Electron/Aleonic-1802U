#define RL_CABLE_SHADOW 1
/* The flash chip, written to for one thing only: two logs of app/mod/keep.c side by side: the last state 0x2F0000..0x2FBFFF and the journal of the editor 0x2FC000..0x2FFFFF. Commands as Night sends them (82020000..8202013c), own code. Everything runs out of the big memory, nothing here is fetched from the chip.
   Only when the program itself was started out of the chip: then Night's first stage has set up chip and controller. Loaded over the cable, the log lives in a copy that goes with the power.
   The chip refuses every write everywhere (1c) but for the moment of one page, and even then everything from 0x300000 on (14): slots, settings, channels, calibration */
#include "own.h"
#include "app/mod/night.h"
#include "app/mod/keep.h"
_Static_assert(KEEP_FIRST+KEEP_SECTORS*4096u==BOOK_FIRST && BOOK_FIRST+BOOK_SECTORS*4096u==0x300000u,"the two places lie side by side");
#define SPI(o) W(0xa1a25000u+(o))
#define REAL (!live[L_LOCK])                           /* clock_on() has not run */
#ifdef RL_CABLE_SHADOW
#include "cable_shadow.h"
static u8 copied,sure; u32 chip_said;
static void copy_in(void){
    if(!copied){
        for(u32 i=0;i<BOOK_SECTORS*1024;i++)book_copy[i]=W(0xa8000000u+BOOK_FIRST+4*i);
        copied=1;
    }
}
#else
static u32 copy[(BOOK_SECTORS+KEEP_SECTORS)*1024]; static u8 copied,sure; u32 chip_said;
static void copy_in(void){ if(!copied){ copied=1; for(u32 i=0;i<(BOOK_SECTORS+KEEP_SECTORS)*1024;i++)copy[i]=W(0xa8000000u+KEEP_FIRST+4*i); } }
#define shadow_word(a) copy[((a)-KEEP_FIRST)/4]
static void shadow_page(u32 a,const u32 *p,u32 words){ for(u32 i=0;i<words;i++)copy[(a-KEEP_FIRST)/4+i]&=p[i]; }
static void shadow_erase(u32 a){ for(u32 i=0;i<1024;i++)copy[(a-KEEP_FIRST)/4+i]=~0u; }
#endif
static int mine(u32 a,u32 n){ return a>=KEEP_FIRST && a+n<=BOOK_FIRST+BOOK_SECTORS*4096u; }
static void idle(void){ for(u32 n=100000;(SPI(0x0c)&1) && --n;); }
static void empty(void){ for(u32 n=100000;!(SPI(0x0c)&8) && --n;)(void)SPI(0x10); }
static void order(u32 c,u32 a){ idle(); SPI(0)=a<<8|c; }
static u32 ask(u32 c){ idle(); SPI(0x18)=1; idle(); SPI(4)=(SPI(4)&0xfffe00ffu)|0x100; idle(); SPI(0)=c==5 && (SPI(0x14)&0x10000)?c<<8|0x30000:c; idle(); for(u32 n=100000;(SPI(0x0c)&8) && --n;); idle(); return SPI(0x10)&255; }
/* bit 8 of the data word is another way of sending (third argument of Night's 82020044); 0.36A has written its log without it, for the status and for the page */
static void fill(const u8 *p,u32 n){ SPI(0x18)=2; for(u32 k=100000;!(SPI(0x0c)&2) && --k;); for(u32 i=0;i<n;i++){ for(u32 k=100000;(SPI(0x0c)&4) && --k;); SPI(8)=p[i]; } }
static void begin(void){ idle(); empty(); idle(); order(0xff,0); idle(); empty(); }      /* out of the fast reading */
static u32 finish(void){ u32 s,t=TICKS; do{ s=ask(5); feed(); }while((s&1) && TICKS-t<SECOND_); order(0xa3,0); return s; }
static u32 __attribute__((noinline)) lock(u32 bits){   /* 50h: until power-off only; nothing is stored in the chip */
    u8 v[2]={(u8)bits,2}; u32 s; begin(); order(0x50,0); fill(v,2); order(1,0); s=finish(); begin(); s|=ask(0x35)<<8; finish(); return chip_said=s&0x7f7f;
}
#define OPEN ((lock(0x14)&0x7f7c)==0x214)
u32 chip_word(u32 a){ if(REAL)return W(0xa8000000u+a); copy_in(); return mine(a,4)?shadow_word(a):0; }
void chip_page(u32 a,const u32 *p,u32 words){
    if(!mine(a,256) || (a&255) || words>64)return;
    if(!REAL){ copy_in(); shadow_page(a,p,words); return; }
    if(sure && OPEN){ begin(); fill((const u8*)p,words*4); order(6,0); order(0x32,a); finish(); } lock(0x1c);
}
void chip_erase(u32 a){                                /* at the start before chip_lock(); later chip_lock() must follow */
    if(!mine(a,4096) || (a&4095))return;
    if(!REAL){ copy_in(); shadow_erase(a); return; }
    if(OPEN){ begin(); order(6,0); empty(); order(0x20,a); finish(); }
}
void chip_lock(void){ if(REAL)sure=(lock(0x1c)&0x7f7c)==0x21c; }
