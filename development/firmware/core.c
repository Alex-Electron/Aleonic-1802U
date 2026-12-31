/* Development 0.18.7. The existing base supplies the BCPU program and
   filter data at runtime. OWN_TX enables the separate transmit paths. */
#include "own.h"
#include "core.h"
#include "bcpu_am_code.h"
#define MB(o)   W(0xa1b00000u+(o))
#define MB8(o)  (*(volatile u8 *)(0xa1b00000u+(o)))
#define MB16(o) (*(volatile u16*)(0xa1b00000u+(o)))
#define ROOM    0xa1e80000u
#define ROOM_END 0xa1ea0000u
#define KICK    W(0xa1a0b014u)
#define SYS(r,v) do{ W(0xa1a00000u)=0xa50001u; W(0xa1a00000u+(r))=(v); W(0xa1a00000u)=0xa50000u; }while(0)
#define AUDIO   0xa2200000u                             /* diagnostic ring only, 1024 pieces of 15 ms; what goes to the converter lies 1 MB above (sound.c) */
volatile u32 core_state; static u8 was_dmr; volatile u8 iq_cap;
static u32 acks,reasons;
static u32 tables[TAPS_WORDS+SQUELCH_WORDS]; static struct { u32 n,t; } filter[10];
#define cached(p) ((u32)(p)&~0x20000000u)        /* as Night hands them over */
void core_hold(void){ SYS(0x0c,0x40); core_state=CORE_NONE; }        /* reset of the second processor, as after power-on */
static void set(u32 v){ MB(0)=v&~0x04008001u; }        /* never: transmit, test tone, writing into the big memory */
static u32 sum(u32 a,u32 n){ u32 s=0; for(u32 i=0;i<n;i++,a+=4){ s=(s<<5|s>>27)^W(a); if(!(i&255))feed(); } return s; }
static void events(void){
    u32 r=MB(0x248),a=MB(0x240); if(!(r|a))return;
    MB(0x248)=0; MB(0x240)=0; MB(0x250)=0; W(0xa1a0b018u)=0xff; acks|=a; reasons|=r; live[L_ACKS]|=a; live[L_REASONS]|=r; live[L_EVENTS]++;
}
static int answer(u32 bit,u32 ticks){ u32 t=TICKS; for(;;){ events(); if(acks&bit)return 1; if(TICKS-t>ticks)return 0; feed(); } }
#ifdef OWN_TX
static int tx_right(u32,u32); static void tx_close(u32),tx_fill(void),text_shut(int),talk_piece(void);
#else
#define tx_right(a,b) 0
#endif
/* The transmitter must be shut whatever the second processor does. Only reads */
static void watch(void){
    u32 b0=W(0xa1930160u)&0xffff,b2=W(0xa1930164u)&0xffff,d=W(0xa19310b4u)&0xffff;
    if(core_state>=CORE_TX && tx_right(b0,GPIO_IN&TX_PINS))return;
    if((b0&0x10) || b2==0x7f27 || (d&0x1000) || (GPIO_IN&TX_PINS)){ core_hold(); GPIO_CLR=TX_PINS; W(0xa1930164u)=0x2007; W(0xa1930160u)=0x301; W(0xa19310b4u)=d&0xcfff; fault(0xc0077au); }
}
/* Program and mailbox, then the release (8808de30, 8808e118, 88076d28) */
/* Own13. Clock setup belongs to XCPU. BCPU later selects BB 0x17. */
#define QBIT W(0xa1a0f024u)
#define QCOUNT W(0xa1a0f008u)
volatile u32 clock_diag[8]; /* cfg, period, first, last, status, fault count, pending, state */
static FAR int clock_running(void){
    u32 cfg=QBIT, period=W(0xa1a0f004u), first=QCOUNT, last=first, t=TICKS;
    for(u32 n=0;n<2048 && last==first && TICKS-t<16;n++)last=QCOUNT;
    clock_diag[0]=cfg; clock_diag[1]=period; clock_diag[2]=first; clock_diag[3]=last;
    clock_diag[4]=!(cfg&0x80000000u)?1:!period?2:first==last?3:0;
    return !clock_diag[4];
}
int core_start(void){
    if(rf_state!=RF_TABLES || core_state)return 0;
    if((W(0xa1a0004cu)&15)<11){ fault(0xc0104cu); return 0; }        /* below 208 MHz pieces of sound get lost */
    core_hold();
    for(u32 i=0;i<0x568;i+=4)MB(i)=0;
    for(u32 i=0;i<0x568;i+=4)if(MB(i)){ fault(0xc00000u|i); return 0; }
    if(sum(CORE_FLASH,CORE_WORDS)!=CORE_SUM){ fault(0xc00f1au); return 0; }
    for(u32 i=0;i<CORE_WORDS;i++){ W(ROOM+4*i)=W(CORE_FLASH+4*i); if(!(i&255))feed(); }
    for(u32 a=ROOM+4*CORE_WORDS;a<ROOM_END;a+=4){ W(a)=0; if(!(a&1023))feed(); }
    if(sum(ROOM,CORE_WORDS)!=CORE_SUM){ fault(0xc00aa1u); return 0; }
    if(W(0xa1e82ab4u)!=0x00008fb8u){ fault(0xc0a001u); return 0; }
    W(0xa1e82ab4u)=0x000087b8u;
    for(u32 i=0;i<sizeof bcpu_am_code/4;i++)W(BCPU_AM_AT+4*i)=bcpu_am_code[i];
    for(u32 i=0;i<6;i++)W(0xa1e85a7cu+4*i)=bcpu_am_hook[i];
    for(u32 i=0;i<20;i++)W(BCPU_AM_STATE+4*i)=0;
    for(u32 i=0;i<TAPS_WORDS+SQUELCH_WORDS;i++)tables[i]=i<TAPS_WORDS?W(TAPS_FLASH+4*i):W(SQUELCH_FLASH+4*(i-TAPS_WORDS));
    if(sum((u32)tables,TAPS_WORDS+SQUELCH_WORDS)!=TABLES_SUM){ fault(0xc00f1bu); return 0; }
    for(u32 i=0;i<10;i++){ filter[i].n=filter_at[i].n; filter[i].t=cached(tables)+filter_at[i].at; }
    MB(0xac)=0x10013; MB(0xb0)=0x1000c; MB(0xb4)=1; MB(0xb8)=0x30004;        /* 1 = no pin; the last one is the amplifier of the receiver, which we switch ourselves */
    MB8(0xa4)=2; MB16(0x86)=0x1388; MB(0xa8)=1; MB(0x14)=0x101; MB(0x08)=0x05e8c4c4; MB(0x0c)=0xf4000000; MB(0x10)=0x22000506; MB(0x230)=cached(tables+TAPS_WORDS); MB8(0x6d)=0;
    MB(0x70)=LEVEL_OFFSETS; MB16(0x23a)=0x7fff; MB16(0x23c)=0x7fff;        /* no correction between the two channels of the receiver */
    for(u32 i=0;i<10;i++)MB(0xd0+4*i)=cached(&filter[i]);
    set(0x3000); W(0xa1a000acu)=6; W(0xa1a0b018u)=0xff; acks=reasons=0;
    if((MB(0xac)|MB(0xb0))>>16!=1 || MB(0)!=0x3000 || MB(0x230)!=cached(tables+TAPS_WORDS)){ fault(0xc000acu); return 0; }
    W(0xa1a000ccu)=13;                                 /* the signal processor of the receiver at 312 MHz (88076f80); at 26 MHz it makes a fifth of the sound. The high core voltage is proven by processor_clock */
    SYS(0x5c,0x11); QBIT=0x80000000u;
    SYS(0x30,1); SYS(0x10,0x40); core_state=CORE_STARTED;
    u32 t=TICKS; while(MB(0x254)!=0x10000000u || (MB(0xc8)&0xffff)!=0x24cc){ feed(); if(TICKS-t>8192){ live[L_READY]=MB(4); core_hold(); fault(0xc00254u); return 0; } }
    live[L_READY]=TICKS-t; ms(20); events(); clock_running();
    MB(0x254)=0; MB(0x258)=1; MB(0x100)=0x40002; MB(0x104)=0x30001; MB(0x108)=0x30001; MB(0x10c)=0x30001; MB(0xf8)=1; set(0x3800);      /* 880dda18, 880dd898 */
    core_state=CORE_READY; afc_on=1; was_dmr=0; return 1;
}
static void tune(u32 hz){                              /* 8807f248: transmit, receive below and above the frequency. The core needs all three, the first is never used */
    static const int away[]={0,-5000,5000}; u32 row=0,word,count;
    for(u32 i=0;i<3;i++){ rf_words(hz,away[i],&row,&word,&count); MB(0x8c+8*i)=word; MB16(0x90+8*i)=(u16)count; }
    MB8(0x88)=(u8)row; MB8(0x92)=(u8)row; MB(0x54c)=hz; MB(0x110)=hz; MB(0x114)=hz; MB8(0x85)=0; rf_hz=hz;
}
#ifdef OWN_TX
/* over a repeater the transmitter has a frequency of its own */
static void tune_away(u32 hz){ u32 row=0,word,count; rf_words(hz,0,&row,&word,&count); MB(0x8c)=word; MB16(0x90)=(u16)count; MB8(0x88)=(u8)row; MB(0x54c)=hz; MB(0x110)=hz; }
static void relay_end(void);
#endif
/* DMR: the second processor does the whole lower layer and hands over every burst corrected, 30 ms apart from a repeater, 60 ms from a radio. MB+24C is its list of orders in this mode: 1 receive (880c4264),
   40 stop; 2 would TRANSMIT (81e87188): 8 look for the sync word again: only order() and core_search() write there, and only these three */
void core_search(void){ if(core_state==CORE_DMR && !MB(0x24c))MB(0x24c)=8; }      /* out of the interrupt */
static int order(int receive,u32 bit){ acks=0; MB(0x24c)=receive?1:0x40; KICK=1; if(!bit || answer(bit,1638))return 1; live[L_UNHEARD]++; return 0; }
static int mode(u32 bit,u32 number,int repeater){       /* 880c89a4: 1 FM, 4 DMR */
    MB(0x80)=1; MB(0x24c)=0; MB(0xf8)=(u32)repeater; acks=0; MB(4)|=bit; KICK=1; if(!answer(0x20,3277)){ live[L_UNHEARD]++; return 0; }
    MB(0xa8)=number; return 1;
}
static void fm_again(void){
    was_dmr=0; mode(1,1,1); MB(0x24c)=0; for(u32 i=0x254;i<0x530;i+=4)MB(i)=0;      /* the pieces of sound lie at the same place as the bursts */
    rf_filters(0); set(MB(0)&~0x200u); MB(0x80)=0;
}
int core_dmr(u32 hz,int repeater){                      /* 8808e908, 88088b80, 8808ac0c */
    if(core_state<CORE_READY)return 0;
    core_quiet(); if(!mode(4,3,repeater!=0))return 0;
    rf_am=0; MB(0x548)=0u;
    if(!was_dmr){ was_dmr=1; rf_filters(1); }
    if(!order(0,0))return 0;
    { u32 t=TICKS; while(MB(0x24c) && TICKS-t<1638)feed(); }      /* taken */
    rf_wide=0; rf_width(); rf_shifted=0; rf_turn(0); set((MB(0)&~0x10400u)|0x200); tune(hz); for(u32 i=0x254;i<0x530;i+=4)MB(i)=0;
    MB(0x25c)=repeater?3:1; MB8(0x101)=1; MB8(0x13c)=0; MB8(0x1f)=0; MB8(0x1d)=0; lna_start(); events(); reasons=0;
    MB(0x80)=0; int ok=order(1,0x40); core_state=CORE_DMR; if(ok)clock_running(); return ok;
}
/* The amplifier in front of the receiver (GPO4). AUTO as in Night: off above -29 dBm, on again below -69; the second processor could do it, but then no sweep would know. OFF is an attenuator of 30 dB (difference of MB+70 and
   MB+72; measured: not less than 42 dB down to the noise). Every tuning begins with it on, so sweeps always have it, unless it is OFF */
u8 lna_mode,lna_low; static u32 lna_at; static int lna_held=127; static u8 lna_wait;
FAR void lna_start(void){ lna_low=lna_mode==2; lna_at=TICKS; lna_held=127; lna_wait=1; if(lna_low)GPO_CLR=0x10; else GPO_SET=0x10; }
FAR int lna_rssi(void){                                /* -dBm at the antenna socket; for 0.1 s after a change the value from before it, the report comes every 60 ms */
    if(lna_wait){ if(TICKS-lna_at<SECOND_/25)return 127; lna_wait=0; }
    int v=MB8(0x74); if(TICKS-lna_at<SECOND_/10 && lna_held<127)return lna_held;
    if(lna_low)v=v>=127?127:v<35?5:v-30;
    return lna_held=v;
}
FAR void lna_follow(void){
    static u8 was; if(core_state!=CORE_RX && core_state!=CORE_DMR)return;
#ifdef OWN_TX
    if(tx_on || relay)return;
#endif
    if(lna_mode!=was){ was=lna_mode; lna_start(); return; }
    if(lna_mode || TICKS-lna_at<SECOND_/4)return;
    int v=lna_rssi(); if(lna_low?v<=69:v>=29)return;
    lna_low^=1; lna_at=TICKS; if(lna_low)GPO_CLR=0x10; else GPO_SET=0x10;
}
void core_quiet(void){
#ifdef OWN_TX
    if(core_state==CORE_TX){ tx_close(5); return; }
    if(core_state==CORE_DTX){ text_shut(0); text_end=3; return; }      /* somebody tunes or leaves meanwhile: the message is broken off */
#endif
    if(core_state==CORE_DMR){ core_state=CORE_READY; MB(0x80)=1; order(0,0); { u32 t=TICKS; while(MB(0x24c) && TICKS-t<1638)feed(); }      /* the next mode order ends it */
#ifdef OWN_TX
        relay_end();
#endif
        return; }
    if(core_state!=CORE_RX)return;
    core_state=CORE_READY; acks=0; sound_cut(); set(MB(0)&~0x10000u); KICK=1; if(!answer(2,1638))live[L_UNHEARD]++;     /* the state first: from then on no interrupt takes a piece */
}
static u8 fresh; static u32 got,turns,edge_n;                           /* sound: pieces, turns of the sign in the last 32 of them */
void core_listen(u32 hz){
    if(core_state<CORE_READY)return;
    core_quiet(); if(was_dmr)fm_again(); fresh=1; rf_shifted=0; live[L_TRIM]=0; rf_turn(0); tune(hz); rf_width(); MB(0x254)=0; MB(0x258)=1; MB8(0x1f)=0; MB8(0x1d)=0; MB8(0x74)=0x7f; MB(0x14)=rf_wide?0x201:0x101; MB(0x18)=0;
    MB(0x548)=rf_am?2u:0u; if(rf_am){ am_reset(); MB8(0x0b)=0; for(u32 i=0;i<20;i++)W(BCPU_AM_STATE+4*i)=0; }
    lna_start();
    acks=0; set((MB(0)&~0x10000u)|0x13800); KICK=1; core_state=CORE_RX; if(!answer(1,3277))live[L_UNHEARD]++;
}
void core_stop(void){ if(!core_state)return; if(was_dmr && core_state>=CORE_READY){ core_quiet(); fm_again(); } core_quiet(); core_hold(); GPO_CLR=0x10; }
FAR void iq_stop(void){ W(BCPU_AM_STATE+0x2cu)=0; iq_cap=0; }
FAR void iq_start(u32 words){
    u32 base=0xa2200000u,max_w=65536u;
    if(live[L_SIZE]>=0x800000u && words>65536u){ base=0xa2400000u; max_w=1048576u; }
    if(!words)words=262144u; if(words>max_w)words=max_w;
    if(!rf_am || core_state!=CORE_RX){ rf_am=1; core_listen(rf_hz); }
    W(BCPU_AM_STATE+0x2cu)=0;
    W(BCPU_AM_STATE+0x30u)=base;
    W(BCPU_AM_STATE+0x34u)=words;
    W(BCPU_AM_STATE+0x38u)=0;
    iq_cap=(u8)(base==0xa2200000u);
    W(BCPU_AM_STATE+0x2cu)=1u;
}
/* Sound comes in three places by turns, 120 numbers of 16 bits each = 15 ms. Asked everywhere where the program waits. The next one to take is at r, w is being written, equal: nothing there.
   The second processor stands still while w+1 is r and loses sound: until 0.5 the place after r was taken here, so it waited for us after every piece and 2 of 100 were lost */
extern void trace_input(const volatile u32 *,u32,u32,int);
void core_take(void){
    static u32 last; static u8 sign;
    if(core_state==CORE_DMR){ if(MB(0x248)&0x40)dmr_burst(); events(); return; }
#ifdef OWN_TX
    if(core_state==CORE_TX){ tx_fill(); return; }
    if(core_state==CORE_DTX){ if(tx_text==2)talk_piece(); else events(); return; }
#endif
    if(core_state!=CORE_RX)return;
    for(;;){
        u32 r=MB(0x254),w=MB(0x258); if(r>2 || w>2 || r==w)break;
        volatile u32 *p=(volatile u32*)(0xa1b00260u+240*r),*q=(volatile u32*)(AUDIO+(got&1023)*256); u32 top=0;
        /* One snapshot per owned slot. Keep r until subaudio and PCM
           consumers have finished. Do not fetch a second copy from BCPU. */
        u32 pcm[60];
        for(u32 i=0;i<60;i++){ u32 v=p[i]; pcm[i]=v; for(u32 k=0;k<2;k++,v>>=16){ int x=(int16_t)v; u32 m=(u32)(x<0?-x:x); if(m>top)top=m; if(x>100 && !sign){ sign=1; turns++; } if(x<-100)sign=0; } }
        if(rf_am)am_telemetry();
        int sq_open=rf_am?am_open:MB8(0x1f);
        int pass=sq_open && !MB(0x80) && !sound_shut && !rec_mic;
        if(rf_am)sound_push(pcm,pass);else css_audio(pcm,pass); MB(0x254)=r==2?0:r+1; u32 now=TICKS; if(live[L_SIZE] && !iq_cap){
            q[62]=MB(0x74);q[63]=MB(0x1c);
            for(u32 i=0;i<60;i++)q[i]=pcm[i];
            q[60]=now;q[61]=got;
            trace_input(q,got,top,fresh);
        } got++; live[L_SOUND]=got; if(!fresh && now-last>live[L_GAP])live[L_GAP]=now-last; last=now; fresh=0; live[L_TOP]=top;
        if(++edge_n==32){ live[L_TONE]=turns*25/12; turns=0; edge_n=0; }       /* turns in 0.48 s -> Hz */
    }
}
void core_sound(void){
    if(core_state)watch();
    if(!by_irq){ if(sound_state)live[L_POLLS]++; core_take(); sound_turn(); }
    sound_follow();
    if(core_state==CORE_RX || core_state==CORE_TX)events();
}
#ifdef OWN_TX
#include "tx/tx.h"
#define AIR_NAMES
#include "tx/air.h"
#include "tx/dmr.h"
#endif
