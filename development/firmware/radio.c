/* Aleonic's own start, step 2a: the receiver of the chip, by the main processor alone. The second processor stays in reset, nothing is demodulated: only tuning, the zero search and the level.
   The transmit chain is never switched on. Night does that at every start for its own zero search (steps 12, 13 of 8807e204); it is left out here and has to come before the first transmission.
   Every way to a transmission goes through wana, wdig: they refuse the words that open it. */
#include "own.h"
#include "radio.h"
#define ANA(r) W(0xa1930000u+2*(r))
#define DIG(r) W(0xa1931000u+2*(r))
#define LNA    0x10u                                  /* GPO4: the amplifier in front of the receiver */
u32 rf_state,rf_hz;
static u32 ra(u32 r){ return ANA(r)&0xffff; }
static u32 rd(u32 r){ return DIG(r)&0xffff; }
static u8 filtering,hopping,turning;                                    /* 1: the synthesiser is moved while the second processor receives */
static void wana(u32 r,u32 v){
    if((r==0xb0 && (v&0x10)) || (r==0xb2 && (v&0x2000) && (v&0xff20)==0x7f20) || (r==0xba && v>>10) || (r==0xe2 && (v&1)) || r>=0x100 || (r>=0xa0 && r<0xb0) || (core_state && r!=0xcc && r!=0xce && !(hopping && (r==0x92 || r==0x1c || r==0x1a || r==0x1e || r==0x90)) && !(turning && (r==0x14 || r==0x16 || r==0x90 || r==0x92)) && !(core_state==CORE_READY && r==0x12))){ fault(0xaa0000u|r); return; }
    ANA(r)=v&0xffff;
}
static void wdig(u32 r,u32 v){ if((r==0x5a && (v&0x1000)) || r>=0x100 || (core_state && !(core_state==CORE_READY && (r==0xec || filtering)))){ fault(0xdd0000u|r); return; } DIG(r)=v&0xffff; }
static void ticks(u32 n){ u32 t=TICKS; while(TICKS-t<n)feed(); }      /* 1/16384 s */
void rf_off(void){                                     /* as at the end of Night's own receive and transmit stop */
    wana(0xb2,0x2007); wana(0xb0,0x301); wdig(0x5a,rd(0x5a)&0xcfff); wana(0xba,ra(0xba)&0x3ff); GPO_CLR=LNA;
    if(rf_state>RF_TABLES)rf_state=RF_TABLES;
}
/* The bus of the power chip has a second address, the analogue part of the chip that makes the clocks of the radio (Night: 88075bf4). Bit 29 of the word names it (81e0134c). The register numbers
   0F, 12..16 are harmless there and are the charger here, so the first thing is to prove that the two addresses are different places. */
int abb(u32 r,u32 v){ if(!until(PWR+4,EMPTY,0x100000))return 0; W(PWR+8)=SECOND|r<<16|v; return until(PWR+4,EMPTY,0x100000); }
u32 bus_read(u32 where,u32 r){                  /* 88075c44, 81e0148c */
    if(!until(PWR+4,EMPTY,0x100000))return ~0u; while(W(PWR+4)>>24&31)(void)W(PWR+8);
    W(PWR+8)=0x80000000u|where|0x2000000u|r<<16;       /* bit 31: an answer is wanted */
    if(!until(PWR+4,EMPTY,0x100000))return ~0u;
    u32 t=TICKS; while(!(W(PWR+4)>>24&31))if(TICKS-t>328)return ~0u;
    return W(PWR+8)&0xffff;
}
/* The clock of the main processor and of the memory that the second one works in (88077238): in steps, and above 104 MHz only with the high core voltage, which the power table has set
   (register 2F = A499). At 26 MHz the second processor makes a sixth of the sound it should. Codes: 0 26, 2 52, 5 104, 9 156, 11 208, 12 250, 13 312 MHz */
int processor_clock(u32 code){
    static const u8 step[]={0,2,5,9,11,12,13}; u32 at=W(0xa1a0004cu)&15,i=0,k=0;
    if(code>5 && bus_read(0,0x2f)!=0xa499){ fault(0xc10c2fu); return 0; }
    while(i<7 && step[i]!=at)i++;
    while(k<7 && step[k]!=code)k++;
    if(i>6 || k>6)return 0;
    if(!until(0xa1a11004u,EMPTY,0x100000))return 0;
    W(0xa1a1100cu)=0x000f0002; W(0xa1a0e02cu)=46;      /* screen 9.75 MHz, radio bus 13 MHz at 312 MHz, both slower below: before the clock goes up */
    while(i!=k){ i=i<k?i+1:i-1; W(0xa1a00000u)=0xa50001u; W(0xa1a0004cu)=step[i]|0x10; W(0xa1a00000u)=0xa50000u; (void)W(0xa1a0004cu); u32 t=TICKS; while(TICKS-t<2)feed(); }
    return 1;
}
static int two_places(void){                           /* 05 is written by us in the power chip (4ff8). Only reads until the answer is clear */
    u32 a=bus_read(0,5),b=bus_read(SECOND,5),c=bus_read(0,9),d=bus_read(SECOND,9); live[L_BUS]=a<<16|(b&0xffff); live[L_BUS+1]=c<<16|(d&0xffff);
    return a==0x4ff8 && c==0x8848 && b!=~0u && d!=~0u && b!=a && d!=c;
}
static int analogue(void){                             /* 88075c9c without the words of the sound converter */
    static const u16 w[][2]={{0xe,0x30},{5,0x8200},{0xa,0x4630},{0xb,0},{0x12,0x5808},{0x11,0xc05c},{0x13,0xc922},{0x14,0x4200},{0x17,0x40},{0x15,0xb57b},{0x16,0xfb9},{0x10,0xc05f},{0x13,0xc922},{0x14,0x823a},{0x17,0x6001},{0x1a,0x2209}};
    if(!two_places()){ fault(0xabb0005u); return 0; }
    if(!abb(0xf,0))return 0; ticks(2); if(!abb(0xf,3))return 0;
    for(u32 i=0;i<sizeof w/sizeof*w;i++)if(!abb(w[i][0],w[i][1]))return 0;
    if((bus_read(0,5))!=0x4ff8){ fault(0xabb0006u); return 0; }      /* and the power chip has not changed */
    return bus_read(SECOND,0x13)==0xc922 || (fault(0xabb0013u),0);
}
/* The serial bus to registers A0..AF, C1..C7 of the second page (880bfbd4, 880bfaa0, 880bf94c is not used: nothing is read back) */
static int serial(u32 r,u32 v){
    u32 x=r<<23|v<<7,t=TICKS;
    W(0xa1a0e00cu)=0x10100; W(0xa1a0e014u)=x>>24; W(0xa1a0e014u)=x>>16&255; W(0xa1a0e014u)=x>>8&255; W(0xa1a0e014u)=x&255; W(0xa1a0e010u)=4; W(0xa1a0e00cu)=1;
    while((W(0xa1a0e004u)>>16&31)>=4 || (W(0xa1a0e004u)&1))if(TICKS-t>328){ fault(0xa1a0e004u); return 0; }
    return 1;
}
static void table(int dig,const u16 (*p)[2],u32 n){
    for(;n--;p++){
        u32 r=(*p)[0],v=(*p)[1];
        if(dig){ wdig(r,r==0xb0?0x7f4b:v); continue; }                /* 7f4b: this revision of the chip */
        if(r>=0xa0 && r<0xb0)serial(r,v); else wana(r,r==0xba?v&0x3ff:v);      /* BA: strength of the transmit amplifier, always none */
        if(r==0xb6 && v==0xfe00)wana(0xb6,(ra(0xb6)&0xfcff)|0x100);
        ticks(0x20);
    }
}
#define T(d,t) table(d,t,sizeof t/sizeof*t)
/* 8807f248, 8807f4c8, rf_set_freq: divider by the frequency that is received, the synthesiser 5 kHz below it. Fraction with 28 bits of f*divider/416 MHz */
void rf_words(u32 hz,int away,u32 *row,u32 *word,u32 *count){
    static const u16 edge[]={85,120,167,250,340,500,667};
    u32 f=hz+(u32)CRYSTAL_HZ,i=0,x,s,r; while(i<7 && f>=edge[i]*1000000u)i++;
    x=(f+(u32)away)*vco[i][0]; s=x/416000000u; r=x-s*416000000u; for(u32 k=28;k--;){ r<<=1; s<<=1; if(r>=416000000u){ r-=416000000u; s|=1; } }
    *row=i; *word=s; *count=x/203125;
}
void rf_tune(u32 hz){
    u32 i,s,n; if(hz<60000000u||hz>960000000u||rf_state<RF_TABLES||core_state)return;
    rf_words(hz,-5000,&i,&s,&n); const u16 *d=vco[i];
    wana(0x92,0x37c0); wana(0x1c,(ra(0x1c)&0x3fff)|d[3]); wana(0x1a,(ra(0x1a)&0xff3f)|d[1]|d[4]); wana(0x1e,(ra(0x1e)&0xfffb)|d[2]);
    wana(0xcc,(s&255)<<8|(s>>8&255)); wana(0xce,(s>>16&255)<<8|s>>24); wana(0x90,n); wana(0x92,0xb7c0); rf_hz=hz;
}
static void receiver_on(void){                         /* step 8 of 8807e204, the same as 81e83be4 of the radio core */
    wana(0xb2,0x2007); wana(0xb0,0x327); rf_tune(rf_hz);
    u32 v=rd(0x5a)&0x6fff; wdig(0x5a,v); wdig(0x5a,v|0xa000); wana(0xb2,0xa007); wana(0xb0,0xdfaf);
    v=ra(0x16); wana(0x16,v|0x1000); wana(0x16,v&0xefff);
}
/* 8807ecac: the constant part of both channels of the receiver. The comparator says on which side of nought each stands. First halving, then single steps until it turns over */
static u32 zero_i,zero_q,zero_bad;
static u32 above(int q){ return ra(0x88)>>(q?14:15)&1; }
static void set_zero(void){ wana(0xbe,zero_i<<8|zero_q); ticks(0xa3); }
static void halve(int q){
    u32 *v=q?&zero_q:&zero_i; *v=0x80; set_zero();
    for(u32 s=0x40;s;s>>=1){ *v=(above(q)?*v-s:*v+s)&255; set_zero(); }
}
static void walk(int q){
    u32 *v=q?&zero_q:&zero_i,was,n=0; set_zero(); was=above(q);
    while(above(q)==was && n<127){ *v=(was?*v-1:*v+1)&255; set_zero(); n++; }
    if(n==127){ zero_bad|=q?2:1; *v=0x80; set_zero(); }      /* never turns: reported, and the middle is the best guess */
}
static void zero(void){
    u32 k14=ra(0x14),k36=ra(0x36),k3c=ra(0x3c),kc0=ra(0xc0); zero_bad=0; zero_q=0x80;
    wana(0xc0,kc0|0x200); wana(0x36,(k36&0x1fff)|0xa000); wana(0x3c,k3c|0x8000); wana(0x10,ra(0x10)&0x3ff); ticks(0xa3); wana(0x14,k14|0xa000);
    halve(0); halve(1); ticks(0x666); walk(0); walk(1); ticks(0x666);
    wana(0xbe,zero_i<<8|zero_q); wana(0x14,k14); wana(0xc0,kc0); wana(0x36,k36); wana(0x3c,k3c);
    live[L_ZERO]=zero_bad<<16|zero_i<<8|zero_q; if(zero_bad)fault(0xbe0000u|zero_bad);
}
static void filters(u32 bit,const u16 *p){             /* 8807cfd0 */
    u32 v=rd(0x74)&0x7fff,n=0; wdig(0x74,v); v|=0x8000; wdig(0x74,v); wdig(0x74,v|bit); for(u32 i=0;i<50;i++)wdig(0xa4,p[i]);
    while(!(rd(0x8c)&0xc) && ++n<50); if(n==50)live[L_FILTER]|=bit;
}
/* Part one: every table, receiver and transmitter off. The state to compare with the running radio */
/* No strobe is needed (tried both ways). The receiver is moved by some Hz while it runs: only the fine part of the synthesiser's word, in the place where the second processor has put it (5 kHz below or above the frequency).
   The crystal cannot do it: measured on 25.12.2026, it gives only 120 Hz upwards at 433 MHz */
volatile int rf_shifted;
static u32 word_now(void){ u32 c=ra(0xcc),e=ra(0xce); return (e&255)<<24|(e>>8)<<16|(c&255)<<8|c>>8; }
/* The synthesiser stands 5 kHz below the frequency (side 0) or above it (side 1); what comes in 10 kHz below or above it is then the mirror, damped only by the balance of the two channels: exactly where the next channel lies.
   Night has the change (8807ddfc, 8807e004, 8807f4c8, 8807d518) and lets the second processor pass the order on; that is a detour, here it is done at once */
volatile u8 rf_side; u8 side_free=1; volatile u32 side_seen[5];          /* strength below and above now, changes, measurements, longest change in TICKS */
void rf_turn(int s){
    u32 row,w,n,t=TICKS; s=s!=0; if(s==rf_side)return;
    rf_words(rf_hz+(u32)rf_shifted,s?5000:-5000,&row,&w,&n);
    turning=1; wana(0x14,(ra(0x14)&0x81ff)|(s?0x5e00u:0x1e00u)); wana(0x16,ra(0x16)|0x2000);
    wana(0x92,0x37c0); wana(0xcc,(w&255)<<8|(w>>8&255)); wana(0xce,(w>>16&255)<<8|w>>24); wana(0x90,n); wana(0x92,0xb7c0);
    *(volatile u8*)0xa1b00085u=(u8)s; rf_side=(u8)s;
    DIG(0x44)=(rd(0x44)&0xff)|(s?0xab00u:0x5500u); DIG(0x46)=(rd(0x46)&0xff00)|(s?0xf2u:0x0du);      /* the mixer in the digital part: +5000 or 91000 of 96000 */
    turning=0; t=TICKS-t; side_seen[2]++; if(t>side_seen[4])side_seen[4]=t;
}
FAR void rf_side_watch(void){                              /* every 10 ms while something is received: 11 values, then the side with less noise, if the difference is 70 or more */
    static u32 at,low,high,n; static u32 hz; if(rf_am || (core_state!=CORE_RX && core_state!=CORE_DMR)){ n=low=high=0; return; }
    if(hz!=rf_hz){ hz=rf_hz; n=low=high=0; at=TICKS; }
    if(TICKS-at<164)return;
    at=TICKS; DIG(0x7e)=rd(0x7e)&0xffef; DIG(0x8c)=(rd(0x8c)&0xff00)|0xfd; u32 v=rd(0x8e); low+=v&255; high+=v>>8;
    if(++n<11)return;
    low/=11; high/=11; side_seen[0]=low; side_seen[1]=high; side_seen[3]++; if(side_free){ if(low>=high+70)rf_turn(1); else if(high>=low+70)rf_turn(0); } n=low=high=0;
}
static int move(int d){
    u32 row,w,n;
    if(core_state!=CORE_RX && core_state!=CORE_DMR)return 0;
    if(d==rf_shifted)return 1;
    int side=rf_side?5000:-5000; if(!rf_shifted){ rf_words(rf_hz,side,&row,&w,&n); if(w!=word_now())return 0; }
    rf_words(rf_hz+(u32)d,side,&row,&w,&n);
    wana(0xcc,(w&255)<<8|(w>>8&255)); wana(0xce,(w>>16&255)<<8|w>>24);
    rf_shifted=d; live[L_TRIM]=(u32)d; return 1;
}
int rf_shift(int d){ int lim=rf_am?6000:3000; return move(d>lim?lim:d<-lim?-lim:d); }
int rf_far(int d){ return move(d>20000?20000:d<-20000?-20000:d); }      /* bench only */
#ifdef OWN_TX
#include "tx/zero.h"
#endif
int rf_tables(void){
    rf_state=RF_TABLES; rf_off(); rf_state=RF_NONE;
    if(ra(0xb2)!=0x2007 || ra(0xb0)!=0x301){ live[L_BUS]=ra(0xb2)<<16|ra(0xb0); fault(0xb20000u); return 0; }      /* the radio part does not hold what is written: no clock */
    if(!analogue())return 0;
    W(0xa1a0e000u)=0x8fd82e45u; W(0xa1a0e00cu)=0; W(0xa1a0e02cu)=46;          /* 13 MHz at 312 MHz (880bfb50) */
    T(0,ana_first); wana(0xe8,(ra(0xe8)&0xff0f)|0x40); T(1,dig_first);
    for(u32 i=0;i<sizeof abb_radio/sizeof*abb_radio;i++)if(abb_radio[i][0]<0x100 && !abb(abb_radio[i][0],abb_radio[i][1]))return 0;
    wana(0xb8,ra(0xb8)&0xff1f);
    wana(0xe2,ra(0xe2)&0xfffc); wana(0xe2,(ra(0xe2)&0xff7e)|2); wana(0x32,0xf800); for(u32 i=0;i<128;i++)wana(0x32,0); wana(0x32,0xfc00); for(u32 i=0;i<128;i++)wana(0x32,0); wana(0xe6,ra(0xe6)&0xfffe);      /* power curve: nought */
    serial(0xc5,0xc000); serial(0xc6,0);                                    /* row 0 of 8810ad1c, right for 200..550 MHz */
    wana(0x12,(ra(0x12)&0xff80)|0x44); wdig(0xec,(rd(0xec)&0xf000)|0x4a2);      /* 12.5 kHz */
    rf_state=RF_TABLES; receiver_on(); ticks(0xa3); zero(); rf_off(); wdig(0x58,0x10);
    T(0,ana_second); T(1,dig_second); wdig(0xf2,0x5d55); wdig(0xf0,0xd800); filters(0x2000,fir_a); filters(0x4000,fir_b);
#ifdef OWN_TX
    tx_zero();
#endif
         /* F0, F2: edges for 5 kHz +-12.5 kHz (8807d230) */
    wana(0xb6,(ra(0xb6)&0xff0f)|0xf0); wana(0xb0,ra(0xb0)|1); wana(0x2a,ra(0x2a)&0xfcff);
    wana(0x56,TRIM); wana(0x3c,ra(0x3c)|0xff10); wana(0x3c,ra(0x3c)&0xffef);
    wdig(0xbc,MIRROR_BC); wdig(0xbe,MIRROR_BE); T(1,fm_set);
    return !live[L_FAULT];
}
void rf_on(void){
    if(rf_state<RF_TABLES || core_state)return;
    receiver_on(); wana(0xb4,(ra(0xb4)&0x1f)|0xfe60); wana(0xbc,(ra(0xbc)&0xff)|0xff00); GPO_SET=LNA; rf_state=RF_ON;      /* highest gain, step 0 of 81e9129c */
}
/* 81e838f8, from our fast.c: tenths of a dBm, on the scale of this radio */
int rf_level(void){
    if(core_state)return 0;
    static const u8 t[8]={140,90,64,44,30,20,10,0};
    wdig(0x7e,rd(0x7e)&0xffef); wdig(0x8c,(rd(0x8c)&0xff00)|0xfd);
    u32 b4=ra(0xb4),b6=ra(0xb6),b8=ra(0xb8),bc=ra(0xbc),p=rd(0x8c)>>8; int a=b4>>9&127,g=bc>>9&127,b=b6>>11&31,c=b8&31; live[L_B4]=b4<<16|bc; live[L_B6]=b6<<16|b8; live[L_DIG]=rd(0x88)<<16|rd(0x8c);
    return 5*(int)p+t[b4>>5&7]+(a<90?157-a:2*(127-a))+(g<67?96+((67-g)*0x6666>>15):(127-g)*0x6666>>14)
        +(b<16?133+3*(16-b):b<24?86+6*(24-b):b<28?47+10*(28-b):16*(31-b))+(c<4?153+23*(4-c):c<8?124+10*(7-c):c<16?48+6*(16-c):c<24?25+3*(23-c):2*(31-c))+60*(2-(int)(b6>>8&3))+SCALE;
}

/* 12.5 or 25 kHz: two registers and one byte for the second processor, between two receptions (records f439w1, f439w2) */
u8 rf_wide;
void rf_width(void){ wana(0x12,(ra(0x12)&0xff80)|(rf_wide?0x65:0x44)); wdig(0xec,(rd(0xec)&0xf000)|(rf_wide?0x4e0:0x4a2)); }
/* another frequency without a new start of the reception (0.36A, fast.c): only for sweeps in FM */
int rf_hop(u32 hz){
    u32 i,s,n; if(core_state!=CORE_RX || hz<60000000u || hz>960000000u || (W(0xa1b00000u)&0x10001)!=0x10000)return 0;
    rf_words(hz,W(0xa1b00084u)>>8&1?5000:-5000,&i,&s,&n); const u16 *d=vco[i]; hopping=1;
    wana(0x92,0x37c0); wana(0x1c,(ra(0x1c)&0x3fff)|d[3]); wana(0x1a,(ra(0x1a)&0xff3f)|d[1]|d[4]); wana(0x1e,(ra(0x1e)&0xfffb)|d[2]);
    wana(0xcc,(s&255)<<8|(s>>8&255)); wana(0xce,(s>>16&255)<<8|s>>24); wana(0x90,n); wana(0x92,0xb7c0); hopping=0; rf_shifted=0; return 1;
}
/* the filters behind the converter: one set for FM, one for DMR (8807d3e0), only between two receptions */
void rf_filters(int dmr){ filtering=1; if(dmr)T(1,dmr_set); else T(1,fm_set); filtering=0; }

/* Fine RX only. Refuse changes requiring a different coarse tuning. */
__attribute__((section(".text.far"))) int rf_sat_trim(u32 target){
    if(core_state!=CORE_RX || target-rf_hz+20000u>40000u)return 0;
    int side=rf_side?5000:-5000;
    u32 row,w,n,r2,w2,n2;
    rf_words(rf_hz,side,&row,&w,&n);
    rf_words(target,side,&r2,&w2,&n2);
    if(row!=r2 || n!=n2)return 0;
    return move((int)(target-rf_hz));
}
