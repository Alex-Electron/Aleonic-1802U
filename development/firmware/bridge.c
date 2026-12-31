/* What the screens of Aleonic ask of the radio, answered by our own receiver (core.c, radio.c, sound.c). FM is complete, DMR is only tuned to and stays silent; nothing here can transmit */
#include "sms.h"
#include "own.h"
#include "app/mod/radio.h"
#include "app/mod/app.h"
#include "app/mod/dmr.h"
#include "app/mod/lab.h"
#include "app/mod/link.h"
#include "app/mod/keep.h"
#include "app/mod/fast.h"
#include "app/mod/sub_ifc.h"
#include "rec.h"
u32 app_ctx[64],lab_mem[LAB_WORDS],bench_tone; volatile u8 bench; volatile u32 afc_home;
u8 tx_state=TX_BLOCKED,squelch=255,radio_why,ptt_all,alias_tx; char ta_text[17]; u16 tx_contact; u32 radio_stat[6];
Slots dmr; u8 dmr_rx,dmr_level=1,dmr_state; static u8 dmr_own=1;
/* One consistent report, including alias fragments, across IRQ updates. */
void heard_stamps(u32 at[2]){
    u32 irq=irq_off();
    at[0]=dmr.heard[0].numbers_at;
    at[1]=dmr.heard[1].numbers_at;
    irq_back(irq);
}
int heard_snapshot(unsigned i,Heard *out){
    if(i>1)return 0;
    u32 irq=irq_off();
    int valid=(dmr.heard[i].known&7)==3 && slots_voice(&dmr,i+1);
    if(valid)*out=dmr.heard[i];
    irq_back(irq);
    return valid;
}

static const u8 sq_level[10]={0,2,4,6,7,8,10,12,14,16};
static u8 lifted,digital; static u32 fresh_from;
static void level(void){ u8 l=(lifted || rf_am)?0:squelch<10?sq_level[squelch]:7; if(MEM8(MB+0x0b)!=l)MEM8(MB+0x0b)=l; }
u32 rec_hz(u32 ch){ return MEM32(CH_REC(ch)+4); }
int rec_type(u32 ch){ if(ch>=CHANNELS)return 0; u32 t=MEM8(CH_REC(ch)+2),f=rec_hz(ch); return (t==1 || t==3) && f>=100000000 && f<=1000000000?(int)t:0; }
int may_send(u32 f){
    static const u32 bands[][2]={{430000000,440000000},{446000000,446200000},{462550000,462725000},{467550000,467725000}};
    if(ptt_all)return 1; for(u32 i=0;i<4;i++)if(f>=bands[i][0] && f<=bands[i][1])return 1; return 0;
}
#ifdef OWN_TX
int tx_key(void); int ptt_down(void){ return tx_key(); }
#else
int ptt_down(void){ return !(GPIO_IN&2); }
#endif
int tx_allowed(u32 ch){ (void)ch; return 0; }
#ifdef OWN_TX
int radio_transmitting(void){ return tx_on || relay; } int radio_calling(void){ return relay; } u8 mic_try; void mic_follow(void){} u32 radio_sent_for(void){ return tx_on && !relay?(TICKS-tx_since)/SECOND_:0; }
static u32 sending_to; u32 radio_sending_to(void){ return digital?sending_to:0; }
int radio_voice(void){ int v=relay?0:tx_peak(),n=0; for(;v>40 && n<38;n++)v=v*5/6; return n; }      /* 1.6 dB a bar, the highest is full strength */
#else
/* Trying the microphone, only after command 22: while PTT is held the screen shows how loud it is; nothing is sent, no sound is kept. The numbers stay for 60 s */
u8 mic_try; static u8 mic_shown; static u32 mic_since;
void mic_follow(void){
    static u32 up,down; int key=!(GPIO_IN&2); u32 t=TICKS; if(key)up=t; else down=t; if(!mic_try && !mic_shown)return;
    if(mic_try && key && t-down>400 && mic_shown!=1){ mic_live(1); mic_shown=1; mic_since=t; }
    if(mic_shown==1 && t-up>400){ mic_live(0); mic_shown=2; mic_since=t; }
    if(mic_shown==1 && t-mic_since>60*SECOND_)mic_live(0);
    if(mic_shown==2 && t-mic_since>60*SECOND_)mic_shown=0;
}
int radio_transmitting(void){ return mic_shown; } int radio_calling(void){ return 0; } int radio_voice(void){ int v=mic_shown==1?(int)mic_now:0,n=0; for(;v>40 && n<38;n++)v=v*5/6; return n; } u32 radio_sending_to(void){ return 0; } u32 radio_sent_for(void){ return 0; }
#endif
int radio_idle(void){ return 1; }
int bench_start(u32 rx,u32 tx,u32 power,u32 apc){ (void)rx; (void)tx; (void)power; (void)apc; radio_why=WHY_BLOCK; return 0; }
void bench_cancel(void){}
int bench_dmr_ptt(void){ return 0; }
void radio_night(int on){ (void)on; }
void radio_init(void){ level(); }
int radio_handover(u32 ch){ (void)ch; return 1; }
int radio_lift(int on){ if(on>=0 && (!on || !digital))lifted=(u8)on; level(); return lifted; }
int squelch_open(void){ return !squelch || lifted; }
static volatile u8 calling; static u8 direct_now; static u32 contact_now,contact_one,lost_sync; volatile u32 dmr_seen[8]; u8 dmr_log[64][32]; volatile u32 dmr_logged; u8 dmr_data[32][52]; volatile u32 dmr_datas;
/* The second processor finds the sync word and then goes on for ever, in pure noise as well: whether it is right, and when it has to search again (order 8), is decided here.
   Trust: a checksum that is right, or a voice burst with the same colour code as the one before it. 1 burst or 2 repetitions lock; every report costs a point, a right one brings all of them back */
enum { LOST=20 }; static u8 doubt,twice,last_cc;
static u32 judge(const u8 *b,int voice,int good,int over){
    u32 sync=MEM32(MB+0x254); if(!(sync&3)){ doubt=twice=0; last_cc=255; return sync; }
    u32 cc=voice?b[9]>>3&15u:b[8]>>4,same=voice && b[8] && cc==last_cc; if(good || (voice && b[8]))last_cc=(u8)cc;
    twice=(u8)(same?twice<9?twice+1:9:voice && !b[8]?twice:0);
    if(good)doubt=0; else if(same)doubt=(u8)(doubt>4?doubt-4:0); else doubt++;
    if(over)doubt=LOST-6;                              /* a station itself has said goodbye: search again soon */
    if((good || twice>1) && !(sync&2)){ sync=(sync&~3u)|2; MEM32(MB+0x254)=sync; dmr_seen[5]++; }
    if(doubt>=LOST){ doubt=twice=0; last_cc=255; sync&=~3u; MEM32(MB+0x254)=sync; core_search(); dmr_seen[6]++; }
    return sync;
}
/* text messages, from the interrupt: the last eight */
static Sms sms[2]; SmsText sms_box[8]; volatile u32 sms_count; volatile u32 sms_odd;
/* sent again because nobody confirmed it: the same words from the same person within half a minute count once */
static int again(const SmsText *o){
    static u32 at; const SmsText *p=&sms_box[(sms_count-1)&7]; int same=sms_count && p->from==o->from && p->to==o->to && p->group==o->group && p->length==o->length; for(u32 i=0;same && i<o->length;i++)same=p->text[i]==o->text[i];
    u32 t=TICKS; same=same && t-at<30u*18500; at=t; return same;
}
static int mine(uint32_t kind,uint32_t to){ return to==0xffffff || (kind!=3 && to==contact_now); }
/* Only monitor RX uses this extra qualification. Preserve one complete
   direct-mode burst during the two-burst acquisition interval. */
static volatile u32 zone_voice_block;
/* A header alone can refresh zone_voice_block without starting speech. */
static u32 reply_block;
extern u8 voice_new;
/* Slot numbers 1 and 2 double as disjoint pending bits. */
static u8 zone_rx,first_slot,zone_slot;
static struct StartBurst { u32 block; u8 voice[27]; } pending_voice[2];
int radio_scan_id(PairCall *call,u8 seq,Heard *out){
    int slot=0;
    /* Snapshot the voice slot, not the most recently updated neighbouring slot. */
    u32 irq=irq_off();
    if(zone_rx && calling && zone_slot && seq==(u8)dmr_seen[4]){
        const Heard *h=&dmr.heard[zone_slot-1];
        if((h->known&7)==3 && h->lc_age<SLOT_LC_LIMIT){
            slot=zone_slot;
            if(out)*out=*h;
            else{call->to=h->to;call->from=h->from;call->kind=h->kind;}
        }
    }
    irq_back(irq);return slot;
}
void radio_pair_id(PairCall *call,u8 seq){radio_scan_id(call,seq,0);}
static void dmr_begin(u32 r){
    zone_rx=app_zone_rx();first_slot=zone_slot=0;
    u32 c=r?MEM16(r+0x0c):0,k=CPS+0x1024+(c-1)*0x18; sms_clear(sms); sms_clear(sms+1); doubt=twice=0; last_cc=255; contact_now=c && c<=1024 && MEM8(k+7)==0x80?MEM32(k+4)&0xffffff:0; contact_one=c && c<=1024 && MEM8(k+7)==0x40?MEM32(k+4)&0xffffff:0;      /* a group, or one person */
    direct_now=!r || MEM32(r+4)==MEM32(r+8); calling=0; voice_end(); lost_sync=0; slots_clear(&dmr); dmr.mine=mine; dmr.have=0; dmr.guard=0; dmr.all=dmr_rx!=RX_OWN;
    dmr.cc=r?MEM8(r+0x10)&15:1; dmr.listen=(u8)(dmr_rx==RX_ALL || !r?0:MEM8(r+0x11)==2?2:1); dmr_own=r && MEM8(r+0x11)==2?2:1; dmr.follow=1; dmr_state=2;
}
/* one burst, out of the interrupt of the sound port: at most 15 ms after it came, the next one is not there before 30 */
void dmr_burst(void){
    u8 b[52]; u32 i,sync,in;
    for(i=0;i<52;i+=4){ u32 v=MEM32(MB+0x278+i); b[i]=(u8)v; b[i+1]=(u8)(v>>8); b[i+2]=(u8)(v>>16); b[i+3]=(u8)(v>>24); }
    u32 at=(b[0]>>2&1u)+1,voice=b[7]==1,type=b[8]&15u,good=voice?b[0xa]==1 && b[0xb]==0:b[9]==0;
    /* A neighbour ending its call must not shorten our sync hold. */
    /* RX_ALL admits both slots until the monitor picks one. */
    int here=!dmr.listen || dmr.listen==at;
    int current=zone_slot==at;
    sync=judge(b,voice,good,direct_now && !voice && good && type==2 && (!calling || current)); in=(direct_now?0:IN_REPEATER)|(sync&2?IN_SYNC|IN_LOCK:0)|(calling?IN_CALL:0);
    u8 *l=dmr_log[dmr_logged++&63]; for(i=0;i<30;i++)l[i]=b[i]; l[30]=(u8)sync; l[31]=(u8)in;
    if(!voice && sync&2 && (type==6 || type==7 || type==8 || type==10)){
        /* Decode outside the live inbox, even when the ring is full.
           This is the single interrupt writer. Publish the count last. */
        static SmsText incoming;
        SmsText *o=&incoming; int r=sms_burst(&sms[at-1],(int)type,b+11,b[9],o); if(r==2)sms_odd++;
        if(r==1 && (dmr.all || (o->group?mine(0,o->to):o->to==(MEM32(0x82023fc8u)&0xffffff))) && !again(o)){
            o->slot=(u8)at;
            sms_box[sms_count&7]=*o;
            __asm__ volatile("":::"memory");
            sms_count++;
        }
    }
    if(!voice && sync&2 && (type==6 || type==7 || type==8 || type==10)){ for(i=0;i<52;i++)dmr_data[dmr_datas&31][i]=b[i]; dmr_datas++; }
    dmr_seen[0]++; if(sync&2){ dmr_seen[voice?2:1]++; if(!good)dmr_seen[3]++; }
    /* Expire the IRQ routing state too, before a fresh LC can arrive.
       Preserve slot policy and LC generation across reacquisition. */
    u32 block=MEM32(MB+0x138);
    if(block-zone_voice_block>168 && (calling | first_slot | dmr.offer)){
        /* Expiring a header without speech must preserve the remaining
           reply window, just as expiry by report count does. */
        u8 keep=dmr.offer?dmr.keep:0,last=dmr.last;
        calling=first_slot=0;in&=~IN_CALL;slots_clear(&dmr);
        if(keep){dmr.keep=keep;dmr.last=last;}
    }
    /* Idle or a short sync loss cancels pending audio, not the
       address timeout. Age each slot before parsing any fresh LC.
       While pending, the last accepted burst is the saved packet. */
    struct StartBurst *start=&pending_voice[at-1];
    u32 gap=block-start->block;
    Heard *prev=&dmr.heard[at-1];
    if(gap>168)prev->known=0;
    u32 from=prev->from,to=prev->to,known=prev->known,cc=prev->cc,kind=prev->kind,encrypted=!!prev->crypt;
    /* A silent modem cannot count down KEEP. Bound the repeater
       reply window from END, even before the first idle report. */
    if(!direct_now && !calling && block-reply_block>=40*12)
        dmr.slot=dmr.keep=0;
    slots_report(&dmr,b,in,dmr_own,dmr.cc);
    /* Direct reports select the reporting slot even on foreign idle.
       Keep the active decoder slot until the call closes. */
    if(direct_now && calling)dmr.slot=zone_slot;
    if(!(sync&2)){ first_slot=0; if(++lost_sync==5){calling=0;slots_clear(&dmr);} return; }
    lost_sync=0;
    if(!prev->lc_age){
        start->block=block;
        /* An accepted repeater header can reserve a slot before any
           voice. Bound that reservation even if reports stop entirely. */
        /* A new matching header can replace an active repeater call
           whose END was lost. Reserve it like a cold start, without
           reporting speech until the first voice burst arrives.
           slots_report flags a foreign active header with end. */
        if(!direct_now && calling && current && !voice && !dmr.end){
            calling=dmr.slot=dmr.offered=0;
            dmr.offer=at;
        }
        if(dmr.offer==at){
            /* Give a different addressed caller its own report window.
               Repeated headers from the same caller cannot extend it. */
            if(!dmr.all && !voice && from!=prev->from)dmr.offered=0;
            zone_voice_block=block;
        }
    }
    /* A terminator may arrive before the first voice burst. */
    if(!voice && good && type==2 && dmr.offer==at)dmr.offer=0;
    if(dmr.end){reply_block=block;dmr.end=calling=first_slot=0;return;}
    if((!here || (calling && !current)))return;
    const Heard *h=&dmr.heard[at-1];
    int pending=first_slot&at;
    first_slot&=~at;
    /* A fresh addressing header starts a new direct call even
       if the terminator was lost and the same station keys again.
       slots_report resets lc_age only for an accepted address. */
    if(!voice && good && (type==2 || (direct_now && type==1 && !h->lc_age))){
        if(calling)reply_block=block;
        calling=0;return;
    }
    /* A foreign LC on the reserved slot supersedes our silent
       header. Let the next matching header get a full offer. */
    if(!dmr.all && (voice || (dmr.offer==at && !h->lc_age)) &&
       (h->lc_age>=SLOT_LC_LIMIT || (h->known&6)!=2 || h->cc!=dmr.cc || !mine(h->kind,h->to))){
        calling=dmr.offer=0;return;
    }
    if(!voice)return;
    if(!calling && !direct_now && dmr.offer!=at)return;
    /* A pending direct burst may bridge one missed 60 ms period.
       Keep timestamps per slot while closed. Do not splice two
       different known calls, but allow a late first addressing LC. */
    if(direct_now && ((known&6)==2 && (from!=h->from || to!=h->to ||
       cc!=h->cc || kind!=h->kind || encrypted!=!!h->crypt)))
        calling=pending=0;
    if(!calling && direct_now && (!pending || dmr.said[at-1]<2 ||
       gap>48)){
        start->block=zone_voice_block=block;
        for(int j=0;j<27;j++)start->voice[j]=b[21+j];
        first_slot|=at;return;
    }
    u32 source=at<<24|(h->known&2?h->from&0xffffff:0);
    if(!calling){
        calling=1;voice_new=rec_dmr_new=1;dmr_seen[4]++;
        if(direct_now)voice_burst(start->voice,source,h->crypt!=0);
        else dmr.offer=0;
        first_slot=0;
    }
    /* RX_ALL accepts either slot, but the decoder needs one stream. */
    start->block=zone_voice_block=block;
    reply_block=block;
    zone_slot=dmr.slot=at;
    const Heard *last=&dmr.heard[at-1];
    voice_burst(b+21,at<<24|(last->known&2?last->from&0xffffff:0),last->crypt!=0);
}
int dmr_call(void){ return calling; } int dmr_works(void){ return dmr_state==2; } uint32_t dmr_contact(void){ return contact_now; } uint32_t dmr_person(void){ return contact_one; } void dmr_off(void){ dmr.follow=0; calling=0; dmr_state=0; }
int dmr_known(const Heard *h){ return mine(h->kind,h->to) || (h->kind!=3 && !contact_now); }
uint16_t dmr_meter(void){ return fm_meter(); }
#include "app/mod/css15.h"
/* The open-monitor FIFO must never cross into the recording, replay
   or code-selected path. Flush under the same IRQ lock as the flag. */
void css_mode(int monitor){
    if(css_monitor==monitor)return;
    u32 irq=irq_off();
    if(css_monitor && !digital && !rf_am)sound_cut();
    css_monitor=monitor;
    irq_back(irq);
}
static int hop(u32 hz,int wide,int is_dmr,u32 rec,int is_am){
    u32 t=TICKS; radio_why=WHY_OK; if(hz<RX_LOW || hz>RX_HIGH){ radio_why=WHY_INPUT; return 0; }
    if(core_state<CORE_READY){ radio_why=WHY_ANSWERS; return 0; }
    /* Stop old IRQ consumers before resetting replay, CSS and slots.
       Keep the error counter across the stop as well as the restart. */
    u32 lost=live[L_UNHEARD];
    core_quiet();
    rec_parrot_abort();replay_clear();
    lifted=0; digital=(u8)is_dmr; rf_am=(u8)(!is_dmr && is_am); sound_shut=digital; level(); css_tune(!is_dmr && !is_am?rec:0); rf_wide=(u8)wide; if(is_dmr){ dmr_begin(rec); core_dmr(hz,!direct_now); }else{ dmr_state=0; core_listen(hz); } level();
    if(!is_dmr && !is_am && app_smart_fm() && !css_selected && core_state==CORE_RX && live[L_UNHEARD]==lost)
        pre_smart=1;
    t=TICKS-t; radio_stat[0]=t; if(t>radio_stat[1])radio_stat[1]=t; radio_stat[4]++; fresh_from=TICKS; if(!fresh_from)fresh_from=1;
    if(core_state!=(is_dmr?CORE_DMR:CORE_RX) || live[L_UNHEARD]!=lost){ radio_why=WHY_ANSWERS; return 0; }
    return 1;
}
/* Unpaired FM entry in Smart Watch. Use direct DMR and the existing
   RX policy. No synthetic contact and no modification to the codeplug. */
int radio_direct_rx(u32 hz){return hop(hz,0,1,0,0);}
int radio_tune(u32 hz,int wide,const char *name){ (void)name; return hop(hz,wide,0,0,0); }
int radio_tune_am(u32 hz,int wide,int am,const char *name){ (void)name; return hop(hz,wide,0,0,am); }
int radio_record(u32 r,const char *name){ (void)name; return hop(MEM32(r+4),MEM8(r+2)==1 && MEM8(r+0x19)==2,MEM8(r+2)==3,r,0); }
int radio_channel(u32 ch){ if(!rec_type(ch)){ radio_why=WHY_INPUT; return 0; } return radio_record(CH_REC(ch),0); }
int radio_compare_ready(void){return direct_now && !calling && !first_slot && !dmr.said[0] && !dmr.said[1];}
void radio_sense(Sense *s){
    *s=(Sense){0}; s->rssi=(u8)lna_rssi(); s->ready=core_state>=CORE_RX && !MEM32(MB+0x80); s->blocks=MEM32(MB+0x138); s->dmr=digital;
    s->carrier=rf_am?am_open:(MEM8(MB+0x1f)!=0); s->open=!digital && s->carrier;
    if(!digital && !rf_am && css_selected && css_record){
        s->css_kind=(u8)(css_selected>>14);
        s->css_match=(u8)css_current(css_record);
    }
    if(digital){ u32 irq=irq_off(); s->sync=(MEM32(MB+0x254)&2)!=0; s->open=calling && (dmr.slot || direct_now);
        /* Lost terminator with continued idle frames. A frozen block
           counter is handled separately by scan_step. */
        if(zone_rx && s->blocks-zone_voice_block>168)s->open=0;
        s->call_seq=(u8)dmr_seen[4];irq_back(irq);
        s->empty=(u8)slots_empty(&dmr); s->voice=(u8)slots_speech(&dmr); }      /* carrier: the squelch of the second processor, it works in DMR as well; origin.c needs it to choose between repeater and station */
    if(fresh_from && s->rssi!=0x7f){ u32 t=TICKS-fresh_from; fresh_from=0; radio_stat[2]=t; if(t>radio_stat[3])radio_stat[3]=t; }
}
/* green: something is heard, or a DMR call goes on; red: the key is pressed and nothing is sent. Red and green in turn is kept for transmitting */
/* the picture for the computer (command 14): the raw one past the cache, and packed: words of times<<16|colour, the last one 0. 0 in front: does not fit, take the raw one. The port gives 270 words a second */
/* Shorter RLE scratch in Full. Overflow signals the existing raw fallback. */
#ifdef OWN_TX
#define PACK 640
#else
#define PACK 1024
#endif
u32 fb_packed[PACK];
void fb_pack(void){
    volatile u32 *raw=(volatile u32*)((u32)fb|0x20000000u),*to=(volatile u32*)((u32)fb_packed|0x20000000u); for(u32 i=0;i<W_*H_/2;i++)raw[i]=((u32*)fb)[i];
    const u16 *p=(const u16*)fb; u32 n=0; for(u32 i=0;i<W_*H_;){ u32 k=1; while(i+k<W_*H_ && p[i+k]==p[i] && k<65535)k++; if(n>=PACK-1){ to[0]=0; return; } to[n++]=k<<16|p[i]; i+=k; } to[n]=0;
}
#ifdef OWN_TX
#include "tx/air.h"
/* A text on the DMR channel that is set. text_order is set by the page (later) or the emulator: 1 send. Result in text_end */
static uint8_t text_out[MSG_BURSTS][12],text_kinds[MSG_BURSTS]; static u8 text_air[MSG_BURSTS][33]; u8 text_order; uint16_t text_letters[MSG_LETTERS]; u32 text_len,text_to; u8 text_one;
int dmr_write(const uint16_t *t,int n,uint32_t to,int one){
    if(!app_may_send()){ app_refused(); return 0; }
    u32 me=MEM32(0x82023fc8u)&0xffffff; if(!me)return -2;
    if(!digital || !to || tx_on || n<1 || n>MSG_LETTERS)return -3;
    for(int i=0;i<n;i++)text_letters[i]=t[i];
    text_len=(u32)n; text_to=to; text_one=(u8)(one!=0); text_end=0; text_order=1; return 1;
}
int dmr_written(void){ return text_order || !text_end?0:text_end==1?1:2; }
int shift_test;                                   /* only for the emulator: distance of the transmit frequency of a repeater */
/* the key pressed on a DMR channel: a call to its group or person */
void app_talk(void){
    u32 me=MEM32(0x82023fc8u)&0xffffff,to=contact_now?contact_now:contact_one; if(!app_may_send()){ app_refused(); return; } if(!me || !to){ app_no_call(!me); return; }
    u8 call[9]={contact_now?0:3,0,0,(u8)(to>>16),(u8)(to>>8),(u8)to,(u8)(me>>16),(u8)(me>>8),(u8)me}; sending_to=to|(contact_now?0:1u<<24); tx_relay(dmr_own,me,dmr.cc); tx_talk(call,dmr.cc,app_send_hz()+(u32)shift_test,app_send_power(),!direct_now);
}
u8 probe_frames[39][33]; void cable_dmr(u32 token){
    extern u8 tx_pin,tx_strong,tx_home;
    extern void probe_call(const u8 *);
    u32 me=MEM32(0x82023fc8u)&0xffffff;
    if(token!=0x444d5201u || tx_home || !tx_pin || !tx_strong || tx_on || tx_text || relay ||
       text_order || live[L_FAULT] || !tx_zero_ok || core_state!=CORE_DMR || !digital ||
       !direct_now || !me || me>16776415 || contact_now!=100 || dmr.cc!=1 || dmr_own!=1 ||
       rf_hz!=433125000u || app_send_hz()!=rf_hz || !app_may_send() || app_send_power()!=132 || ptt_down())return;
    u8 call[9]={0,0,0,0,0,100,(u8)(me>>16),(u8)(me>>8),(u8)me};
    sending_to=100; probe_call(call);
}
static void text_follow(void){
    if(!text_order || tx_text)return;
    text_order=0; u32 me=MEM32(0x82023fc8u)&0xffffff; int n=digital && me && text_to?message(text_out,text_kinds,text_letters,(int)text_len,text_to,me,text_one,2):0;
    for(int i=0;i<n;i++)air_data(text_air[i],text_out[i],dmr.cc,text_kinds[i],1);
    sending_to=text_to|(text_one?1u<<24:0); tx_relay(dmr_own,me,dmr.cc); tx_send(text_air,(u32)n,app_send_hz()+(u32)shift_test,app_send_power(),!direct_now,app_may_send());
}
#else
int dmr_write(const uint16_t *t,int n,uint32_t to,int one){ (void)t; (void)n; (void)to; (void)one; return -1; } int dmr_written(void){ return 2; }
#endif
void radio_watch(void){
    /* as the owner has chosen (25.12.2026): red and green in turn only while it really transmits; the key held and nothing goes out: quickly, red alone */
#ifdef OWN_TX
    extern u8 tx_pin,tx_strong;
#endif
    static u32 up; int out=0,key=ptt_down(); if(!key)up=TICKS;
    int rx_open=rf_am?am_open:(MEM8(MB+0x1f)!=0);
#ifdef OWN_TX
    out=tx_on; if(out && tx_pin && tx_strong){ up=TICKS; lamp(TICKS>>12&1?1:2); }else
#endif
    if((key && TICKS-up>SECOND_/4) || out)lamp(TICKS>>11&1);      /* a quarter of a second: the way to the transmitter takes its time */
    else lamp(digital?calling?2:0:core_state==CORE_RX && !MEM32(MB+0x80) && rx_open?2:0);
#ifdef OWN_TX
    text_follow();
    if(!digital || core_state!=CORE_RX)tx_follow(app_may_send(),app_send_hz(),app_send_tone(),app_send_power());
#endif
    rf_side_watch(); level(); int hears=!rf_am && core_state==CORE_RX && !digital && !sound_shut && rx_open;
    sub_service(hears,rf_hz);
}
      /* one for each piece of sound, out of the interrupt */
/* DMR: every report of a burst goes through slots.c, which knows both slots; whether a call is open is kept here (in 0.36A the old firmware did that). No voice yet */
static unsigned af_bars(unsigned x){ static const u16 steps[]={260,519,1036,2068,4125,8231,16423,26029}; unsigned i=0; while(i<8 && x>=steps[i])i++; return i; }
uint16_t fm_meter(void){                               /* bars now, bars held, gain in dB: layout of dmr_audio.h */
    u32 a=fm_af[0]; int g=(int)fm_af[2],db=0; if(!g || TICKS-fm_af[1]>1024)return 0x8000;
    while(g>1084 && db<12){ g=g*913/1024; db++; } while(g<967 && db>-12){ g=g*1149/1024; db--; }
    return (uint16_t)(0x8000u|(u32)(db+16)<<8|af_bars(a>>16)<<4|af_bars(a&65535));
}
/* a computer on the programming cable: not yet */
u8 link_talk; int link_poll(u32 now){ (void)now; return 0; } u32 link_percent(void){ return 0; } void link_night(void){}

/* The raw calendar advances every 16384 ticks, not every SI second.
   Anchor once, then use the crystal-referenced millis clock. */
#define CAL(r) MEM32(0xa1a0a000u+(r))
static u32 wall_ms,wall_anchor,wall_valid;
void wall_sync(u32 seconds,u32 fraction){
    wall_ms=seconds%86400*1000+fraction;
    wall_anchor=millis();wall_valid=1;
}
static void wall_start(u32 v){
    wall_sync((v>>16&31)*3600+(v>>8&63)*60+(v&63),0);
}
int time_now(void){
    if(!wall_valid){
        if(CAL(8)>>31)return -1;
        u32 v=CAL(0x14);
        if(v!=CAL(0x14))return -1;
        wall_start(v);
    }
    u32 t=millis(),dt=t-wall_anchor;
    wall_anchor=t;
    wall_ms=(wall_ms+dt%86400000)%86400000;
    return wall_ms/60000;
}
int time_load(u32 low,u32 high){                      /* second, minute<<8, hour<<16 | day, month<<8, year<<16, weekday<<24 */
    if((low&255)>59 || (low>>8&255)>59 || low>>16>23 || CAL(4)&1)return 0;
    CAL(0xc)=low; CAL(0x10)=high; CAL(4)=1; u32 t=TICKS; while((CAL(8)>>31 || CAL(4)&1) && TICKS-t<1640); if((CAL(8)>>31) || (CAL(4)&1))return 0; wall_start(low); return 1;
}
int time_set(u32 hour,u32 minute){ return time_load(hour<<16|minute<<8,CAL(8)>>31?0x041a0101u:CAL(0x18)); }      /* no date known: 1 January 2026 */
