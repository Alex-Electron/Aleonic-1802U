/* Included by bridge.c. Match only the selected code in the interrupt.
 * Leave the 50-way frequency search in sub_service. */
#include "select15.h"
#include "preroll16.h"
static PreVoice history;
static volatile u8 pre_smart;
static u32 pre_stamp;
static Gate css;
static volatile u32 css_record, css_selected, css_stamp;
volatile u32 css_match;
static volatile u32 idle_tick,idle_count;
volatile u8 css_monitor;
volatile u32 css_activity;
__attribute__((noinline)) static void css_tune(u32 rec){
    u32 s=irq_off();
    idle_count=0;
    pre_smart=0;pre_clear(&history);css_record=rec;
    css_selected=rec?((MEM8(rec+0x1e)&3u)<<14)|(MEM16(rec+0x1c)&0x3fffu):0;
    if(!(css_selected>>14))css_selected=0;
    css.valid=false;
    css_match=0;
    generation++;
    irq_back(s);
}
int sub_take(int carrier){
    /* Count even a rejected second burst during the recorder close delay. */
    static u8 previous_carrier;
    u32 tick=TICKS;
    /* A stale producer invalidates a one-shot even if the carrier
       stayed high or the first fresh sample reports its end. */
    if(previous_carrier ? tick-pre_stamp>SECOND_/25 : carrier)rec_carriers++;
    previous_carrier=!!carrier;
    pre_stamp=tick;
    if(!carrier && !digital && !rf_am && !sound_shut && !css_monitor &&
       !MEM8(MB+0x1f) && !MEM32(MB+0x80) && core_state==CORE_RX){
        u32 elapsed=tick-idle_tick;
        if(!idle_count || elapsed>SECOND_/25)idle_count=1;
        else if(elapsed>=SECOND_/100 && idle_count<16)idle_count++;
        idle_tick=tick;
    }else {idle_count=0;css_activity++;}
    if(!carrier || digital || rf_am){
        if(css.valid || css_match){css.valid=false;css_match=0;}
        generation++;
        return 0;
    }
    sub_post();
    if(css_monitor && css_selected>=0x8000)parrot_veto=1;
    if(!css_selected || css_monitor){
        css.valid=false;
        css_match=0;
        return 1;
    }
    u32 t=TICKS;
    if(t-css_stamp>SECOND_/25)css.valid=false;
    u8 bits[60];
    u32 j=(posted-1)&7,a=signs[j][0],b=signs[j][1];
    for(u32 k=0;k<30;k++){bits[k]=(a>>k)&1;bits[k+30]=(b>>k)&1;}
    if(css_selected>>14==1)pre_check(&history,css_selected&0x3fff,bits);
    int ok=gate_block(&css,generation,posted,(u16)css_selected,true,bits);
    if(css_selected>=0x8000 && parrot_veto!=1)parrot_veto=reply_bad(&css);
    css_stamp=t;
    css_match=ok;
    return ok;
}
int css_current(u32 record){
    return record==css_record && css_match && TICKS-css_stamp<=SECOND_/25 &&
        !css_monitor && !digital && !rf_am && core_state==CORE_RX &&
        MEM8(MB+0x1f) && !MEM32(MB+0x80) && !sound_shut;
}
int css_idle(u32 record){
    return !history.count && idle_count>=16 && TICKS-idle_tick<=SECOND_/25 && record && record==css_record && !digital && !rf_am && !css_monitor &&
           !sound_shut && !MEM8(MB+0x1f) && !MEM32(MB+0x80);
}
void css_audio(const volatile u32 *pcm,int carrier){
    int allowed=!rf_am && !digital && !sound_shut && !rec_mic && !MEM32(MB+0x80);
    if(!allowed || css_monitor || (carrier && history.state==PRE_TAIL) || TICKS-pre_stamp>SECOND_/25)pre_clear(&history);
    int match=sub_take(carrier);
    if(!allowed){sound_push(pcm,0);return;}
    /* MON admits real FM PCM independently of a squelch flicker.
       sub_take still sees the modem flag. Never invent a carrier, a
       matching tone, a recording, or a reply. */
    if(css_monitor){sound_push(pcm,carrier?1:3);return;}
    const volatile u32 *out=pre_smart && !css_selected && app_smart_fm()
        ?pre_fm(&history,pcm,carrier):pre_voice(&history,pcm,css_selected>>14,
                                     carrier,match,!MEM8(MB+0x1f));
    /* -1 permits one already admitted block at a clean carrier end.
       A code mismatch or a forced mute always cuts immediately. */
    int end=!carrier && !MEM8(MB+0x1f);
    /* -2 discards pending PCM immediately. PARROT remains inhibited
       until reply_bad confirms a DCS end tone on this same carrier. */
    int pending=carrier && !match && css_selected>=0x8000 && parrot_veto==2;
    sound_push(out?out:pcm,out?1:end?-1:pending?-2:0);
}
void css_flush(void){
    pre_clear(&history);css_match=0;css.valid=false;idle_count=0;generation++;
}
