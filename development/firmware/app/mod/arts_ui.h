#include "arts.h"
extern int css_current(u32);
extern volatile u8 css_monitor;
extern void sound_ready(void);
static struct arts_state arts;
static u8 arts_on,arts_beep,arts_notes,arts_send,arts_fast;
static u32 arts_txcode;
#ifdef OWN_TX
extern int arts_start(u32,u32,u32,u32);
extern int css_idle(u32);
#endif
static u32 arts_due,arts_channel,arts_freq,arts_code;
static int arts_available(void){return free_tune || (nchan && cur_ch()<SPARE);}
static int arts_valid(u32 tone){
    if((tone>>14)<2)return 0;
    for(u32 i=0;i<COUNT(dcs);i++)if((tone&0x3fff)==dcs[i])return 1;
    return 0;
}
static void arts_reset(void){arts=(struct arts_state){0};arts_notes=0;}
/* Indexed by actual memory number, never by position in a zone.
 * The extra byte belongs to VFO. TX authorization lives only in RAM. */
static u8 arts_profiles[SPARE+1];
static u32 arts_key(void){return free_tune?SPARE:nchan?cur_ch():SPARE+1;}
static void arts_store(void){
    if(arts_channel<=SPARE)arts_profiles[arts_channel]=(u8)(arts_on|arts_send<<1|arts_fast<<2|arts_beep<<3);
}
static inline __attribute__((always_inline)) void arts_move(u32 dst,u32 src){
    if(dst>=SPARE || src>=SPARE)return;
    arts_profiles[dst]=arts_profiles[src];arts_profiles[src]=0;
    if(arts_channel==dst || arts_channel==src){arts_channel=SPARE+1;arts_reset();}
}
static void arts_select(void){
    u32 key=arts_key();
    u8 flags=key<=SPARE?arts_profiles[key]:0;
    if(key!=arts_channel){
        arts_reset();arts_channel=key;
        arts_on=flags&1;arts_send=(flags>>1)&1;
        arts_fast=(flags>>2)&1;arts_beep=(flags>>3)&1;
        dirty=1;
    }
    if(!arts_available())return;
    u32 hz=MEM32(rec_now()+4),rx=tone_at(rec_now()+0x1c),tx=app_send_tone();
    if(hz!=arts_freq || rx!=arts_code || tx!=arts_txcode){
        arts_reset();arts_freq=hz;arts_code=rx;arts_txcode=tx;
    }
}
static const char *arts_pause(void){
    if(!arts_available() || type_now()!=1 || (free_tune && vfo_am))return "FM ONLY";
    if(lent || scan.state!=SCAN_OFF || sp || rev || monitoring() || due || untuned || bench)return "HOLD";
    if(arts_on && !arts_valid(arts_code))return "RX DCS";
    if(arts_send && !arts_valid(arts_txcode))return "TX DCS";
    if(arts_send && arts_freq!=app_send_hz())return "SIMPLEX";
    if(arts_send && !app_may_send())return "TX OFF";
    return 0;
}
static inline __attribute__((always_inline)) u32 arts_pixels(u32 ms){
    if(!arts_send || !arts.active || arts_pause())return 0;
    u32 elapsed=ms-arts.last_slot,period=arts_fast?25000:55000;
    return elapsed>=period?160:elapsed*160/period;
}
__attribute__((noinline)) static void arts_update(u32 ms){
    arts_select();
    if(!arts_on && !arts_send)return;
    if(arts_pause()){arts_reset();return;}
    int key=ptt_down();
    struct arts_config cfg={arts_channel,120000,arts_fast?25:55,
        arts_send?(arts_on?ARTS_TRX:ARTS_TX):ARTS_RX,arts_beep};
    struct arts_input in={true,false,key,false,false,css_current(rec_now())};
#ifdef OWN_TX
    in.busy=!css_idle(rec_now());
    in.tx_permitted=arts_send && page==HOME && !key && app_may_send() &&
        arts_valid(arts_txcode) && arts_freq==app_send_hz();
#endif
    struct arts_event e=arts_step(&arts,cfg,in,ms);
#ifdef OWN_TX
    if(e.beacon_due)arts_start(rec_now(),arts_freq,arts_txcode,app_send_power());
#endif
    if(e.alert!=SILENT){
        int loss=e.alert==LOST;
        if(e.alert!=ROUTINE)say_note(loss?"ARTS OUT":"ARTS IN",tone_name(arts_code),0,1800);
        arts_notes=loss?3:e.alert==CONTACT?2:1;
        arts_due=ms;
    }
    if(key)arts_notes=0;
    if(arts_notes && (int32_t)(ms-arts_due)>=0){sound_ready();arts_notes--;arts_due=ms+160;}
}
__attribute__((noinline)) static void arts_toggle(u32 which){
    arts_select();
    if(!arts_available())return;
    if(which==2)arts_beep^=1;
    else if(which==4)arts_fast^=1;
    else if(which==3){
        if(!arts_send && (type_now()!=1 || lent || !arts_valid(arts_txcode) ||
           !app_may_send() || arts_freq!=app_send_hz() || (arts_on && !arts_valid(arts_code)))){
            say_note("ARTS TX","Simplex + DCS",0,1600);return;
        }
        arts_send^=1;arts_reset();
        say_note("ARTS TX",arts_send?"Auto beacon ON":"OFF",0,1800);
    }else if(which==1){arts_on^=1;arts_reset();}
    arts_store();dirty=1;
}
