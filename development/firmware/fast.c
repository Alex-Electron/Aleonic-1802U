/* fast.h over our own receiver. The way of 0.36A (mod/fast.c), without what it asked of Night: the reception stays on, only the synthesiser moves (rf_hop) */
#include "own.h"
#include "app/mod/fast.h"
#include "app/mod/radio.h"
#define ANA(r) MEM32(0xa1930000u+2*(r))
#define DIG(r) MEM32(0xa1931000u+2*(r))
#define S16(a) ((int)*(volatile int16_t*)(a))
#define POWER (DIG(0x8c)>>8&255)
u8 fast_latch; u16 fast_dead=36,fast_period=74;
static u32 cc,ce,amp; static int base,metal; static u8 running;
static int gain(u32 b4,u32 bc){
    static const u8 t[8]={140,90,64,44,30,20,10,0}; int a=b4>>9&127,g=bc>>9&127;
    return t[b4>>5&7]+(a<90?157-a:2*(127-a))+(metal?g<67?96+((67-g)*0x6666>>15):(127-g)*0x6666>>14:g<67?60+((67-g)*0x6666>>15):127-g);
}
static int early_part(u32 b6,u32 b8){
    int b=(int)(b6>>11&31),c=(int)(b8&31);
    return (b<16?133+3*(16-b):b<24?86+6*(24-b):b<28?47+10*(28-b):16*(31-b))+(c<4?153+23*(4-c):c<8?124+10*(7-c):c<16?48+6*(16-c):c<24?25+3*(23-c):2*(31-c))+60*((metal?2:3)-(int)(b6>>8&3));
}
void fast_scale(void){ u32 q=MEM32(0xa1a24000)&0xfff; metal=q==1||q==0x800; amp=MEM8(MB+0x6e); base=-1630-10*(amp?S16(MB+0x72):S16(MB+0x70))+(lna_low?300:0); }
int fast_begin(u32 hz,int wide){
    if(!radio_tune(hz,wide,0))return 0;
    sound_shut=1; side_free=0; running=1; fast_wait(TICKS,340); fast_scale();
    if(!fast_tune(hz)){ fast_end(); return 0; }
    return 1;
}
int fast_tune(u32 hz){ if(!rf_hop(hz))return 0; cc=ANA(0xcc)&0xffff; ce=ANA(0xce)&0xffff; return 1; }
int fast_level(void){
    u32 b4,bc,b6,b8,p,n=4;
    do{ b4=ANA(0xb4); bc=ANA(0xbc); b6=ANA(0xb6); b8=ANA(0xb8); p=POWER; }while((b4!=ANA(0xb4) || bc!=ANA(0xbc)) && --n);
    return 5*(int)p+gain(b4,bc)+early_part(b6,b8)+base;
}
void fast_next(u32 t0){
    u32 p=POWER,end=fast_period+2u; fast_wait(t0,fast_dead);
    if(POWER!=p){ p=POWER; end+=TICKS-t0; }
    if(end>fast_dead+30u)fast_wait(t0,end-28u);
    while(POWER==p && TICKS-t0<end);
}
int fast_full(void){ return (ANA(0xb4)&0xfee0)==0xfe60 && (ANA(0xbc)&0xff00)==(metal?0xff00u:0x9700u) && MEM8(MB+0x6e)==1; }
void fast_wait(u32 t0,u32 ticks){ while(TICKS-t0<ticks){ feed(); core_sound(); } }
int fast_ok(void){ return running && core_state==CORE_RX && !MEM32(MB+0x80) && (ANA(0xcc)&0xffff)==cc && (ANA(0xce)&0xffff)==ce && MEM8(MB+0x6e)==amp; }
void fast_end(void){ if(!running)return; running=0; side_free=1; }      /* the next tuning lets the sound in again */
