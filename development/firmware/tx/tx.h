/* Transmit paths are compiled with OWN_TX in this development target.
   GPIO19 is controlled by the XCPU. See tx_guard and the RF interlocks. */
#include "mic.h"
#include "ramp.h"
#include "../rec.h"
#define AMPLIFIER (1u<<19)
#define BESIDE (1u<<12)      /* goes up and down with the amplifier in Night (seen on the radio); the pad belongs to the display, so perhaps nobody hears it */
#define TANA(r)   W(0xa1930000u+2*(r))
#define TX_BITS   0x04018001u                  /* receive, transmit, test tone, writing into the big memory */
__attribute__((used)) const char own_tx_mark[]="OWN-TX: NOT FOR THE RADIO";
u8 tx_pin,tx_home,tx_tone; volatile u8 tx_on; u32 tx_longest; u32 tx_seen[8];      /* seen: times on, off, given up, refused; 4 longest way on, 5 off in TICKS; 6 pieces of sound given; 7 why it ended */
u16 tx_sub; u8 tx_sub_kind;                      /* sub-audio of the transmission: 0.1 Hz (kind 2) or the digits of the DCS code (kind 1, 129 turned over) */
static int tx_limit=1000;
/* Strength: 256 steps of rise and fall and the code of the amplifier (8807c62c, 8807c1xx), only while neither receiver nor transmitter is on. tx_strong is 0: then everything is loaded with nought, whatever the setting says.
   The guard of radio.c still refuses these registers to everybody else */
u8 tx_strong; u32 tx_loaded[3];                  /* scale, code, TICKS it took */
/* This chip wants the code of the calibration translated (8807c9ac, table 8810afa8). Without it LOW lay 14 steps too low; what the radio of Night holds agrees with the table in every band from 400 MHz up */
static const u8 amp_code[43]=AMP_DATA;

static int __attribute__((noinline)) tx_load(u32 ramp,u32 amp){
    u32 t=TICKS; if(core_state==CORE_RX || core_state==CORE_DMR || tx_on || (TANA(0xb0)&0x10) || (GPIO_IN&TX_PINS) || ramp>=1028 || amp>63)return 0;
    if(!tx_strong)ramp=amp=0;
    amp=amp>42?63:amp_code[amp];
    TANA(0xe2)=TANA(0xe2)&0xfffc; TANA(0xe2)=(TANA(0xe2)&0xff7c)|2;
    TANA(0x32)=0xf800; for(u32 i=0;i<128;i++)TANA(0x32)=ramp*(4u*ramp_up[i])>>10;
    TANA(0x32)=0xfc00; for(u32 i=128;i--;)TANA(0x32)=ramp*(4u*ramp_up[i])>>10;
    TANA(0xe4)=(500u*(W(0xa1a24000u)&0x4000?0x1a:0x34)>>7&0x3ff)<<6; TANA(0xe6)=TANA(0xe6)&0xfffe; TANA(0xba)=(TANA(0xba)&0x3ff)|amp<<10;
    tx_loaded[0]=ramp; tx_loaded[1]=amp; tx_loaded[2]=TICKS-t; return (TANA(0xba)&0xffff)>>10==amp;
}
static u32 tx_ramp,tx_amp;
/* share of the tone in the 1000 of the second processor, from its generators: CTCSS half of MB+120 (81e8bfe0), DCS 700/8192 of MB+122 (81e8bc88). With a tone it lets 1100 pass */
static void tx_sound(void){
    u32 a=rf_wide?350:460,d=rf_wide?1100:1500; MB16(0x120)=(u16)a; MB16(0x122)=(u16)d; MB16(0x11e)=tx_sub; MB8(0x125)=tx_sub_kind&3; MB8(0x124)=tx_sub_kind>>7; MB8(0x128)=0;
    tx_limit=!(tx_sub_kind&3)?1000:1100-(int)(tx_sub_kind==2?a/2:d*700/8192);
}
/* The computer presses the key: only for measuring at a dummy load, only when the owner says he is looking at the meter. One order = one transmission of 1..20 s, one second after the order, so that the cable is quiet by then.
   The amplifier is opened for this one transmission and shut after it. Every guard stays as it is */
static volatile u32 self_t,self_for; static u32 self_how;
static int self_on(void){ u32 x=TICKS-self_t; return self_for && x>=SECOND_ && x<self_for; }
static volatile u8 arts_tx,arts_stop,auto_sending,auto_tail,clip_lead;
enum { DCS_LEAD_BLOCKS=40 }; /* 600 ms, only for stored FM audio. */
static volatile u32 arts_limit; static u32 arts_piece;
int tx_key(void){ if(auto_sending)return rec_parrot_tx && rec_tx_session && (GPIO_IN&2); return arts_tx || !(GPIO_IN&2) || self_on() || rec_parrot_tx; }
static volatile u32 tx_alive; volatile u32 tx_since; static u32 tx_back,tx_eaten; static Mic mic;
extern volatile u8 tx_text; static void text_guard(void),text_step(void),relay_step(void); extern volatile u8 relay;
enum { TX_KEY=1,TX_TIME,TX_FAULT,TX_STILL,TX_ELSE };
/* the emergency way out: needs nobody's help, works out of an interrupt. The second processor stands still afterwards */
static volatile u8 probe_active;
static void probe_close(void){ if(probe_active){ tx_pin=tx_strong=0; probe_active=0; } }
static void tx_kill(u32 why){
    if(rec_tx_session || auto_sending){rec_tx_end();auto_sending=0;}
    probe_close();
    tx_pin=tx_strong=0;
    GPIO_CLR=TX_PINS; if(mic_state)W(0xa1a24024u)=8; tx_on=0; tx_text=0;
    core_hold(); GPIO_CLR=TX_PINS; MB(0xac)=0x10013; MB(0xb0)=0x1000c; W(0xa1930164u)=0x2007; W(0xa1930160u)=0x301; W(0xa19310b4u)=(W(0xa19310b4u)&0xffff)&0xcfff; TANA(0xba)=TANA(0xba)&0x3ff; tx_seen[2]++; tx_seen[7]=why; fault(why);
}
/* Same truncation as Night 880d1594. Freshness bound is Aleonic policy. */
static FAR u32 supply_fault(void){
    extern volatile u32 battery_tick;
    u32 avg=W(0x82062644u)>>3;
    if(!avg || TICKS-battery_tick>32768u)return 0xc07501u;
    return avg>858u?0xc07502u:0;
}
static FAR int supply_ok(void){
    u32 why=supply_fault();
    if(why){ fault(why); tx_seen[3]++; return 0; }
    return 1;
}
void tx_guard(void){
    static u32 up; if(!tx_on)return;
    u32 why=supply_fault(); if(why){ tx_kill(why); return; }
    if(arts_tx){
        if(!(GPIO_IN&2) || TICKS-tx_since>=arts_limit || mic_state || rec_tx_active){
            GPIO_CLR=TX_PINS;arts_stop=1;
        }
        if(TICKS-tx_since>arts_limit+1100){tx_kill(0xc07601);return;}
    }
    if(tx_text){ text_guard(); return; }
    u32 now=TICKS; if(tx_key())up=now; if(now-up>550)GPIO_CLR=TX_PINS;      /* let go for 30 ms: the amplifier at once, even while the screen is being drawn; the chain follows from the main loop */
    if(now-tx_alive>5500 || now-up>5500 || (tx_longest && now-tx_since>(tx_longest+1)*SECOND_))tx_kill(0xc07300u|(now-tx_alive>5500?1:now-up>5500?2:3));      /* 0.3 s */
}
/* one piece of 15 ms, out of the interrupt of the sound port. The place after w must not be r: then the second processor would take it for empty */
static void __attribute__((noinline)) tx_fill(void){
    _Alignas(4) static int16_t x[MIC_N],y[MIC_N]; static const int16_t one[8]={0,707,1000,707,0,-707,-1000,-707};
    for(;;){
        u32 r=MB(0x254),w=MB(0x258); if(r>2 || w>2 || (w+1)%3==r)return;
        /* Keep the DSP and recording cursor untouched until the receiver
           has had time to lock. The modem generates DCS independently. */
        int lead=rec_tx_session && clip_lead;
        if(arts_tx || lead){
            if(lead)clip_lead--;
            for(u32 i=0;i<MIC_N;i++)y[i]=0;
        }
        else if(rec_tx_session){
            if(!rec_tx_pull_pcm(x)){
                for(u32 i=0;i<MIC_N;i++)x[i]=0;
                /* Two queued pieces at most, including a partial EOF piece. */
                if(auto_sending && auto_tail && !--auto_tail)rec_parrot_abort();
            }else if(auto_sending && !rec_tx_active){
                auto_tail=1; /* silent EOF follows the last full block */
                for(u32 i=0;i<MIC_N;i++)if(x[i]){auto_tail=2;break;}
            }
        }
        else if(mic_state && tx_on){ if(!mic_take(x)){ if((w+3-r)%3)return; for(u32 i=0;i<MIC_N;i++)x[i]=0; } rec_feed_tx_pcm(x,rf_hz); }
        else for(u32 i=0;i<MIC_N;i++)x[i]=tx_tone?(int16_t)(8*one[i&7]):0;      /* only the emulator has a tone */
        if(!arts_tx && !lead)mic_piece_mode(&mic,x,y,tx_limit,auto_sending);
        volatile u32 *p=(volatile u32*)(0xa1b00260u+240*w); for(u32 i=0;i<60;i++)p[i]=(u16)y[2*i]|(u32)(u16)y[2*i+1]<<16;
        MB(0x258)=w==2?0:w+1; tx_seen[6]++;
    }
}
static void tx_close(u32 why){                         /* the pin first, 5 ms, then the chain; the second processor says when it is through */
    if(core_state!=CORE_TX)return;
    u32 t=TICKS; GPIO_CLR=TX_PINS; tx_alive=t; tx_since=t; ms(5); acks=0; set(MB(0)); KICK=1;      /* set() never lets the transmit bit through */
    if(!answer(8,1638)){ tx_kill(0xc07008u); return; }
    /* It says so at once, but takes the chain down by a clock of its own (81e862d4: once for every piece of 15 ms, delays MB+10A..10E = 3, 1, 3), about 0.1 s later. Seen on the radio, 25.12.2026: watch() met the chain
       still up and stopped everything (C0077A). So nothing goes on before it is down; the amplifier is shut since the first line */
    for(u32 e=TICKS;(TANA(0xb0)&0x10) || (TANA(0xb2)&0xffff)==0x7f27;){ if(TICKS-e>3300){ tx_kill(0xc07009u); return; } feed(); }
    if(W(0xa19310b4u)&0x1000)W(0xa19310b4u)=(W(0xa19310b4u)&0xffff)&0xefff; /* what may be left of the digital side */
    tx_on=0; auto_sending=0; rec_tx_end(); core_state=CORE_READY; tx_load(0,0); t=TICKS-t; if(t>tx_seen[5])tx_seen[5]=t; tx_seen[1]++; tx_seen[7]=why;
}
static u32 tx_trial;
extern u32 tx_bench;
static int automatic_ok(u32 hz){
    return tx_pin && tx_strong && !tx_on && !tx_text && !relay && !self_for &&
        !tx_bench && !tx_trial && !probe_active && !tx_tone && !mic_state &&
        !arts_tx && !rf_am && !live[L_FAULT] && tx_zero_ok && core_state==CORE_RX &&
        (GPIO_IN&2) && !(GPIO_IN&TX_PINS) && hz==rf_hz && rec_parrot_ready(millis());
}
static FAR int tx_open(u32 hz){                            /* 880df288 */
    u32 t=TICKS; if(core_state!=CORE_RX || live[L_FAULT] || !tx_zero_ok || hz<200000000u || hz>550000000u){ tx_seen[3]++; return 0; }
    if(!supply_ok())return 0;
    if(rec_tx_session || (rec_tx_arm && (!rec_tx_valid() || self_for || arts_tx ||
        (!rec_parrot_tx && (GPIO_IN&2)))))return 0;
    if(rec_mic)rec_manual_stop(millis());
    if(rec_parrot_tx && !automatic_ok(hz))return 0;
    auto_tail=0; auto_sending=rec_parrot_tx;
    tx_back=rf_hz; core_quiet(); if(!arts_tx){
        if((rec_tx_arm || auto_sending) && !rec_tx_pcm_begin()){auto_sending=0;core_listen(tx_back);return 0;}
        if(!rec_tx_active)mic_open();
    } GPO_CLR=0x10; rf_shifted=0; live[L_TRIM]=0; rf_turn(0); tune(hz); rf_width(); MB(0x14)=rf_wide?0x201:0x101;
    for(u32 i=0x254;i<0x530;i+=4)MB(i)=0;
    MB(0x12c)=1000; MB(0x130)=2000; MB(0x134)=3; MB(0x7c)=0x7fff; { static int kept; if(kept)kept=mic.gain; mic_init(&mic); if(kept)mic.gain=kept<512?512:kept; kept=1; } tx_sound(); if(!tx_load(tx_ramp,tx_amp)){ auto_sending=0; rec_tx_end(); core_listen(tx_back); tx_seen[3]++; return 0; } ms(15);
    clip_lead=rec_tx_session && (tx_sub_kind&3)==1 ? DCS_LEAD_BLOCKS : 0;
    core_state=CORE_TX; tx_eaten=0; ms(16);                          /* the interrupt fills the ring in this time: two pieces */
    if((auto_sending && (live[L_FAULT] || !tx_pin || !tx_strong || !rec_parrot_launch_ok(millis()))) ||
       (arts_tx && (!(GPIO_IN&2) || mic_state || rec_tx_active)) || !tx_key() || (GPIO_IN&TX_PINS) || MB(0x258)!=2 || (W(0xa1930160u)&0x10)){ auto_sending=0; rec_tx_end(); core_state=CORE_READY; tx_load(0,0); core_listen(tx_back); tx_seen[3]++; return 0; }      /* let go meanwhile, or something is not as it should be */
    u32 s=irq_off(); mic_fresh(); tx_alive=tx_since=TICKS; tx_on=1; irq_back(s); if(tx_pin)GPIO_SET_=AMPLIFIER|BESIDE;
    acks=0; MB(0)=(MB(0)&~TX_BITS)|0x40000001u; KICK=1;              /* bit 30: take the limits anew */
    if(!answer(4,1638)){ tx_kill(0xc07004u); return 0; }
    tx_alive=TICKS; ms(15); acks=0; MB(0)|=0x80000000u; KICK=1; if(!answer(16,1638)){ tx_kill(0xc07005u); return 0; }      /* the tone, or none: without this order the last one would go on */
    t=TICKS-t; if(t>tx_seen[4])tx_seen[4]=t; tx_seen[0]++; return 1;
}
/* What the radio part holds while it transmits, for reading afterwards: the cable must be quiet meanwhile. Three pictures: at once, after 1 s, after 5 s */
u32 tx_look[3][24]; static u8 looks;
static FAR void look(void){
    static const u8 r[]={0x62,0x90,0xb0,0xb2,0xb4,0xb6,0xb8,0xba,0xbc,0xbe,0xc0,0xcc,0xce,0xe2,0xe4,0xe6}; u32 *p=tx_look[looks++];
    for(u32 i=0;i<sizeof r;i++)*p++=TANA(r[i])&0xffff;
    *p++=W(0xa19310b4u)&0xffff; *p++=GPIO_IN; *p++=MB(0); *p++=MB(0xac); *p++=(u32)mic.peak; *p++=TICKS-tx_since; *p++=tx_loaded[0]!=0; *p=tx_loaded[1]!=0;
}
/* the main loop: the key, the time, the ring that must go on being emptied */
u32 tx_bench;                                    /* a tone for the emulator, where the VFO has none */
extern void app_refused(void),app_talk(void); extern int app_ptt(void);
/* 5458 in the upper half, bits 10..14 seconds, 8..9 amplifier (shut, pin only, open), 0..7 power as in the menu */
int tune_try(u32,u32);      /* strength<<6|code for the next ordered transmission alone, instead of the calibration */
FAR void tx_self(u32 v){ u32 n=v>>10&31; if(v>>16==0x5459){ tx_trial=!self_for && tune_try(v>>6&1023,v&63)?v&0xffff:0; return; } if(v>>16!=0x5458 || !n || n>20 || (v>>8&3)>2 || self_for || core_state!=CORE_RX || live[L_FAULT])return; self_how=v; self_t=TICKS; self_for=(n+1)*SECOND_; }
#include "arts15.h"
void tx_follow(int allowed,u32 hz,u32 tone,u32 power){
    if(*(volatile const char*)own_tx_mark!='O')return;               /* keeps the mark in the image: the loader knows this build by it */
    if(!auto_sending && rec_auto==3 && (!(GPIO_IN&2) || live[L_FAULT] || self_for ||
       relay || tx_text || arts_tx || core_state!=CORE_RX || !allowed ||
       (rec_parrot_tx && !automatic_ok(hz))))rec_parrot_abort();
    if(arts_tx){arts_follow();return;}
    if(mic_state && !tx_on && !relay && !rec_mic)mic_close();
    if(relay){ relay_step(); return; }
    if(tx_text){ text_step(); return; }
    static u8 spent; static u32 at,pressed; int key=tx_key(); u32 now=TICKS;
    if(self_for && core_state!=CORE_TX){ if(self_on()){ tx_pin=(self_how>>8&3)>0; tx_strong=(self_how>>8&3)>1; power=self_how&255; } else if(now-self_t>=self_for){ self_for=0; tx_pin=tx_strong=tx_home; tx_trial=0; } }
    if(core_state==CORE_TX && tx_on){
        u32 n=tx_seen[6],why=0; if(n!=tx_eaten){ tx_eaten=n; at=now; }else if(now-at>1850)why=TX_STILL;      /* 0.1 s without a piece taken out of the ring */
        if(looks<3 && now-tx_since>(looks==0?0u:looks==1?SECOND_:5*SECOND_))look();
        tx_alive=now; if(!key)why=TX_KEY; else if(tx_longest && now-tx_since>tx_longest*SECOND_)why=TX_TIME; else if(live[L_FAULT])why=TX_FAULT;
        if(why){ u32 back=tx_back; tx_close(why); if(why!=TX_KEY)spent=1; if(why==TX_STILL)tx_kill(0xc07254u); else core_listen(back); }
        return;
    }
    if(!key){ spent=0; pressed=now; return; }
    if(spent || now-pressed<330 || (core_state!=CORE_RX && core_state!=CORE_DMR))return;       /* 18 ms */
    if(!app_ptt()){ rec_parrot_abort(); return; }                                            /* a scan ends first; the next round has its place tuned and asks whether that one may send */
    if(core_state==CORE_DMR){ spent=1; app_talk(); return; }
    spent=1; if(!allowed){ tx_seen[3]++; rec_parrot_abort(); app_refused(); return; }
    if(!tune_power(hz,power,&tx_ramp,&tx_amp)){ tx_seen[3]++; rec_parrot_abort(); return; }
    if(self_on() && tx_trial){ tx_ramp=tx_trial>>6; tx_amp=tx_trial&63; }
    if(tx_bench)tone=tx_bench;
    tx_sub=(u16)(tone&0x3fff); tx_sub_kind=(u8)(tone>>14==1?2:tone>>14==2?1:tone>>14==3?0x81:0);
    at=now; looks=0; if(tx_open(hz)){ spent=0; at=TICKS; } else rec_parrot_abort();
}
FAR int tx_peak(void){ static int held; static u32 at; int v=core_state==CORE_TX?mic.peak:tx_text==2?say_level():0; for(u32 n=(TICKS-at)/300;n && held;n--)held=held*7/8; at=TICKS; if(v>held)held=v; return held; }      /* falls slowly, for the eye */
static int tx_right(u32 b0,u32 pins){ (void)b0; return tx_on && !(pins&~(tx_pin?AMPLIFIER|BESIDE:0u)); }
