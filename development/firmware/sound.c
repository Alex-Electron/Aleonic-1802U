/* Aleonic's own start, step 2c: the loudspeaker. The order is the one that Night was recorded with (Indep36/atlas/runs/snd1, snd3: 880766e0, 880bb104, 880adfe4, 880baee4). Three registers of the
   converter and the supply word are read here first and changed by single bits: the recording could not know their real contents.
   Way of the sound: pieces of 15 ms from the second processor (core.c) -> push -> our own filters (aleonic_rx.c, as in 0.36A) -> a ring of two halves, 15 ms each, which the channel of the sound
   port plays by itself -> converter -> its output for the "receiver" -> loudspeaker amplifier (GPO2). The volume knob works in the analogue part behind it. The microphone stays unused. */
#include "own.h"
#include "aleonic_rx.h"
#include "rec.h"
#define CH(o)   W(0xa1921020u+(o))               /* play channel: 0 start 1, stop 2; 4 state; 8 address; c bytes; 14 which ends are reported; 18 forget them; 1c where it is */
#define PORT(o) W(0xa1927000u+(o))
#define AU(o)   W(0xa1a24000u+(o))
#define RING    0xa1942b70u                      /* where Night's own play ring lies, in the memory of the sound part */
#define PART    240u
#define AMP     4u
#define MUTED   0xfc83u
u8 spk_amp=15,spk_level=20;                      /* both in the menu, page AUDIO */
#define LOUD    (0xfc00u|(u32)(spk_level&31)<<2)                  /* 1 dB a step, 26 = 0 dB. What Night has while it receives FM: 15 and 20 (8808d794, table in its settings; 2C = F read in the radio during a signal, 25.12.2026).
                                                    The 10 and 10 of 880de188, used here until build 63, are for its side tone: 17 dB softer, as the owner has heard */
#define STRONG  (u32)(spk_amp&15)
volatile u32 fm_af[3],rec_end; u8 fm_level=1,fm_nr=0; volatile u8 sound_shut;
#define AFC_HZ 157                               /* Hz per 1024 of the constant part: 6.54 for each Hz, straight from -300 to +1200 Hz (25.12.2026, shift.py) */
#define AFC_PACE 40                              /* Hz per 15 ms */
#define AFC_DEAD 300
static volatile int want; static volatile u8 step_due; u8 afc_on,rf_am,am_gain=1; volatile int am_df_hz; volatile u32 am_coh; volatile u8 am_open; volatile u8 by_irq;
u32 sound_state,sound_mode;                      /* mode: 0 the receiver, 1 test tone */
static AleonicRx q; static u32 seq,quiet,was; static u8 amp,beep_left; static volatile u8 open; static u32 phase; u8 beeps,beep_soft; static u8 beep_shift;
static void wait(u32 n){ u32 t=TICKS; while(TICKS-t<=n)feed(); }
/* the converter's own registers; the ones above 1F are only read while bit 0 of 1F is set */
static u32 conv(u32 r){ u32 p=bus_read(SECOND,0x1f); if(p==~0u || !abb(0x1f,(p&0xfffe)|(r>0x1f)))return ~0u; return bus_read(SECOND,r); }
static int change(u32 r,u32 keep,u32 set){ u32 v=conv(r); if(v==~0u){ fault(0x50c000u|r); return 0; } return abb(r,(v&keep)|set); }
static const u16 rate[][2]={{0x15,0xb57b},{0x16,0x0fb9},{0x10,0xc05f},{0x13,0xc922},{0x14,0x823a},{0x17,0x6001},{0x1a,0x2209},{0x13e,0xf5c3},{0x13f,0x28},{0x144,0xe828},{0x145,0x3ebe},{0x146,0x7dc0},{0x147,0x643d}};
int sound_open(void){
    static const u8 parts[][2]={{1,16},{2,11},{4,6},{8,6},{0x10,6},{0x20,6}};
    if(sound_state)return 1;
    if((W(0xa1a0004cu)&15)<11 || live[L_STAGE]!=7)return 0;
    GPO_CLR=AMP;
    for(u32 i=0;i<120;i++)W(RING+4*i)=0x5a000000u+i*0x10001u;       /* is the memory for the ring there? */
    for(u32 i=0;i<120;i++)if(W(RING+4*i)!=0x5a000000u+i*0x10001u){ fault(0x50a000u|i); return 0; }
    for(u32 i=0;i<120;i++)W(RING+4*i)=0;
    u32 v=bus_read(0,3); live[L_SUPPLY]=v;
    if((v&0x9a17)!=0x9a17 || v>>16){ fault(0x500003u); return 0; }    /* everything that must be on is on, so the answer is a true one */
    if(!power_chip(3u<<16|v|0x400))return 0;                         /* supply of the converter */
    AU(0x2c)=0; AU(0x30)=0; AU(0x28)=0; AU(0x24)=0;
    if(!abb(0x129,0xa80) || !abb(0x12c,0) || !abb(0x12d,0x600) || !change(0x133,0xffff,2))return 0;
    for(u32 i=0;i<sizeof rate/sizeof*rate;i++)if(!abb(rate[i][0],rate[i][1]))return 0;
    if(!change(0x128,0x3f,0x600) || !abb(0xa,0x4424) || !abb(0x11,0x1fd) || !abb(0x13d,0x1147) || !abb(0x129,0xa84))return 0;       /* 13d: Night writes it once at its start (880761e0) */
    for(u32 i=0;i<6;i++){ AU(0x18)=parts[i][0]; wait(parts[i][1]); }
    AU(0x18)=0x100;
    W(0xa1a00000u)=0xa50001u; W(0xa1a00014u)=0x1c|W(0xa1a00014u); W(0xa1a00010u)=2; W(0xa1a00000u)=0xa50000u;
    W(0xa1a00064u)=0x8000176eu;                                      /* 48 MHz / 6000 = 8 kHz */
    PORT(8)=0x2010; AU(0x24)=8;
    if(!abb(0x12a,MUTED) || !abb(0x12b,0x8e01) || !change(0x1c,0xfeff,0x200))return 0;
    AU(0x20)=8;                                                      /* way: converter -> output "receiver", at the loudspeaker amplifier here */
    if(!abb(8,0) || !abb(5,0x8200))return 0;
    live[L_CONV]=conv(0x12a)<<16|(conv(0x128)&0xffff); live[L_CONV+1]=conv(0x133)<<16|(conv(0x1c)&0xffff);
    if(live[L_CONV]!=(MUTED<<16|(live[L_CONV]&0xffff)) || (live[L_CONV]&0xffc0)!=0x600){ fault(0x500128u); return 0; }
    arx_init(&q); q.speech=1; quiet=was=0; amp=open=0;
    PORT(0x10)=0; CH(8)=RING; CH(0xc)=2*PART; CH(0x14)=0x300; CH(0)=1; PORT(4)=0x1501;
    for(u32 k=2;k<STRONG;k+=2){ AU(0x2c)=k; wait(16); } AU(0x2c)=STRONG; wait(16);
    if(!abb(0x12a,LOUD))return 0;
    sound_state=1; sound_mask(1); return 1;
}
void mic_close(void);
void sound_close(void){
    rec_mic_close();
    mic_close();
    u32 s=irq_off(); sound_mask(0); irq_back(s);
    GPO_CLR=AMP; amp=0; if(!sound_state)return;
    abb(0x12a,MUTED); AU(0x2c)=0; CH(0)=2; CH(0x14)=0; CH(0x18)=0x300; PORT(4)=0; PORT(8)=0x10; sound_state=0;
}
/* Integer sqrt & atan2 (full circle = 4096 -> 1024 = pi/2) for BCPU AM I/Q telemetry at 48 kHz. */
static u32 am_isqrt(u32 x){
    u32 r=0,b=1u<<30; while(b>x)b>>=2;
    while(b){ if(x>=r+b){ x-=r+b; r=(r>>1)+b; } else r>>=1; b>>=2; }
    return r;
}
static int am_atan2(int32_t y,int32_t x){
    if(!x && !y)return 0;
    int32_t ax=x<0?-x:x,ay=y<0?-y:y;
    while((ax|ay)>30000){ ax>>=1; ay>>=1; }
    int ang;
    if(ax>=ay){ int t=(ay<<10)/(ax?ax:1); ang=(t*(652-(((t*t)>>10)*140>>10)))>>10; }
    else{ int t=(ax<<10)/(ay?ay:1); ang=1024-((t*(652-(((t*t)>>10)*140>>10)))>>10); }
    if(x<0)ang=2048-ang;
    if(y<0)ang=-ang;
    return ang;
}
static u32 am_last_seq; static u8 am_hold_cnt,am_afc_tick;
static const u16 am_gain_q8[5]={128u,256u,512u,1024u,2048u};
void am_reset(void){ am_last_seq=0; am_hold_cnt=0; am_afc_tick=0; am_open=0; am_coh=0; am_df_hz=0; want=0; W(0xa1e9ee28u)=am_gain_q8[am_gain<5?am_gain:1]; }
void am_telemetry(void){
    W(0xa1e9ee28u)=am_gain_q8[am_gain<5?am_gain:1];
    volatile const u32 *st=(volatile const u32*)0xa1e9ee00u;
    u32 s=st[0]; if(s==am_last_seq)return; am_last_seq=s;
    int32_t re=(int32_t)st[1],im=(int32_t)st[2]; u32 pwr=st[3];
    if(pwr<16u){ am_coh=0; am_df_hz=0; }
    else{
        int32_t sr=re,si=im; u32 sp=pwr;
        while(sr>30000 || sr<-30000 || si>30000 || si<-30000 || sp>65535u){ sr>>=1; si>>=1; sp>>=1; }
        if(!sp)sp=1;
        u32 mag=am_isqrt((u32)(sr*sr+si*si));
        u32 coh=(mag<<8)/sp; if(coh>256u)coh=256u;
        am_coh=coh;
        am_df_hz=(am_atan2(si,sr)*4800)>>11;
    }
    extern u8 squelch; extern int squelch_open(void);
    if(squelch_open()){ am_open=1; am_hold_cnt=10; return; }
    u32 sq=squelch<10?squelch:4u;
    u32 thr=36u+sq*18u;
    if(am_coh>=thr){ am_open=1; am_hold_cnt=10; }
    else if(am_coh+18u<thr){ if(am_hold_cnt)am_hold_cnt--; else am_open=0; }
}
extern volatile u8 css_monitor;
void sound_push(const volatile u32 *p,int is_open){                  /* a piece from the second processor */
    _Alignas(4) static int16_t x[120];
    if(!sound_state)return;
    /* State 2 lasts at most until the next producer or DAC interrupt. */
    /* A second producer before fill discards the reserved final block. */
    if(open==2){rec_carriers++;open=0;arx_end(&q);}
    if(is_open<=0 && open){
        if(is_open==-1 && q.playing && q.count==1){
            open=2;want=0;am_afc_tick=0;step_due=1;return;
        }
        /* A normal one-block DAC delay at a tentative DCS end is
           not a new carrier. Still reject backlog or a stalled DAC. */
        if(q.count && !(is_open==-2 && q.playing && q.count==1))rec_carriers++;
    }
    if(is_open<=0){ if(open){ open=0; arx_end(&q); } want=0; am_afc_tick=0; step_due=1; return; }
    /* FM denoiser OFF must preserve every open block. When enabled,
       arm after 180 ms of clean carrier and attenuate sustained noise
       for at most 90 ms. Never overwrite the preceding queued speech. */
    static u32 calm,heard; static int mid; int sum=0,low=0,high=0; u32 step=0;
    for(u32 i=0;i<60;i++){ u32 v=p[i]; x[2*i]=(int16_t)v; x[2*i+1]=(int16_t)(v>>16); }
    for(u32 i=0;i<120;i++){ int v=x[i],d=i?v-x[i-1]:0; sum+=v; if(v<low)low=v; if(v>high)high=v; step+=(u32)(d<0?-d:d); }
    if(!open){ calm=0; heard=0; mid=0; }
    if(rf_am){
        if(afc_on && am_coh>=96u && ++am_afc_tick>=4){
            am_afc_tick=0;
            int df=am_df_hz;
            if(df>80 || df<-80){ int w=rf_shifted+df/2; want=w>4500?4500:w<-4500?-4500:w; }
        }
    }else if(is_open==3){
        /* MON without modem carrier. Never learn AFC from raw noise. */
        mid=heard=calm=want=0;
    }else{
        if(step<119*8000){                                               /* clean sound: its constant part is the distance between the station and us. Middle of 16 pieces, 0.24 s */
            mid+=sum/120; if(++heard==16){ int d=mid/16; live[L_DC]=(u32)d; heard=0; mid=0; if(afc_on && (d>AFC_DEAD>>rf_wide || d<-(AFC_DEAD>>rf_wide)))want=rf_shifted+(d*AFC_HZ<<rf_wide)/1024; }
        }
        if(!fm_nr || css_monitor)calm=0;
        else if(step<119*8000){
            if(calm>12)calm=0;
            if(calm<12)calm++;
        }else if(calm>=12 && step>119*9000 && low<-18000 && high>18000){
            if(++calm>13)for(u32 i=0;i<120;i++)x[i]=(int16_t)(x[i]>>2);
            if(calm>=19)calm=0;
        }else calm=0;
    }
    step_due=1;
    open=1;
    /* Overflow removes one oldest block. Treat the surviving
       fragment as a new carrier segment for the one-shot guard. */
    if(q.count==RX_CAPACITY)rec_carriers++;
    arx_push(&q,seq++,x);
}
/* the part of it that writes into the radio part: never out of an interrupt, one step for each piece of sound */
extern int sat_tracking(void);
void sound_follow(void){
    if(sat_tracking()){step_due=0;want=0;return;}
    if(!step_due)return;
    step_due=0; int w=want; if(!open){ if(rf_shifted && afc_on)rf_shift(0); return; }
    int pace=rf_am?400:AFC_PACE;
    if(afc_on && rf_shifted!=w){ int s=w-rf_shifted; if(s>pace)s=pace; if(s<-pace)s=-pace; if(!rf_shift(rf_shifted+s))want=rf_shifted; }
}
/* chosen in the menu, heard at once. Out of the main loop only */
void sound_gain(void){ if(sound_state){ AU(0x2c)=STRONG; abb(0x12a,LOUD); } }
void sound_mask(int on){ if(on){ W(0xa1a01008u)=IRQ_SOUND; by_irq=1; } else { W(0xa1a0100cu)=IRQ_SOUND; (void)W(0xa1a01008u); by_irq=0; } }
/* Only called by core_quiet, already in the post-load region. */
#ifdef __mips__
__attribute__((section(".text.far")))
#endif
void sound_cut(void){ u32 s=irq_off();css_flush(); rec_analog_new=1; if(open){ open=0; arx_end(&q); } irq_back(s); }
void sound_beep(void){ if(beeps){ beep_shift=beep_soft*2; beep_left=3; } } void sound_ready(void){ beep_shift=0; beep_left=3; }      /* the repeater is there, speak */
/* one period of a sine, 32 places */
static const int8_t sine[8]={0,25,49,71,90,106,117,125};
static int wave(u32 p){ u32 k=p>>27; int s=k&16?-1:1; k&=15; return s*(k<8?sine[k]:k==8?127:sine[16-k]); }
/* The knob is a divider behind the converter. Taken as a plain linear one (not measured; the owner on 25.12.2026: very loud at 5 percent already) it does 26 dB of its work in the first twentieth. Here the
   first part is made softer, 12 dB at 5 percent, less and less up to the middle, nothing from there on (the owner, 25.12.2026 09:05: with 12..15 dB in the middle Night was much louder). Slides by 1/32 of the rest each 15 ms. Command 17 switches it for comparing */
u8 knob_curve=1; volatile u32 knob_gain=16384;
static u32 knob_goal(void){
    static const u16 g[21]={257,257,300,370,460,560,670,780,880,960,1024,1024,1024,1024,1024,1024,1024,1024,1024,1024,1024}; if(!knob_curve)return 16384;
    int v=*(volatile u16*)0x82062604u-47; if(v<0)v=0; if(v>643)v=643; u32 p=(u32)v*2000/643,i=p/100,r=p%100; return i>19?16384:(g[i]*(100-r)+g[i+1]*r)*16/100;
}
static void fill(u32 half){
    _Alignas(4) static int16_t y[120]; volatile u32 *d=(volatile u32*)(RING+half*PART); u32 top=0,t=TICKS;
    if(open==2 && (core_state!=CORE_RX || sound_shut || rf_am || css_monitor)){
        rec_carriers++; /* rejected tail must not qualify a reply */
        open=0;arx_end(&q);
    }
    int live_rx=open && core_state==CORE_RX && !sound_shut;
    /* voice_pull also primes the DMR queue before voice_on rises. */
    int spoken=core_state==CORE_DMR && voice_pull(y);
    if(rec_play_spk && (live_rx || spoken))rec_play_stop();
    q.level_on=open && !rf_am?fm_level:0; q.nr_on=open && fm_nr && !rf_am && !css_monitor; q.am=rf_am;
    int rec_play=!spoken && rec_pull_pcm(y);
    int tail=0;
    if(!spoken && !rec_play){
        /* Inspect the raw queue head consumed by this pull, including
           any squelch-tail replacement made after it was enqueued. */
        const int16_t *raw=q.pcm[q.read];
        /* Ramp a fresh segment from silence. Save the previous
           endpoint for the speaker only. */
        if(!q.playing && q.count>=RX_PRIME){tail=q.last;q.last=0;}
        arx_pull(&q,y);
        rec_fm_sparse=!rf_am && q.playing && rec_sparse_block(raw);
        if(live_rx && q.playing && (rf_am || !css_monitor))rec_feed_rx(y,rf_hz,rf_am?REC_AM:REC_FM);
    }
    if(!live_rx)rec_fm_sparse=0;
    int incoming=spoken || live_rx;
    /* Priming still interrupts playback, but contributes no fabricated PCM. */
    if(live_rx && !q.playing)replay_stop();
    extern u8 voice_cut;
    if(shift_status)tail=0;
    replay_audio(y,(css_monitor && incoming) || (shift_status && (sound_mode || rec_play || css_monitor)) ? -1 : sound_mode || rec_play ? 0 : spoken ? 1+voice_cut : live_rx && q.playing);
    extern void sound_ramp(int16_t *,int,int);
    sound_ramp(y,tail,spoken | rec_play);
    if(open==2){open=0;arx_end(&q);}
    if(sound_mode){ static u32 grow; if(!was)grow=0; for(u32 i=0;i<120;i++){ phase+=0x20000000u; if(grow<960)grow++; y[i]=(int16_t)(wave(phase)*(int)(grow*TEST_TOP/960)/127); } was=1; }
    else was=0;
    if(beep_left){ for(u32 i=0;i<120;i++){ int e=beep_left==3?(int)i:beep_left==1?119-(int)i:119; phase+=0x20000000u; int v=y[i]+((wave(phase)*e/16)>>beep_shift); y[i]=(int16_t)(v>32767?32767:v<-32768?-32768:v); } beep_left--; }
    int g0=(int)knob_gain,dg=(int)knob_goal()-g0,g1=g0+(dg/32?dg/32:dg); knob_gain=(u32)g1;
    for(u32 i=0;i<60;i++){ int m=(g0*(59-(int)i)+g1*((int)i+1))/60; d[i]=(u16)(y[2*i]*m>>14)|(u32)(u16)(y[2*i+1]*m>>14)<<16; int a=y[2*i],b=y[2*i+1]; a=a<0?-a:a; b=b<0?-b:b; if((u32)a>top)top=(u32)a; if((u32)b>top)top=(u32)b; }
    u32 cursor=CH(0x1c)-(RING&0x1fffffff);
    if(live[L_SIZE] && !rec_end){ volatile u32 *r=(volatile u32*)(0xa2300000u+(live[L_PLAYED]&1023)*256); u32 sum=0; for(u32 i=0;i<60;i++)r[i]=(u16)y[2*i]|(u32)(u16)y[2*i+1]<<16; for(u32 i=0;i<120;i++)sum+=(u32)(y[i]<0?-y[i]:y[i]); r[60]=live[L_PLAYED]; r[61]=live[L_TOP]<<16|top; r[62]=sum/120<<16|(u32)q.level.gain; r[63]=(q.nr.background?256u:0)|(u32)open<<7|(u32)q.playing<<4|amp; }     /* record */
    /* the amplifier: on with the first sound, off half a second after the last. The converter stands at nought then, so neither is heard */
    if(top || q.playing || spoken || rec_play)quiet=0; else if(quiet<100)quiet++;
    if(!quiet && !amp){ GPO_SET=AMP; amp=1; }
    if(quiet>33 && amp){ GPO_CLR=AMP; amp=0; }
    live[L_PLAYED]++; live[L_LOUDEST]=top; live[L_AMP]=amp; live[L_STARVED]=q.underruns; live[L_DROPPED]=q.dropped; live[L_QUEUE]=q.count;
    extern void trace_output(AleonicRx*,u32,u32,u32);
    trace_output(&q,seq,half,cursor);
    {   static u32 held_at; u32 env=(fm_af[0]&65535)*29/32,held=fm_af[0]>>16;      /* for the display, as in 0.36A: falls by an eighth in 20 ms, the mark stays for half a second */
        if(t-fm_af[1]>1024)env=held=0; if(top>env)env=top; if(env>=held || t-held_at>=8192){ held=env; held_at=t; }
        fm_af[0]=env|held<<16; fm_af[1]=t; fm_af[2]=rec_play?1024:spoken?voice_gain:q.level_on?(u32)q.level.gain:1024; }
    t=TICKS-t; if(t>live[L_COST])live[L_COST]=t;
}
/* Speaker only, after both recorder taps. The new segment already
   carries the complementary ramp. Both terms round toward zero. */
#ifdef __mips__
__attribute__((section(".text.far"),noinline))
#endif
void sound_ramp(int16_t *y,int last,int replaced){
    if(replaced || shift_status){q.last=0;return;}
    if(!last)return;
    for(int i=0;i<RX_RAMP;i++)y[i]+=last*(RX_RAMP-1-i)/RX_RAMP;
}
/* The microphone. For sending only in the build with the transmitter, where mic_use is 1 (the emulator sets it to 0 for its tone and its made-up voice). In every build: mic_measure (the owner allowed it on 25.12.2026): how loud it is, numbers only, no sound is kept or sent.
   Order as Night was recorded with (atlas/runs/snd9). It opens for sending and is shut by tx_follow as soon as nothing is sent. The record channel starts in the middle of a half of the play
   channel; both have one clock, so at every interrupt of the play channel exactly one half has been filled. */
#define REC(o)  W(0xa1921000u+(o))
#define REC_RING 0xa1942990u
#define MIC_PIN 0x10000u
#ifdef OWN_TX
#define MIC_USE 1
#else
#define MIC_USE 0
#endif
static volatile u8 mic_meter; volatile u8 rec_mic; u32 mic_use=MIC_USE,mic_seen[5]; static u8 mic_wait,mic_calm; volatile u8 mic_state; u8 mic_step=8+3,mic_step2=7,tx_comp=2,tx_eq[3]={3,3,3};      /* the last two: tx/shape.h */ static u8 mic_half; static u32 mic_supply;      /* seen: opened, pieces, missing, late, silenced at the start. Steps: 12 dB and 12 dB. With Night's pair of 21 and 12 the owner's voice had peaks of -1 dB (25.12.2026, without the cable) */
FAR int rec_mic_open(void){
    if(mic_state || mic_meter)return 0;
    u32 was=mic_use; mic_use=1; int ok=mic_open(); mic_use=was;
    if(!ok)return 0;
    mic_fresh(); rec_mic=1; return 1;
}
FAR void rec_mic_close(void){
    if(!rec_mic)return;
    rec_mic=0; mic_close(); for(u32 i=0;i<120;i++)W(REC_RING+4*i)=0;
}
FAR void mic_close(void){
    if(!mic_state)return;
    AU(0x24)=8; mic_state=0; abb(0x12b,0x8e01); GPIO_CLR=MIC_PIN; REC(0)=2; REC(0x14)=0; REC(0x18)=0x300; PORT(4)=0x1501; power_chip(3u<<16|(mic_supply&~8u));
}
FAR int mic_open(void){
    if(mic_state)return 1;
    if(!mic_use || !sound_state)return 0;
    u32 v=bus_read(0,3); if((v&0x9e17)!=0x9e17 || v>>16)return 0;
    mic_supply=v; for(u32 i=0;i<120;i++)W(REC_RING+4*i)=0;
    AU(0x24)=8; if(!abb(0x12b,0x8e01) || !power_chip(3u<<16|v|8))return 0;
    u32 t=TICKS; for(;;){ u32 p=(CH(0x1c)-(RING&0x1fffffff))%PART; if(p>=PART/3 && p<PART*2/3)break; if(TICKS-t>600)return 0; }
    REC(0x18)=0x300; REC(8)=REC_RING; REC(0xc)=2*PART; REC(0x14)=0x300; REC(0)=1; PORT(4)=0x1511; mic_half=0; mic_state=1;
    if(conv(9)==~0u || !abb(0x12b,(u32)mic_step2<<9|0x8001)){ mic_close(); return 0; }
    AU(0x24)=0x10|mic_step; if(!abb(9,0x3000) || !abb(9,0x2000)){ mic_close(); return 0; }
    wait(10); if(!abb(9,0)){ mic_close(); return 0; }
    W(0xa1a03004u)=MIC_PIN; GPIO_SET_=MIC_PIN; mic_seen[0]++; mic_seen[4]=0; mic_calm=0; mic_wait=20; return 1;
}
void mic_fresh(void){ if(mic_state)REC(0x18)=0x300; }            /* what came while the transmitter was being opened is not sent */
/* 120 numbers, once at every interrupt; 0 = none there */
int mic_take(int16_t *x){
    /* The caller guarantees only halfword alignment. Keep separate stores. */
    volatile int16_t *samples=x;
    if(!mic_state)return 0;
    u32 s=REC(4)&0x300,k=mic_half; if(!s){ mic_seen[2]++; return 0; }
    if(s==0x300){ mic_seen[3]++; k^=1; } else k=s==0x100;      /* same bits as the loudspeaker: 200h means half 0 is finished, 100h means half 1. The other choice is the half the converter is still filling, a step every 15 ms */
    REC(0x18)=s; mic_half=(u8)(k^1); const volatile u32 *p=(const volatile u32*)(REC_RING+k*PART); for(u32 i=0;i<60;i++){ u32 v=p[i]; samples[2*i]=(int16_t)v; samples[2*i+1]=(int16_t)(v>>16); } mic_seen[1]++;
    if(mic_wait && !mic_meter){                         /* switching on knocks at full strength. Measured on the radio, twice: exactly the first three pieces of 15 ms. So these are silent, and longer only while a piece still has a large constant part (a low voice alone has up to a quarter of its height in 15 ms, the knock more than half), at most 0.3 s, then up within a piece */
        int sum=0,top=0; for(u32 i=0;i<120;i++){ int a=x[i]<0?-x[i]:x[i]; sum+=x[i]; if(a>top)top=a; }
        if(sum<0)sum=-sum; mic_calm=(sum<120*250 || sum<50*top) && top<30000?mic_calm+1:0; mic_wait=mic_calm && mic_wait<=17?0:mic_wait-1;
        if(mic_wait){ mic_seen[4]++; for(u32 i=0;i<120;i++)x[i]=0; }else for(int i=0;i<120;i++)x[i]=(int16_t)(x[i]*i/120);
    }
    return 1;
}
/* Loudness for a time, command 21: 64 pieces of 0.24 s. Each: mean square / 128, highest number | clipped ones << 16, sum. Ends by itself, the ring is emptied then */
enum { MIC_SPAN=64,MIC_PER=16 };
u32 mic_level[MIC_SPAN][3]; volatile u32 mic_level_n=MIC_SPAN; volatile u32 mic_now,mic_best,mic_high; u32 mic_start[32];      /* highest number of each of the first 32 pieces of 15 ms: how long the knock of switching on lasts */ static u8 mic_on;  static uint64_t mic_power; static u32 mic_top,mic_clip,mic_k,mic_first; static int mic_sum;
static void mic_look(void){                             /* in the interrupt */
    int16_t x[120]; if(mic_level_n>=MIC_SPAN || !mic_take(x))return;
    for(u32 i=0;i<120;i++){ int v=x[i],a=v<0?-v:v; mic_power+=(u32)(v*v); mic_sum+=v; if((u32)a>mic_top)mic_top=(u32)a; mic_clip+=a>32700; }
    u32 most=0; for(u32 i=0;i<120;i++){ int a=x[i]<0?-x[i]:x[i]; if((u32)a>most)most=(u32)a; } u32 past=mic_level_n*MIC_PER+mic_k; if(past<32 && mic_first)mic_start[past]=most;
    if(mic_first)mic_now=0; else { mic_now=mic_now*7/8; if(most>mic_now)mic_now=most; if(most>mic_high)mic_high=most; }
    if(++mic_k<MIC_PER)return;
    u32 *o=mic_level[mic_level_n]; o[0]=mic_power>>39?~0u:(u32)(mic_power>>7); o[1]=mic_top|mic_clip<<16; o[2]=(u32)mic_sum; mic_power=0; mic_top=mic_clip=mic_k=0; mic_sum=0; if(mic_first)mic_first--; else if(o[0]>mic_best)mic_best=o[0]; mic_level_n=mic_on && mic_level_n==MIC_SPAN-1?0:mic_level_n+1;
}
FAR void mic_measure(int step,int step2){
    if(mic_meter || mic_use)return;
    for(u32 i=0;i<MIC_SPAN;i++)mic_level[i][0]=mic_level[i][1]=mic_level[i][2]=0;
    mic_seen[1]=mic_seen[2]=mic_seen[3]=0; if(step>=0){ mic_step=(u8)(step&15); mic_step2=(u8)(step2&15); } mic_use=1; int ok=mic_open(); mic_use=0; if(!ok)return;
    mic_fresh(); mic_power=0; mic_top=mic_clip=mic_k=0; mic_sum=0; mic_level_n=0; mic_first=2; mic_now=mic_best=mic_high=0; mic_meter=1;
}
/* while a key is held: the same without an end. The first half second holds the knock of switching on and does not count */
FAR void mic_live(int on){ if(on){ if(!mic_meter){ mic_on=1; mic_measure(-1,0); if(!mic_meter)mic_on=0; } }else if(mic_on){ mic_on=0; mic_level_n=MIC_SPAN; mic_measured(); } }
FAR void mic_measured(void){                                /* the main loop */
    if(!mic_meter || mic_level_n<MIC_SPAN)return;
    mic_close(); mic_meter=0; for(u32 i=0;i<120;i++)W(REC_RING+4*i)=0;
}
/* asked everywhere where the program waits. The half that has just been played is written anew; both reported at once: we were more than 15 ms late */
void sound_turn(void){
    if(mic_meter)mic_look();
    if(rec_mic){ int16_t mx[120]; if(mic_take(mx))rec_feed_mic(mx,rf_hz); }
    static u32 last; if(!sound_state)return;
    u32 now=TICKS,s=CH(4)&0x300; if(live[L_PLAYED]>4 && now-last>live[L_STALL])live[L_STALL]=now-last; last=now;
    if(!s)return;
    CH(0x18)=s; if(s==0x300){ live[L_LATE]++; fill(CH(0x1c)-(RING&0x1fffffff)<PART?1:0); return; }
    fill(s==0x200?0:1);
}
/* asked for by the compiler */
__attribute__((optimize("no-tree-loop-distribute-patterns"))) void *memset(void *d,int v,__SIZE_TYPE__ n){ u8 *p=d; while(n--)*p++=(u8)v; return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns"))) void *memcpy(void *d,const void *s,__SIZE_TYPE__ n){ u8 *p=d; const u8 *q_=s; while(n--)*p++=*q_++; return d; }
