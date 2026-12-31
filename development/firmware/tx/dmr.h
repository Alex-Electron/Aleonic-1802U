/* Sending finished bursts of DMR. Part of core.c, only with OWN_TX (emulator). Order of 880b01e0, 81e87238, 81e8c824: DMR-TX.md.
   The second processor asks for a burst every 60 ms and says 80 when it has taken it; it opens and shuts chain and amplifier for every burst by itself. So it gets the pin (MB+AC), but only from here to the end of the message.
   tx_guard(), every 2 ms: a pin that stays up for 40 ms (Night's program: 29.6), or 0.3 s without a burst taken, ends everything */
#define PIN_NONE 0x10013u
#define PIN_ITS  0x20013u                        /* 2 = high while sending, GPIO19 */
static void its_pins(int on){ MB(0xac)=on?PIN_ITS:PIN_NONE; MB(0xb0)=on?0x2000cu:0x1000cu; }      /* GPIO12 beside GPIO19, as in Night */
/* Over a repeater (Night: 880e0000, 880dffc8, 880dfb60, 880a6b10): it must be heard first, because the second processor sends in the rhythm of its slots; MB+125 says that it follows them.
   Not heard: two short bursts wake it, up to three times. What is to be sent waits meanwhile and the receiver is on */
enum { RELAY_NO,RELAY_WAIT,RELAY_CALL,RELAY_LOST }; static u8 relay_slot=1,relay_calls,relay_talk; volatile u8 relay; static u32 relay_t,relay_for; static u8 relay_b[2][33]; u32 relay_seen[4];      /* waited, called, lost, TICKS until it was heard */
extern void app_no_relay(void);
static void relay_end(void){ if(relay==RELAY_WAIT){ if(relay_talk)rec_tx_end(); relay=RELAY_NO; tx_load(0,0); if(!relay_talk)text_end=3; } }      /* somebody tunes meanwhile */
enum { TEXT_NONE,TEXT_SENT,TEXT_REFUSED,TEXT_BROKEN };
static const u8 (*text_b)[33]; static u32 text_n,text_at,text_back,text_kind; volatile u8 tx_text; u8 text_end; u32 text_seen[4];      /* begun, bursts taken, ended, longest wait for 80 */
static void dmr_give(const u8 *b,int last){
    u8 raw[52]; for(u32 i=0;i<52;i++)raw[i]=i<33?b[i]:0;
    volatile u8 *tag=raw+46; /* Keep byte stores at offset 2 mod 4. */
    tag[0]=0x7f; tag[1]='B'; tag[2]='E'; tag[3]='R';
    for(u32 i=0;i<50;i++)MB8(0x2aa+i)=raw[i];
    if(last)MB8(0x2dc)=1;
    MB(0x24c)=MB(0x24c)|2; KICK=1; /* notify the BCPU like the stock burst producer */
}
static void text_burst(void){ const u8 *b=text_b[text_at]; dmr_give(b,++text_at==text_n); }
static u32 talk_took; static u8 talk_ended;
static void text_shut(int again){
    its_pins(0); GPIO_CLR=TX_PINS; talk_ended=4; relay=RELAY_NO;
    /* a burst that has been taken keeps the chain up until 40 ms after its sign, amplifier or not. watch() would take that for a mistake: so no further one, and wait for its end */
    u32 s=irq_off(),t=TICKS,took=tx_text==2?talk_took:tx_alive; MB(0x24c)=MB(0x24c)&~2u; events(); if(reasons&0x80)took=t; irq_back(s);
    while(TICKS-t<1640 && (TICKS-took<740 || (TANA(0xb0)&0x10)))feed();
    if(TANA(0xb0)&0x10){ tx_kill(0xc07403u); return; }
    core_state=CORE_DMR; core_quiet(); GPIO_CLR=TX_PINS; tx_on=0; tx_text=0; if(!tx_home)tx_pin=tx_strong=0; probe_close(); rec_tx_end(); tx_load(0,0); if(again)core_dmr(text_back,text_kind);
}
/* everything up to the first burst */
static int dmr_open(u32 hz,u32 power,int repeater,int allowed){
    u32 ramp,amp,seen; int heard=MB8(0x125)==1;
    if(!allowed || tx_on || relay || core_state!=CORE_DMR || live[L_FAULT] || !tx_zero_ok || hz<200000000u || hz>550000000u || !tune_power(hz,power,&ramp,&amp)){ tx_seen[3]++; return 0; }
    if(!supply_ok())return 0;
    if(!clock_running()){ tx_seen[3]++; fault(0xc07410u+clock_diag[4]); return 0; }
    text_back=rf_hz; text_kind=repeater!=0; seen=live[L_UNHEARD];
    core_quiet(); if(!tx_load(ramp,amp) || !core_dmr(repeater?text_back:hz,repeater) || live[L_UNHEARD]!=seen){ core_quiet(); tx_load(0,0); core_dmr(text_back,text_kind); tx_seen[3]++; return 0; }
    MB(0xbc)=(u32)tx_early&0xffff; MB(0xc0)=(u32)-tx_early&0xffff; MB(0xc4)=tx_bits; if(repeater){ tune_away(hz); relay_for=heard?8192:3277; } return 1;
}
static void text_go(void){ u32 s=irq_off(); reasons=0; tx_alive=tx_since=TICKS; tx_text=1; tx_on=1; core_state=CORE_DTX; its_pins(tx_pin); text_burst(); irq_back(s); }
/* the caller says before every order: slot, own number, colour code */
void tx_relay(int slot,u32 from,int cc){ if(relay || tx_on)return; relay_slot=(u8)slot; for(int i=0;i<2;i++)air_wake(relay_b[i],from,cc); }
static void relay_wait(int talk){ MB8(0x101)=relay_slot; relay=RELAY_WAIT; relay_calls=0; relay_talk=(u8)talk; relay_t=TICKS; relay_seen[0]++; }
/* n finished bursts of 33 bytes, which must stay where they are until text_end is set */
int tx_send(const u8 (*b)[33],u32 n,u32 hz,u32 power,int repeater,int allowed){
    text_end=TEXT_REFUSED; if(!n || n>64 || !dmr_open(hz,power,repeater,allowed))return 0;
    text_b=b; text_n=n; text_at=0; text_end=TEXT_NONE;
    if(repeater)relay_wait(0); else text_go();
    text_seen[0]++; return 1;
}
/* A call with speech. All of it runs in the interrupt of the sound port, every 15 ms, so a picture being drawn does not break it: sound -> coder (9 ms for each 20 ms) -> three frames wait for their burst -> the second processor.
   Order: two bursts that announce the call, superframes of six, the last one filled with silence, the burst that ends it. The main loop only shows that it is alive (tx_alive); without it tx_guard shuts everything after 0.3 s */
enum { TALK_HEADS=2,TALK_WAIT=4,TALK_TAIL=3 };        /* TAIL: frames after the key is let go; the coder is 47 ms late */
static u8 talk_head[33],talk_last[33],talk_q[TALK_WAIT][27]; static u32 talk_in,talk_out,talk_n,talk_heads,talk_frame,talk_have,talk_up,talk_tail,talk_played,talk_sf; static AirCall talk_call,talk_ta[3]; static int talk_cc,talk_ta_n; static int16_t talk_x[280]; static u32 talk_first;
u32 talk_seen[8];                                /* calls, bursts taken, ended, bursts of speech, silence put in while speaking, frames thrown away, longest wait for 80, most that waited */
static const u8 talk_none[27]={0xb9,0xe8,0x81,0x52,0x61,0x73,0x00,0x2a,0x6b,0xb9,0xe8,0x81,0x52,0x61,0x73,0x00,0x2a,0x6b,0xb9,0xe8,0x81,0x52,0x61,0x73,0x00,0x2a,0x6b};      /* silence, as the decoder knows it */
static void talk_hand(void){
    static u8 b[33]; talk_took=TICKS;
    if(talk_heads<TALK_HEADS || (!rec_tx_active && talk_seen[3]==talk_first && talk_in==talk_out && !talk_ended)){ talk_heads++; dmr_give(talk_head,0); return; }
    if(talk_in==talk_out && talk_ended && !talk_n){ dmr_give(talk_last,1); talk_ended=2; return; }
    const u8 *s=talk_none; static u8 tx_rb[27];
    if(rec_tx_active && !talk_ended){ if(!rec_tx_valid()){talk_ended=1;} else if(rec_tx_pull_ambe(tx_rb))s=tx_rb; else { s=tx_rb; talk_tail=1; talk_ended=1; } }
    else if(talk_in!=talk_out)s=talk_q[talk_out++%TALK_WAIT]; else if(!talk_ended)talk_seen[4]++;
    const AirCall *lc=&talk_call;
    if(talk_ta_n){ u32 slot=talk_sf%(u32)(1+talk_ta_n); if(slot)lc=&talk_ta[slot-1]; }
    air_voice(b,s,lc,(int)talk_n,talk_cc,1); if(talk_n==5){ talk_n=0; talk_sf++; } else talk_n++; talk_seen[3]++; dmr_give(b,0);
}
/* Latch once, before the first burst. Only direct manual mic calls get extra time. */
enum { TALK_SHORT_SEC=3, TALK_DIRECT_SEC=30, TALK_DRAIN_SEC=2 };
static u32 talk_seconds=TALK_SHORT_SEC;
static void __attribute__((noinline)) talk_set_limit(int repeater){
    int manual=!repeater && !rec_tx_active && !rec_parrot_tx && !self_for && !(GPIO_IN&2) && mic_use;
    u32 seconds=manual?TALK_DIRECT_SEC:TALK_SHORT_SEC;
    talk_seconds=tx_longest && tx_longest<seconds?tx_longest:seconds;
}
static void talk_sound(void){                    /* 120 values more */
    talk_up=tx_key()?0:talk_up+1; int over=talk_up>1 || TICKS-tx_since>talk_seconds*SECOND_;
    if(rec_tx_active){ if(over)talk_ended=1; return; }
    if(over && !talk_tail)talk_tail=TALK_TAIL+1;
    talk_source(talk_x+talk_have,talk_tail!=0);
    talk_have+=120; if(talk_have<160)return;
    static u8 speech[27]; coder_next(talk_x,speech+9*talk_frame); talk_have-=160; for(u32 i=0;i<talk_have;i++)talk_x[i]=talk_x[i+160];
    if(talk_tail>1)talk_tail--;
    if(++talk_frame<3)return;
    talk_frame=0; rec_feed_tx_dmr(speech,rf_hz,0); if(talk_in-talk_out>=TALK_WAIT)talk_seen[5]+=3; else { u8 *d=talk_q[talk_in%TALK_WAIT]; for(u32 i=0;i<27;i++)d[i]=speech[i]; talk_in++; if(talk_in-talk_out>talk_seen[7])talk_seen[7]=talk_in-talk_out; }
    if(talk_tail==1)talk_ended=1;
}
static void talk_piece(void){                    /* out of core_take, in the interrupt */
    events();
    /* Burst requests can precede the next audio tick or arrive without it. */
    if(rec_tx_session && !talk_ended &&
       (!tx_key() || live[L_FAULT] || TICKS-tx_since>talk_seconds*SECOND_))
        talk_ended=1;
    if(reasons&0x80){ reasons&=~0x80u; u32 w=TICKS-talk_took; if(w>talk_seen[6])talk_seen[6]=w; talk_seen[1]++; if(talk_ended<2)talk_hand(); else { talk_took=TICKS; talk_ended=3; } }
    u32 p=live[L_PLAYED]; if(p!=talk_played && !talk_ended){ talk_played=p; talk_sound(); }
}
static void talk_go(void){ u32 s=irq_off(); mic_fresh(); reasons=0; tx_alive=tx_since=TICKS; talk_played=live[L_PLAYED]; tx_text=2; tx_on=1; core_state=CORE_DTX; its_pins(tx_pin); talk_hand(); irq_back(s); talk_seen[0]++; }
/* call: 9 bytes, who to whom. Goes on until the key is let go */
int tx_talk(const u8 call[9],int cc,u32 hz,u32 power,int repeater){
    u8 full[12]; if(rec_tx_session || rec_parrot_tx || (rec_tx_arm && (self_for || (GPIO_IN&2) || !rec_tx_valid())))return 0;
    if(core_state!=CORE_DMR || tx_on || relay || live[L_FAULT])return 0;
    rec_before_dmr_voice(millis());
    if(!tx_key() || !dmr_open(hz,power,repeater,1))return 0;
    rec_tx_begin(); talk_set_limit(repeater); if(!rec_tx_active)mic_open();
    air_full(full,call,AIR_HEAD); air_data(talk_head,full,cc,AIR_HEAD,1); air_full(full,call,AIR_END); air_data(talk_last,full,cc,AIR_END,1); air_call(&talk_call,call); talk_cc=cc; coder_start();
    if(alias_tx && ta_text[0])air_ta(talk_ta,ta_text,&talk_ta_n); else talk_ta_n=0; talk_sf=0;
    talk_in=talk_out=talk_n=talk_heads=talk_frame=talk_have=talk_up=talk_tail=0; talk_ended=0; talk_first=talk_seen[3];
    /* Retuning and codec setup take time. Drop the prepared call before
       the first burst if the key went up or a peripheral reported a fault. */
    if(!tx_key() || live[L_FAULT]){
        rec_tx_end(); core_quiet(); tx_load(0,0);
        if(!live[L_FAULT])core_dmr(text_back,text_kind);
        return 0;
    }
    if(repeater)relay_wait(1); else talk_go();
    return 1;
}
/* the main loop. The next burst has to be there 60 ms after the sign */
static void __attribute__((noinline)) text_step(void){
    if(!tx_text)return;
    if(tx_text==2){ if(core_state!=CORE_DTX || live[L_FAULT])return; tx_alive=TICKS; if(talk_ended==3 && !MB8(0x10c)){ text_shut(1); talk_seen[2]++; } return; }
    if(live[L_FAULT] || core_state!=CORE_DTX){ text_end=TEXT_BROKEN; return; }
    u32 s=irq_off(),took=reasons&0x80; reasons&=~0x80u; if(took){ u32 w=TICKS-tx_alive; if(w>text_seen[3])text_seen[3]=w; tx_alive=TICKS; text_seen[1]++; if(text_at<text_n)text_burst(); else text_b=0; } irq_back(s);
    if(!text_b && !MB8(0x10c)){ text_shut(1); text_seen[2]++; text_end=TEXT_SENT; }
}
/* the main loop, while a repeater is waited for */
static FAR void relay_step(void){
    static const u8 (*b)[33]; static u32 n; u32 now=TICKS;
    if(relay==RELAY_CALL){                       /* the two bursts are out; the second processor listens again by itself */
        u32 s=irq_off(); /* tx_guard may already have reset the processor */
        if(live[L_FAULT] || core_state!=CORE_DTX || !tx_on){
            relay=RELAY_NO;
            irq_back(s);
            if(tx_on)tx_kill(0xc07407u);
            else if(relay_talk)rec_tx_end();
            if(!relay_talk)text_end=TEXT_BROKEN;
            return;
        }
        if(reasons&0x80){ reasons&=~0x80u; tx_alive=now; if(text_at<text_n)text_burst(); else text_b=0; }
        if(!text_b && !MB8(0x10c)){ its_pins(0); GPIO_CLR=TX_PINS; MB8(0x2dc)=0; tx_on=0; tx_text=0; core_state=CORE_DMR; text_b=b; text_n=n; text_at=0; relay=RELAY_WAIT; relay_t=now; relay_for=9830; }      /* 0.6 s */
        irq_back(s); return;
    }
    if(core_state!=CORE_DMR){
        relay=RELAY_NO;
        if(relay_talk)rec_tx_end(); else text_end=TEXT_BROKEN;
        return;
    }
    if(live[L_FAULT]){ core_quiet(); return; }
    if(relay_talk && GPIO_IN&2){ core_quiet(); core_dmr(text_back,text_kind); return; }      /* let go before it began */
    if(MB8(0x125)==1){ relay=RELAY_NO; relay_seen[3]=now-relay_t; if(relay_talk){ talk_go(); sound_ready(); } else text_go(); return; }
    if(now-relay_t<relay_for)return;
    if(relay_calls++==3){ core_quiet(); core_dmr(text_back,text_kind); relay_seen[2]++; app_no_relay(); return; }
    b=text_b; n=text_n; text_b=(const u8(*)[33])relay_b; text_n=2; text_at=0; relay=RELAY_CALL; relay_seen[1]++; text_go(); relay=RELAY_CALL;
}
static void text_guard(void){
    static u32 low; u32 now=TICKS; if(!(GPIO_IN&AMPLIFIER))low=now;
    if(tx_text==2 && now-tx_since>(talk_seconds+TALK_DRAIN_SEC)*SECOND_){tx_kill(0xc07404u);return;}
    if(probe_active && now-tx_since>3*SECOND_){tx_kill(0xc07404u);return;}
    u32 why=now-low>737?1:now-tx_alive>5500?(tx_text==2?5:2):(tx_text==2 && now-talk_took>5500)?6:0;
    if(why){
        clock_diag[5]=QCOUNT; clock_diag[6]=MB(0x24c); clock_diag[7]=MB8(0x10c);
        tx_kill(0xc07400u|why);
    }
}

#include "../probe_audio.h"
FAR void probe_call(const u8 call[9]){
    extern u8 probe_frames[39][33]; u8 (*frames)[33]=probe_frames; u8 full[12]; AirCall lc;
    air_full(full,call,AIR_HEAD);
    for(int i=0;i<2;i++)air_data(frames[i],full,1,AIR_HEAD,1);
    air_call(&lc,call);
    for(int i=0;i<36;i++)air_voice(frames[i+2],probe_audio+i*27,&lc,i%6,1,1);
    air_full(full,call,AIR_END); air_data(frames[38],full,1,AIR_END,1);
    probe_active=1;
    if(!tx_send(frames,39,433125000u,132,0,1))probe_close();
}
