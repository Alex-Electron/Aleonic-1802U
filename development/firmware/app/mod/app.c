#include "write.h"
#include "app.h"
#include "satui.h"
extern volatile u8 dmr_curve;
enum { COMP_DEFAULT=1+4+32 };
#include "../../dynamics.h"
volatile u8 dynamics[4][4]=RX_INITIAL,low_cut;

static const char *const modes[]={"OFF","ALC","COMP"};
#include "../../level31.h"
#include "battery.h"
static BatteryTrend battery;
static u8 shown_pct,have_pct,knob_level;
/* Display only. Store percent + 1 so unavailable (0) stays distinct
   from the measured minimum (1). Minimum does not imply audio mute. */
static u8 knob_read(void){
    if(MEM32(0x820233c4)==0 && MEM32(0x820233c8)==1 &&
       MEM16(0x82062606)==690 && MEM16(0x82062608)==47){
        u32 raw=MEM16(0x82062604);
        if(raw<=1023){
            /* 690/47 above identify the stock ADC task. Two full sweeps
               of this unit measured 0..800. Only the display uses that
               span. Neither the potentiometer nor the gain is changed. */
            enum { span=800, margin=span/2+2*100 };
            if(raw>=span)return 101;
            u32 v=span+raw*100;
            if(knob_level && v+margin>=(u32)knob_level*span &&
               v<=(u32)knob_level*span+margin)return knob_level;
            return (u8)((v+span/2)/span);
        }
    }
    u32 level=MEM32(0x820274c0);
    return level>20?0:(u8)(1+level*5);
}
static u8 display_pct(void){
    return have_pct?shown_pct:MEM8(APP_CTX+0x86);
}
#include "radio.h"
#include "lab.h"
#include "fast.h"
#include "dmr.h"
#include "origin.h"
#include "sweep.h"
#include "link.h"
#include "view.h"
#include "../../rec.h"
#ifdef RL_LAST
#include "../../lastcall.h"
#endif
#include "../ui/pages.h"
#include "../ui/spectrum.h"
enum { HOME,ENTRY,MENU,ZONES,LIST,SCANSET,SCAN,RANGESET,RANGE,FOUND,RADIO,VALUE,SCREEN,INFO,KEYS,QUICK,PLAIN,CALLS,CALL,SPECTRUM,EDIT,NAME,MEMBERS,FMAGC,WRITE,TXAUDIO,REC,CLIPS,CLIP,RADIO_LAB,SAT_RX };
static const char *zname(u32);
static const char *guide_text;
/* Private scan state, never expose these visits to channel TX or scan controls. */
static Scan duo;
static u8 auto_rx,priority,zoom,air_detail,air_record;
static u32 pass_ms,now;

static PairCall last_pair[2];
static u32 pair_sub;
static u8 dual_rows;
static u8 pair_row[2],pair_set,pair_last;
static u8 smart_skip,smart_evidence,smart_mode;
/* Dual Watch snapshots. Index belongs to the completed tune, never to
   the next scan item or the last call. rf_hz is the driver's command. */
extern u32 rf_hz;
static u8 inspector,tuned_side,solo;
static u32 solo_at;
/* Pair-local RX history. A/B bypasses rl_sample and Last Call audio.
   One visit through hang is one event, ending at the last open sample. */
static struct Visit {u32 hz,ms; u8 side,digital;} visits[8];
static u8 visit_count,visit_index;
static const char *watch_hint(void){
    return solo==1?"2 Resume A+B":solo?"8 Resume A+B":"2 Hold A  8 Hold B";
}
static void watch_mask(void){
    /* Keep automatic FM eligibility independent of the side mask. */
    smart_skip=duo.count==4?10:0;
    if(solo)smart_skip|=duo.count==4?(solo==1?12:3):(solo==1?2:1);
    duo.skip=&smart_skip;
}
static struct Probe {u32 hz; const char *why; u8 sync,voice;} probe[2];
static void inspect_sample(const Sense *s,u32 ms){
    if(!tuned_side)return;
    struct Probe *p=&probe[tuned_side-1];
    if(!s->ready || (!s->dmr && s->rssi==127)){
        p->why="Wait";p->sync=p->voice=0;return;
    }
    if(!scan_observable(&duo,s)){
        if(s->dmr && ms-duo.t0>=SCAN_STALE_MS && ms-duo.moved>=SCAN_STALE_MS && p->why){
            p->why="Stale";p->sync=p->voice=0;
        }
        return;
    }
    p->sync=s->sync;p->voice=!!s->voice;
    p->why=!s->dmr?(!s->open?"Squelch":s->css_kind&&!s->css_match?"CSS":"FM open"):
        s->open?"DMR open":!s->sync?"No sync":s->voice?"Joining":s->empty?"No slot":"No voice";
}
#define APP_DISCOVERY
#include "../ui/radiolab.h"
static RadioLab rl;
int app_smart_fm(void){return rl.mode==2 && duo.state && (duo.count==2 || (duo.count==4 && (duo.item&1)));}
int app_zone_rx(void){return rl.mode==2;}
static u8 survey_inhibit; /* 1: held key / restore, 2: stopped map */
static u8 lab_scope,hunt_audio,hunt_lna;
static u32 hunt_sound_at;
extern u8 lna_mode;
enum { ALL,SAT,FREE,MINE,ZONE0 };                      /* scope: every channel, two groups, the zones the owner has marked, or zone n-ZONE0 */
static const char *const group_name[]={"ALL CHANNELS","SATCOM","LICENCE FREE","MARKED ZONES"},*const group_tag[]={"ALL","SAT","FREE","MARK"}; static u32 marked;      /* bit n: zone n */
static u8 page,entry_for,sel_menu,value_for,locked,dirty,free_tune;
extern u8 beep_soft,beeps,mic_step,mic_step2,tx_comp,tx_eq[3],spk_amp,spk_level,rf_am,am_gain,afc_on,uart_cps,alias_tx; extern char ta_text[17]; extern volatile u8 am_open; extern volatile int rf_shifted; void sound_gain(void); void sound_beep(void); void uart_set(int cps);     /* sound.c / main.c */
#define SPK_AMP 15                                     /* these two as Night has them for FM */
#define SPK_LEVEL 20                                   /* 26 = 0 dB */
#define TX_COMP 2                                      /* MID */
#define MIC_FINE 7                                     /* second stage of the microphone, 2 dB a step, 7 = 0 dB */
#define MIC_STEP 11                                    /* +9 dB. With 12 the owner's voice gave peaks of -11 dB, shouting close by -1 */
#define SCREEN_N 7
#ifdef OWN_TX
/* Cable load: the amplifier starts closed. Its line is in RADIO, after Global power. Flash start: open, and that line is absent. Not kept */
extern u8 tx_pin,tx_strong; static const char *const amp_s[3]={"CLOSED","PIN ONLY","OPEN"};
static u32 amp_i(void){ return tx_strong?2:tx_pin?1:0; }
extern u8 tx_home;                                     /* 1: started out of the flash chip. The amplifier is open and the line is not there: PTT has two prohibitions only (the owner) */
#endif
static u8 scope,step_i=4,light,bright=5,dark,dims,dim,vfo_am,range_am,band_i,entry_mode_set,scan_found; static u32 last_key,rate;      /* dims: when the time of the light is over it goes to the lowest step instead of out; dim: it is there now; rate: channels a second of the scan */
static const u8 bright_v[]={0,1,3,4,5,6,7},light_s[]={0,15,30,60};
static u16 chan[1024],nchan,at;                        /* channels of the scope and our place among them */
static u32 night_at;
/* free tuning has a record laid out like that of a channel: type, receive Hz, width, colour code, slot. Its transmit word only says whether a repeater or a station itself is expected, see tune_due */
static u32 vfo_rec[11]={1u<<16,433500000,0,0,0x0101,0,0x0100};
#define VFO ((u8*)vfo_rec)
#define vfo_hz vfo_rec[1]
static u16 sel,first;                                  /* list cursor */
static char typed[7]; static u8 ntyped,bad_entry;
static u8 own_dial,own_bad; static u32 own_draft;     /* My ID: digits, then MENU. Empty MENU leaves the old number. RAM only */
static struct { const char *title,*line; u32 until; u8 alarm; } note; static char note_text[2][28] __attribute__((section(".small_bss")));
/* display light */
static void wake(void){ last_key=now; if(dark || dim){ dark=dim=0; n_bright(bright_v[bright]); } }
void light_timer(void){ last_key=now; light=(u8)((light+1)&3); }      /* from the cable: 15 s, 30 s, 60 s, always on */
static void set_bright(void){ dim=0; MEM8(APP_CTX+0x8a)=bright_v[bright]; n_bright(bright_v[bright]); }
/* scan */
static Scan scan; static u8 ranging; static u8 skip[128] __attribute__((section(".small_bss"))),blocked[128] __attribute__((section(".small_bss")));
static u8 hang_i=2,longest_i=0,stop_i=1,level_i;     /* level_i: 0 = follows the noise, else -120+5*level_i dBm */
static u8 loud_i;                                      /* channel scan: 0 = a stop wants a voice, that is an open squelch; else every FM signal from -115+5*loud_i dBm on stops it too and is heard: satellites with data, a carrier alone */
#define LOUD (loud_i*5-115)
static u32 from_hz=430000000,to_hz=440000000,range_step=12500; static u8 range_wide;
/* Channel scan, range scan and scope are mutually exclusive. collect(),
   sweep_clear() and view_window() initialise their own storage on entry.
   Preserve the item_ch symbol for existing lab tools. */
static union {
    ZoneWater zone_water; /* exclusive with range, scope and channel scan */
    u16 channels[1024];
    View vw;
    struct { int16_t levels[160],real[160]; u16 best[160]; };
} plot __asm__("item_ch");
static ZoneWater *zone_water(void){return &plot.zone_water;}
#define item_ch plot.channels
static u8 fall_top;
#define FALLS (24*160)
_Static_assert(2*(SWEEP_MAX+SWEEP_MAX/SWEEP_BLOCK)<=LAB_LOG*4 && LAB_LOG*4+FALLS<=LAB_WORDS*4,"lab scratch overlap");
#define falls ((u8*)(((u32)lab_mem|0x20000000u)+LAB_WORDS*4-FALLS))                 /* the waterfall lies in the last part of the measuring memory, round the cache like everything there */
static int16_t cursor=-1;
static int16_t trace[160] __attribute__((section(".small_bss"))); static u8 trace_head;
/* Display copy only. FM and DMR share one timer measured from receiver close. */
static u32 tone_code,tone_hz,tone_epoch;
static u8 tone_open,hold_i=1;
static const u8 hold_s[]={3,5,10};
static u32 closed;
static Heard last_rx;
static u8 held_slot,dmr_open;
static int expired(void){return now-closed>=hold_s[hold_i]*1000u;}
/* the special keys, each with a function for a press and one for holding it: TOP above PTT, SIDE 1 and SIDE 2 below */
enum { F_NONE,F_QUICK,F_SCAN,F_RANGE,F_FOUND,F_MONITOR,F_SQUELCH,F_ZONES,F_LIST,F_VFO,F_SLOT,F_POWER,F_DARK,F_LOCK,F_CALLS,F_SPECTRUM,F_EDIT,F_WEAK,F_REVERSE,F_FIRST,F_HUNT,F_REPLAY,F_SHIFT,F_COUNT };
static const char *const rx_name[]={"ALL CALLS","THIS SLOT","OWN CALLS"},*const fn_name[F_COUNT]={"--","QUICK MENU","SCAN","RANGE SCAN","FOUND","MONITOR","SQUELCH","ZONES","LIST","VFO / CH","TIME SLOT","POWER","LIGHT OFF","KEY LOCK","LAST CALLS","SPECTRUM","SAVE / EDIT","MAX RX","REVERSE","PRIORITY","HUNT","INSTANT REPLAY","TIME SHIFT"};
static u32 tx_hz(void);
static int16_t hunt_db=NO_LEVEL,hunt_top=NO_LEVEL; static u32 hunt_at;      /* looking for a transmitter on foot: the level now, the highest one since # */
static u8 rev;                                         /* reverse: the input of the repeater is heard, until anything else is tuned to */
static u16 prio_ch=0xffff;                               /* the channel a scan comes back to every second */
u8 long_press=10,key_shift;
static u8 key_fn[6]={F_QUICK,F_ZONES,F_SCAN,F_RANGE,F_SHIFT,F_MONITOR},armed;                 /* armed: the press was not used up by switching the light on */
/* lines of the quick menu; a line that a settings page has too is named by it: page*8+line */
enum { Q_SCAN=QUICK*8,Q_MONITOR,Q_SKIP,Q_STEP,Q_RANGE,Q_COPY,Q_CALLS,Q_SPECTRUM,Q_EDIT=PLAIN*8,Q_TX,Q_BIND,Q_SWAP,Q_SIMPLEX,Q_RX,Q_SHIFT };      /* the last one: PLAIN has no lines of its own */
static u8 quick[16] __attribute__((section(".small_bss"))),nquick,back=RADIO;                   /* back: the page the big scale returns to */
static u8 mon,mon_sq; static u32 mon_hz;               /* monitor: squelch open for a while, and the one it had; 2: only for the weak signal on mon_hz */
typedef struct { u32 hz,when; u16 ch,times; int16_t dbm; u8 wide:1,weak:1,am:1; u8 run; u32 sub; } Found;      /* weak: heard only with the squelch open */
static Found found[48]; static u8 nfound;
static const u8 hang_s[]={1,2,3,5,10},longest_s[]={0,3,5,10,15,20,30,60};
static const u32 steps[]={5000,6250,8333,10000,12500,25000,100000};
static const struct { const char *name; u32 from,to,step; u8 am,wide; } bands[]={
    {"CUSTOM",0,0,0,0,0},
    {"AIR 118-137",118000000u,137000000u,8333u,1,0},
    {"AIR 25K",118000000u,137000000u,25000u,1,0},
    {"SATCOM",240000000u,275000000u,25000u,0,1},
    {"2M HAM",144000000u,146000000u,12500u,0,0},
    {"PMR 446",446006250u,446193750u,12500u,0,0},
    {"LPD 433",433075000u,434775000u,25000u,0,0},
    {"70CM HAM",430000000u,440000000u,12500u,0,0},
    {"SONDES",400000000u,406000000u,10000u,0,0},
    {"UHF 470-520",470000000u,520000000u,25000u,0,0}
};
static int is_airband(u32 hz){ return hz>=108000000u && hz<=137000000u; }
static inline __attribute__((always_inline)) u32 step_hz(u32 hz,u32 step,int d){
    if(step!=8333u)return d>0?hz+step:hz-step;
    u32 base=(hz/25000u)*25000u,rem=hz-base;
    int sub=rem<4167u?0:rem<12500u?1:2;
    if(d>0){ if(++sub==3){ sub=0; base+=25000u; } }
    else{ if(sub==0){ sub=2; base-=25000u; }else sub--; }
    return base+(sub==1?8333u:sub==2?16667u:0u);
}
static const u16 tones[]={0,670,693,719,744,770,797,825,854,885,915,948,974,1000,1035,1072,1109,1148,1188,1230,1273,1318,1365,1413,1462,1514,1567,1622,1679,1738,1799,1862,1928,2035,2107,2181,2257,2336,2418,2503};
#define COUNT(a) (sizeof(a)/sizeof*(a))
#define TURN(v,n) ((u8)(((v)+(n)+(u32)d)%(n)))          /* the next of n, or with d=-1 the one before */

/* small text helpers; every page draws at once: a list takes three buffers for each of its six rows */
static char buf[24][28]; static u8 nbuf;               /* the longest: a line of LIST, 7+2+16 */
static char *room(void){ return buf[nbuf=(u8)((nbuf+1)%24)]; }
static char *add(char *p,const char *s){ while(*s)*p++=*s++; *p=0; return p; }
static const char *caps(const char *t){ char *b=room(); for(char *o=add(b,t);o-->b;)if(*o>='a')*o=(char)(*o-32); return b; }       /* the large letters have no small ones */
static const char *num(const char *pre,u32 v,const char *post){ char *s=room(); add(dec(add(s,pre),v,0),post); return s; }
static const char *mhz(u32 hz,int kdigits){ char *s=room(),*p=dec(s,hz/1000000,3); *p++='.'; dec(p,hz/(kdigits==3?1000:100)%(kdigits==3?1000:10000),kdigits); return s; }
static const char *khz(u32 hz){ char *s=room(),*p=dec(s,hz/1000,0); u32 r=hz%1000; if(r){ *p++='.'; p=dec(p,r%100?r/10:r/100,r%100?2:1); } add(p," kHz"); return s; }
static const char *clock(u32 s){ char *b=room(),*p=dec(b,s/60,0); *p++=':'; dec(p,s%60,2); return b; }
static const char *time_text(void){ int m=time_now(); char *b; if(m<0)return "--:--"; b=room(); { char *p=dec(b,(u32)m/60,2); *p++=':'; dec(p,(u32)m%60,2); } return b; }
static const char *tone_text(u32 t){ if(!t)return "OFF"; char *b=room(),*p=dec(b,t/10,0); *p++='.'; add(dec(p,t%10,1)," Hz"); return b; }
extern volatile u32 rx_sub[5];
static const char *sub_text(u32 v){
    if(!v)return 0;
    if(!(v&0x8000)){
        char *b=room(),*p=dec(add(b,"CTCSS "),v/10,0);
        *p++=','; add(dec(p,v%10,1)," Hz"); return b;
    }
    char *b=room(),*p=dec(add(b,"DCS "),v&0x7fff,3);
    add(dec(add(p,"N/"),v>>16,3),"I");
    return b;
}

static const char *label(u32 a){ char *s=room(); int i=0; for(;i<16 && MEM8(a+(u32)i)>=32 && MEM8(a+(u32)i)<127;i++)s[i]=(char)MEM8(a+(u32)i); s[i]=0; return s; }
static const char *chname(u32 ch){ return label((u32)CH_NAME(ch)); }
static const char *zname(u32 z){ return label(CPS+0xfc+z*0x68); }
/* Channel records stay fixed during a scan. Cache the index, never
   a pointer into the rotating label buffers. SPARE also caches a miss. */
/* bridge.c rec_type returns 0, FM (1) or DMR (3). Preserve first match. */
enum { MATCH_EITHER=256 };
static u32 first_channel(u32 hz,u32 mode){
    for(u32 c=0;c<SPARE;c++){
        u32 t=rec_type(c);
        if((mode==MATCH_EITHER?t!=0:t==mode) && rec_hz(c)==hz)return c;
    }
    return SPARE;
}
static u32 lookup_hz;
static const char *known(u32 hz){
    static u16 index;
    if(hz!=lookup_hz || !hz){
        index=(u16)first_channel(hz,MATCH_EITHER); lookup_hz=hz;
    }
    return index<SPARE?chname(index):"NEW SIGNAL";
}
static u32 stored_dmr(u32 hz){ u32 c=first_channel(hz,3); return c==SPARE?0xffff:c; }
static u32 nzones(void){ u32 n=MEM16(CPS+0xf8); return n>32?32:n; }
static const char *scope_name(u32 s){ return s<ZONE0?group_name[s]:zname(s-ZONE0); }
static const char *keep(int i,const char *t){ if(!t)return 0; char *b=note_text[i]; int n=0; for(;n<27 && t[n];n++)b[n]=t[n]; b[n]=0; return b; }      /* the small buffers are used again with every picture */
static u8 urgent_draw;                                    /* Show notifications and HD row advances without waiting for the normal scan refresh. */
static void say_note(const char *t,const char *l,int alarm,u32 ms){ urgent_draw=1; note.title=keep(0,t); note.line=keep(1,l); note.alarm=(u8)alarm; note.until=millis()+ms; dirty=1; }
/* Constant notifications only. One address and one immediate on MIPS.
   Low byte counts 100 ms units, bit 8 is alarm, upper bits locate line. */
static void fixed_note155(const char *text,u32 code){
    say_note(text,text+(code>>9),(code>>8)&1u,(code&255u)*100u);
}
#define NOTE155(t,l,a,m) fixed_note155(t "\0" l, \
    (sizeof(t)<<9) | ((a)<<8) | ((m)/100u) | \
    (0u*sizeof(char[(sizeof(t)<=31 && (m)%100==0 && (m)<=25500 && ((a)==0 || (a)==1))?1:-1])))

/* channels */
static int starts(const char *s,const char *p){ while(*p)if(*s++!=*p++)return 0; return 1; }
static inline __attribute__((always_inline)) int zone_free(u32 z){ const char *n=zname(z); return starts(n,"PMR")||starts(n,"LPD")||starts(n,"FRS"); }
static void add_zone(u32 z){ for(u32 i=0,n=ZONE_COUNT(z);i<n && i<ZONE_MAX && nchan<1023;i++){ u32 c=ZONE_CH(z,i); if(c<SPARE && rec_type(c))chan[nchan++]=(u16)c; } }
static void set_scope(u32 s){
    scope=(u8)s; nchan=0;
    if(s>=ZONE0)add_zone(s-ZONE0);
    else if(s==FREE || s==MINE){ for(u32 z=0;z<nzones();z++)if(s==MINE?marked>>z&1:(u32)zone_free(z))add_zone(z); }
    else for(u32 c=0;c<SPARE;c++)if(rec_type(c) && (s==ALL || (rec_type(c)==1 && rec_hz(c)<320000000)))chan[nchan++]=(u16)c;
    dirty=1;
}
/* Pages only say what should be received; app_tick tunes, once for several clicks, and tries again until it works. Until then nothing measured is shown. */
static u16 left=0xffff;                                /* the channel Night had when we left */
static u8 due,untuned; static u32 t_try,t_again;
static u32 cur_ch(void){ return nchan?chan[at]:0; }
static u32 rec_now(void){ return free_tune?(u32)vfo_rec:CH_REC(cur_ch()); }
static int type_now(void){ return free_tune?VFO[2]:nchan?rec_type(cur_ch()):0; }
/* channels and free tuning have each their own choice of what is heard on DMR; free tuning has no calls of its own */
static u8 rx_kept,rx_free;
static void rx_for(int f){ if(f==rx_free)return; u8 k=dmr_rx; dmr_rx=rx_kept; rx_kept=k; rx_free=(u8)f; }
/* What the key * changes on a stored channel, its width or slot, lasts until another place is chosen; this is the record as it was. For channels and free tuning: slot_1, the slot that * has tried first, 0 = none; rx_set, what the line Receive says for good; rx_before, the choice that MONITOR has put aside, 0 = none */
static u32 star_rec; static u8 star_width,star_slot,slot_1[2],rx_set[2],rx_before[2];
static void star_keep(void){ u32 r=CH_REC(cur_ch()); if(!free_tune && star_rec!=r){ star_rec=r; star_width=MEM8(r+0x19); star_slot=MEM8(r+0x11); } }
static void star_back(u32 now_at){
    if(!star_rec || star_rec==now_at)return;
    u8 v=rx_set[0]; if(rx_before[0]){ rx_before[0]=v; v=RX_ALL; }
    MEM8(star_rec+0x19)=star_width; MEM8(star_rec+0x11)=star_slot; star_rec=0; slot_1[0]=0; if(rx_free)rx_kept=v; else dmr_rx=v;
}
static Origin origin; static u32 origin_hz;            /* repeater or station itself, for free tuning on origin_hz */
static u16 on_ch=0xffff; static u32 on_hz,cc_hz;             /* what the receiver has really been tuned to: calls belong there, whatever is shown meanwhile. ffff: free tuning; cc_hz: where the colour code of free tuning comes from */
/* free tuning lent to a channel that is heard in the other mode: what it had before */
static u32 vfo_was[11] __attribute__((section(".small_bss"))); static u8 vfo_was_used,lent;
static void want(int f){
    rec_parrot_abort();
    rev=0; last_rx.known=dmr_open=tone_code=tone_open=0; star_back(f?(u32)vfo_rec:CH_REC(cur_ch())); rx_for(f); free_tune=(u8)f; due=1; untuned=0; dirty=1; for(int i=0;i<160;i++)trace[i]=NO_LEVEL;
    if((mon==2 && !(f && vfo_hz==mon_hz)) || (mon && type_now()==3)){ if(!squelch)squelch=mon_sq; mon=0; }
}
static u8 vfo_used;                                    /* before the first typed frequency VFO starts where the channel is */
static void show(void){                                /* chan[at] */
    if(lent){ lent=0; vfo_used=vfo_was_used; for(int i=0;i<11;i++)vfo_rec[i]=vfo_was[i]; }
    want(0);
}
static void tune_free(void){ want(1); }                /* vfo_hz */
static void place_free(u32 hz,int t){                  /* free tuning at a place that was typed or found: from now on its own, and every call is heard */
    lent=0; vfo_used=1; vfo_hz=hz; VFO[2]=(u8)t; vfo_am=(u8)(t==1 && is_airband(hz)); slot_1[1]=rx_before[1]=rx_set[1]=0; if(rx_free)dmr_rx=RX_ALL; else rx_kept=RX_ALL;
}
static int direct(u32 rec){ return free_tune?origin.known && origin.first:MEM32(rec+8)==MEM32(rec+4); }      /* sends where it receives: no repeater. In free tuning only when a station itself has been heard, whatever is being tried at this moment */
static void tune_due(void){
    if(!due || (untuned && now-t_try<t_again))return;
    if(free_tune){                                     /* a stored channel knows; else repeaters send from 438 to 440 MHz */
        if(origin_hz!=vfo_hz){ u32 c=stored_dmr(vfo_hz); origin_hz=vfo_hz; origin_start(&origin,c<SPARE?MEM32(CH_REC(c)+8)==MEM32(CH_REC(c)+4):vfo_hz<438000000 || vfo_hz>440000000); }
        vfo_rec[2]=origin.direct?vfo_hz:0; MEM16((u32)vfo_rec+0x0c)=tx_contact;      /* who is called from here */
    }
    static u32 other[11]; if(rev){ const u32 *r=(const u32*)rec_now(); u32 h=tx_hz(); for(u32 i=0;i<11;i++)other[i]=r[i]; other[1]=other[2]=h; }      /* both the same: a station itself is heard, not a repeater */
    int ok=rev?(VFO[2]==1 && free_tune && vfo_am?radio_tune_am(tx_hz(),VFO[0x19]==2,1,"REVERSE"):radio_record((u32)other,"REVERSE")):free_tune?(VFO[2]==1 && vfo_am?radio_tune_am(vfo_hz,VFO[0x19]==2,1,"FREE TUNING"):radio_record((u32)vfo_rec,"FREE TUNING")):!nchan || radio_channel(chan[at]);
    origin_tuned(&origin); t_try=millis(); t_again=t_try-now>1000?3000:500;     /* a receiver that does not answer costs 2 s each time */
    due=untuned=!ok; dirty=1; if(ok){ on_ch=(u16)(free_tune?0xffffu:cur_ch()); on_hz=rev?tx_hz():free_tune?vfo_hz:rec_hz(on_ch); }
}
static u16 was_at[ZONE0+32];                           /* the place used last in every scope: that is where one comes back to */
static int pick(u32 s){                                /* another scope; an empty one is refused */
    u32 o=scope; u16 a=at; was_at[o]=a; set_scope(s);
    if(nchan){ at=was_at[s]<nchan?was_at[s]:0; return 1; }
    set_scope(o); at=a; if(s==MINE)NOTE155("NO ZONE MARKED","# marks one",0,1500); else NOTE155("EMPTY ZONE","no channel in it",0,1500); return 0;
}
static void find(u32 ch){ for(u32 i=0;i<nchan;i++)if(chan[i]==ch){ at=(u16)i; return; } }
static int in_band(u32 hz,int t){ return t==3?hz>=DMR_LOW && hz<=DMR_HIGH:hz>=RX_LOW && hz<=RX_HIGH; }
/* Proposed TX is UI data only. vfo_rec[2] is a receiver mode hint.
   Store offset modulo 2^32 when bound, absolute Hz otherwise. */
static u32 split;
static u8 fixed_tx,planned;
static u8 power;
/* Codes: 0 LOW, 1 and 2 the MID and HIGH of the calibration (the same thing on this radio), 3..173 = ramp 1..171 with the amplifier code of LOW. The menu offers steps in watts, measured by the owner at the dummy load,
   433.125 MHz, 25.12.2026 (TX-PLAN.md): LOW 2.96, ramp 150 2.01, 135 1.3, 125 0.76, 117 0.39, 110 0.07..0.1 W; the values between are read off that curve, 50 mW lies below what the meter shows, and MIN is ramp 1: far below the meter, but a radio beside it opens (the owner, 12:38). On other frequencies they are
   only about right: HIGH gives 5.9 W at 350, 5.5 at 400, 4.8 at 446, 2.9 at 470 MHz. Any other ramp can still be typed in */
static const struct { u8 code; char name[7]; } watts[]={{3,"MIN"},{110,"50 mW"},{113,"0.1 W"},{116,"0.25 W"},{122,"0.5 W"},{132,"1 W"},{152,"2 W"},{0,"3 W"},{2,"5 W"},{175,"MAX"}};
enum { WATTS=sizeof watts/sizeof*watts };
enum { P_OFF=174,P_MAX=175 };
static u32 strength(u32 p){ return p==P_MAX?200:p>2?p-2:p?173:172; }                                    /* TX OFF, global or of a channel: the only two things that forbid transmitting (the owner, 24.12.2026) */
static const char *power_name(u32 p){ if(p==P_OFF)return "TX OFF"; for(u32 i=0;i<WATTS;i++)if(strength(watts[i].code)==strength(p))return watts[i].name; return num("APC ",p-2,""); }
static const char *power_text(void){return power_name(power);}
static u8 power_step(u32 p,int d){                     /* MIN .. HIGH, TX OFF; from TX OFF always to the weakest, so that nothing jumps to a high power */
    if(p==P_OFF)return watts[0].code;
    if(d>0){ for(u32 i=0;i<WATTS;i++)if(strength(watts[i].code)>strength(p))return watts[i].code; return P_OFF; }
    for(u32 i=WATTS;i--;)if(strength(watts[i].code)<strength(p))return watts[i].code;
    return watts[0].code;
}
/* A channel has its own power or follows the global one: record byte +0x16, 0 = global, else 1 + code. Night never reads this byte, and it is 0
   in every channel made so far. HIGH goes on to GLOBAL; from GLOBAL there is no way down, so nothing jumps to a high power. */
static u8 own_power(u32 r){ u32 v=MEM8(r+0x16); return (u8)(v<=P_MAX+1?v:0); }
static u8 own_step(u32 v,int d){ if(!v)return d>0?watts[0].code+1:P_OFF+1; if(v==P_OFF+1)return 0; if(d>0?strength(v-1)>=200:strength(v-1)<=strength(watts[0].code))return 0; return (u8)(power_step(v-1,d)+1); }      /* GLOBAL, MIN .. MAX, GLOBAL; TX OFF lies below GLOBAL, so that nobody meets it by pressing up */
static u8 own_high(u32 v,u32 was){ return (u8)(v?v==2 || v==3:was); }                     /* what Night's own power byte says meanwhile */
static const char *own_text(u32 v){ char *s; if(v)return power_name(v-1); s=room(); add(add(s,"GLOBAL "),power_text()); return s; }
/* what a press of PTT sends here: free tuning, or the FM channel with its own frequency, tone and power */
static u32 tx_hz(void),tone_at(u32);
/* MAX (the owner, 25.12.2026: a setting, no key): between 290 and 450 MHz everything the radio can give, elsewhere like HIGH */
static u8 tx_power(void){ u32 v=free_tune?0:own_power(CH_REC(cur_ch())); return (u8)(v?v-1:power); }
/* what PTT would send now: 0 forbidden by one of the two settings, 1 allowed */
int app_may_send(void){ if(page==SAT_RX)return 0; u32 h=tx_hz(); return !rl.mode && !survey_inhibit && !rf_am && !(free_tune && vfo_am) && h>=200000000u && h<=550000000u && power!=P_OFF && tx_power()!=P_OFF; }
u32 app_send_hz(void){ return tx_hz(); }
u32 app_send_power(void){ return tx_power(); }
u32 app_send_tone(void){ return type_now()==1 && !(free_tune && vfo_am)?tone_at(rec_now()+0x20):0; }      /* as tone_step() counts them */
void app_no_call(int me){ wake(); say_note(me?"NO DMR ID":"NO GROUP",me?"RADIO / My ID":"RADIO / Call to",0,2500); }
void app_no_relay(void){ wake(); NOTE155("NO REPEATER","no answer",0,1800); }
void app_refused(void){ wake(); { u32 h=tx_hz(); const char *why=rf_am || (free_tune && vfo_am)?"no TX in AM":h<200000000u || h>550000000u?"200 - 550 MHz only":power==P_OFF?"global power":"in this channel"; say_note("TX OFF",why,0,1800); dirty=1; } }
static void own_set(u32 r,u32 v){ MEM8(r+0x16)=(u8)v; MEM8(r+3)=own_high(v,MEM8(r+3)); }
static u32 proposed(void){return fixed_tx?split:vfo_hz+split;}
static void set_tx(u32 hz){split=fixed_tx?hz:hz-vfo_hz;planned=1;}
static u32 tx_hz(void){ return free_tune?proposed():MEM32(CH_REC(cur_ch())+8); }
static int valid_tx(void){return in_band(proposed(),VFO[2]);}
static void open_ch(u32 c){                            /* in the present scope, else in the first zone that has it */
    find(c);
    if(!nchan || chan[at]!=c){ u32 z=0,i,n; for(;z<nzones();z++){ n=ZONE_COUNT(z); for(i=0;i<n && i<ZONE_MAX && ZONE_CH(z,i)!=c;i++); if(i<n && i<ZONE_MAX)break; } set_scope(z<nzones()?ZONE0+z:ALL); find(c); }
    show();
}
static void mark(u32 s){                               /* zone in or out of the marked ones; on their own line: none any more */
    u32 c=nchan?chan[at]:0; if(s==MINE)marked=0; else if(s>=ZONE0)marked^=1u<<(s-ZONE0); else return;
    if(scope==MINE){ set_scope(MINE); if(!nchan)set_scope(ALL); at=0; find(c); want(free_tune); }
    dirty=1;
}
static int vfo_from(u32 c){                            /* as this channel, but there everything is heard: none of its tones, contacts and keys */
    u32 r=CH_REC(c),f=rec_hz(c); int t=rec_type(c); if(!t || !in_band(f,1))return 0;
    if(t==3 && !in_band(f,3))t=1;
    vfo_hz=f; VFO[2]=(u8)t; vfo_am=(u8)(t==1 && is_airband(f)); VFO[0x19]=MEM8(r+0x19)==2?2:1; if(t==3){ cc_hz=f; VFO[0x10]=MEM8(r+0x10)&15; VFO[0x11]=MEM8(r+0x11)==2?2:1; if(MEM16(r+0x0c))tx_contact=MEM16(r+0x0c); }
    origin_hz=0; vfo_used=1; return 1;
}
static void vfo(void){ if(!vfo_used)vfo_from(cur_ch()); vfo_used=1; tune_free(); }
/* a part of the hardware does not answer: named for a minute, the rest goes on */
void app_fault(u32 code){
    static char t[9]; for(int i=0;i<8;i++)t[i]="0123456789ABCDEF"[code>>(28-4*i)&15]; t[8]=0; const char *why="HARDWARE FAULT";
    switch(code){
    case 0xc07501:why="BATTERY ADC";break;
    case 0xc07502:why="BATTERY HIGH";break;
    case 0xc07401:why="PA TIMEOUT";break;
    case 0xc07402:why="DATA TIMEOUT";break;
    case 0xc07403:why="RF STILL ON";break;
    case 0xc07405:why="LOOP TIMEOUT";break;
    case 0xc07406:why="BURST TIMEOUT";break;
    case 0xc07411:why="TCU CLOCK OFF";break;
    case 0xc07412:why="TCU NO PERIOD";break;
    case 0xc07413:why="TCU STOPPED";break;
    }
    say_note(why,t,1,60000);
}
static int may_be(u32 hz,int t){ if(in_band(hz,t))return 1; NOTE155("NO DMR HERE","200 - 550 MHz",0,2000); return 0; }
static void home(void){ page=HOME; dirty=1; }
static u8 fm_log,direct_card;
static u8 by_key;                                      /* the list was opened from the main page: EXIT leads back there, not to the tiles */
static void go(int p){ fm_log=direct_card=0; if(page==HOME || page==QUICK)by_key=1; else if(page==MENU)by_key=0; page=(u8)p; sel=first=0; dirty=1; }

/* spectrum page: which tunings it has is in plot.vw; the code follows scan_leave */
enum { SP_OFF,SP_SWEEP,SP_HOLD,SP_OPEN }; static u8 sp,sp_fine;          /* sp_fine: a channel is measured, not a column */
/* scan */
static u8 shut;                                        /* the signal is there and the squelch closed: how long, in passes */
static u32 sweep_step; static Sweep sw;
static u32 item_hz(u32 i){
    if(sp)return view_tuning(&plot.vw,i);
    if(scan_found)return found[i].hz;
    if(ranging)return sweep_step==8333u?from_hz+(i/3u)*25000u+(i%3u==1?8333u:i%3u==2?16667u:0u):from_hz+i*sweep_step;
    return rec_hz(item_ch[i]);
}
/* Found has only a few characters between the frequency and meter. */
static const char *found_sub(u32 v){
    char *b=room(),*p=b;
    if(v&0x8000){*p++='D';p=dec(p,v&0x7fff,3);*p++='N';*p=0;}
    else decimal(p,v,2,10);
    return b;
}
static const char *sub_label(u32 hz){return tone_hz==hz?sub_text(tone_code):0;}
static inline __attribute__((always_inline)) void drop(u32 i){ nfound--; for(;i<nfound;i++)found[i]=found[i+1]; }
/* A one-byte scan number aliases history after 256 starts. */
static u8 last_found;
enum { CURRENT_SCAN=1 };
static void begin_hits(void){
    lookup_hz=0;
    last_found=0;
    for(u32 i=0;i<nfound;i++)found[i].run=0;
}
static u32 found_now(void){ u32 n=0; for(u32 i=0;i<nfound;i++)n+=found[i].run==CURRENT_SCAN; return n; }
static void note_found(u32 i){
    /* FOUND is itself the scan list. Moving a hit to the front would
       retarget HOLD, MENU and the skip bitmap to other frequencies. */
    last_found=0;
    if(scan_found){
        Found *hit=&found[i];
        last_found=(u8)i;
        hit->when=now; hit->times++; hit->dbm=scan.dbm; hit->run=CURRENT_SCAN;
        return;
    }
    Found f={item_hz(i),now,(u16)(ranging?stored_dmr(item_hz(i)):item_ch[i]),1,scan.dbm,(u8)(ranging?range_wide:MEM8(CH_REC(item_ch[i])+0x19)==2),shut!=0,(u8)(ranging?range_am:0),CURRENT_SCAN,0};
    u32 k,d=ranging?sw.far*sweep_step:0;
    for(k=0;k<nfound && !(found[k].hz-f.hz+d<=2*d && (!d || found[k].hz==f.hz || found[k].run==CURRENT_SCAN) && (d || found[k].ch==f.ch || found[k].ch==0xffff));k++);      /* in a sweep the top of a signal may move by a step or two; in a channel scan FM and DMR on one frequency are two finds */
    if(k<nfound){ if(f.hz==found[k].hz && f.ch==found[k].ch)f.sub=found[k].sub; f.times=(u16)(found[k].times+1); if(f.ch==0xffff)f.ch=found[k].ch; if(f.dbm<found[k].dbm)f.hz=found[k].hz; }
    else if(nfound<COUNT(found))k=nfound++; else k=nfound-1u;
    for(;k;k--)found[k]=found[k-1];
    found[0]=f;
}
static int16_t last_col;            /* best: the step whose level a column shows; plot.real: that level in dBm */
static u32 column(u32 i){ return scan.count<2?0:i*159u/(scan.count-1u); }
static void sweep_clear(void){
    u32 n=scan.count; last_col=-1;
    for(u32 x=0;x<160;x++){ u32 i=n<2?0:((x+1)*(n-1)-1)/159; plot.levels[x]=plot.real[x]=NO_LEVEL; plot.best[x]=(u16)(n && i>=n?n-1:i); }
    for(u32 i=0;i<FALLS;i++)falls[i]=0;
}
static inline __attribute__((always_inline)) u32 step_index(void){ u32 i=0; for(;i<COUNT(steps)-1 && steps[i]!=range_step;i++); return i; }
static u32 range_count(void){ return range_step==8333u?((to_hz-from_hz)/25000u)*3u+1u:(to_hz-from_hz)/range_step+1u; }
static u16 nscan,scan_dmr;
static u32 place(u32 c){ return 2*rec_hz(c)+(rec_type(c)==1); }                       /* order in the scan list: on one frequency DMR before FM */
#define NOBODY_ 0xffff
static u16 first_i=NOBODY_,go_on=NOBODY_; static u32 first_at;      /* its place in the list; where the scan was when it looked there; when that was */
/* Keep distinct analogue RX filters. Put unfiltered FM directly after
 * DMR so the twin check still protects it from digital noise. */
#define HAS(set,i) ((set)[(i)>>3]>>((i)&7)&1)
static u32 scan_filter(u32 c){u32 code=rec_type(c)==1?tone_at(CH_REC(c)+0x1c):0;return code>>14?code:0;}
#include "smart155.h"
/* The ordinary zone list can truncate membership 1024. Read the zones
   directly and use skip as an ID bitmap until the final order is known. */
static u32 smart_collect(int preview){
    static u16 tmp[1024];
    static u8 priority[128],start[128];
    u32 n=0;
    for(u32 z=0;z<nzones();z++)if((marked>>z)&1u){
        for(u32 j=0,m=ZONE_COUNT(z);j<m && j<ZONE_MAX;j++){
            u32 c=ZONE_CH(z,j);
            if(c<SPARE)skip[c>>3]|=(u8)(1u<<(c&7));
        }
    }
    for(u32 c=0;c<SPARE;c++){
        if(scope==MINE && !HAS(skip,c))continue;
        u32 t=rec_type(c);
        if(t!=1 && t!=3)continue;
        u32 hz=rec_hz(c);
        if(hz<RX_LOW || hz>RX_HIGH)continue;
        if(preview){item_ch[n++]=(u16)c;continue;}
        u32 lo=0,hi=n,key=2*hz+(t==1);
        while(lo<hi){
            u32 mid=(lo+hi)/2;
            if(place(item_ch[mid])<=key)lo=mid+1; else hi=mid;
        }
        for(u32 i=n++;i>lo;i--)item_ch[i]=item_ch[i-1];
        item_ch[lo]=(u16)c;
    }
    if(!preview){
    for(u32 i=0;i<128;i++)priority[i]=start[i]=0;
    for(u32 i=0,head=0,last=0;i<n;i++){
        u32 c=item_ch[i],hz=rec_hz(c);
        if(hz!=last){head=i;last=hz;start[i>>3]|=(u8)(1u<<(i&7));}
        if(HAS(skip,c) && !HAS(blocked,c))priority[head>>3]|=(u8)(1u<<(head&7));
    }
    smart_order(item_ch,n,priority,start,tmp);
    }
    for(u32 i=0;i<128;i++)skip[i]=0;
    return n;
}
static u32 collect_mode(int smart){
    u32 n=0; ranging=0; nscan=scan_dmr=0; for(u32 i=0;i<sizeof skip;i++)skip[i]=0;
    if(smart)n=smart_collect(smart==2);
    else for(u32 i=0;i<nchan;i++){
        u32 c=chan[i],f=rec_hz(c),k=n,j; if((rec_type(c)!=1 && rec_type(c)!=3) || f<RX_LOW || f>RX_HIGH)continue;
        f=place(c); while(k && place(item_ch[k-1])>f)k--;
        if(k && place(item_ch[k-1])==f){
            u32 filter=scan_filter(c),pos=k,duplicate=0;
            while(pos && place(item_ch[pos-1])==f){
                u32 old=item_ch[--pos];
                if(scan_filter(old)!=filter)continue;
                if(HAS(blocked,old) && !HAS(blocked,c))item_ch[pos]=(u16)c;
                duplicate=1;break;
            }
            if(duplicate)continue;
            if(!filter)k=pos;
        }
        for(j=n++;j>k;j--)item_ch[j]=item_ch[j-1];
        item_ch[k]=(u16)c;
    }
    first_i=go_on=NOBODY_; first_at=0; if(prio_ch<SPARE && (rec_type(prio_ch)==1 || rec_type(prio_ch)==3) && rec_hz(prio_ch)>=RX_LOW && rec_hz(prio_ch)<=RX_HIGH){      /* also when it is in none of these zones: then it comes last */
        for(u32 i=0;i<n;i++)if(smart ? item_ch[i]==prio_ch : rec_hz(item_ch[i])==rec_hz(prio_ch) && rec_type(item_ch[i])==rec_type(prio_ch) && scan_filter(item_ch[i])==scan_filter(prio_ch))first_i=(u16)i;
        if(first_i==NOBODY_ && n<COUNT(item_ch)){ item_ch[n]=prio_ch; first_i=(u16)n++; }
    }
    for(u32 i=0;i<n;i++){ u32 c=item_ch[i]; if(blocked[c>>3]>>(c&7)&1)skip[i>>3]|=(u8)(1<<(i&7)); else{ nscan++; if(rec_type(c)==3)scan_dmr++; } }
    return n;
}
/* Preview in ID order, without sorting. Restore the normal list last. */
static u16 smart_count,smart_dmr;
static u32 collect(void){
    if(scope==ALL || scope==MINE){
        collect_mode(2);
        smart_count=nscan; smart_dmr=scan_dmr;
    }
    return collect_mode(0);
}
/* Count only the entries the scanner will actually visit, after deduplication and skips. */
static const char *scan_mix(void){
    char *s=room();
    u32 count=sel==6?smart_count:nscan,dmr=sel==6?smart_dmr:scan_dmr;
    add(dec(add(dec(add(s,"FM "),count-dmr,0),"  DMR "),dmr,0),"");
    return s;
}
static int monitoring(void){ return mon && !squelch; }  /* not when the squelch was set by hand meanwhile */
static void monitor(int on){
    if(on==monitoring())return;
    if(on){ mon_sq=squelch; squelch=0; }else{ squelch=mon_sq; if(squelch==255)want(free_tune); }
    mon=(u8)on; dirty=1;
}
/* to a frequency where something was found: audible also when the squelch would stay shut */
static void listen(u32 hz,int w,int weak,int am){
    place_free(hz,1); vfo_am=(u8)(am!=0); VFO[0x19]=(u8)(1+(w!=0)); tune_free();
    if(weak && !monitoring()){ monitor(1); mon=2; mon_hz=hz; }
}
/* The range sweep. Way 1: only the synthesiser is set at each step, fast.c; way 0: Night's whole tuning at each step, three times slower, for a receiver that does not allow the other.
   What is worked out from the levels: sweep.c. Every hit is tuned to in the normal way and measured again before it counts. */
u8 sweep_way=1; u16 sweep_wait0=108;                   /* the wait after a whole tuning, in ticks of 61 us; after a step: fast_next. Not static: the cable can change them */
static u8 way,learning,need_full,gain_test,bad,hit_at; static u16 fulls; static u32 looked,last_hz,sweep_at,graphed,own[48]; static u8 nown;      /* own: carriers of the radio itself and what the user has blocked */
static int held_level,held_min;                        /* the mean level during a stop and what counts as gone, in 1/80 dB */
static int near(u32 a,u32 b){ return a-b+sw.far*sweep_step<=2u*sw.far*sweep_step; }                  /* one signal as far as this sweep can tell */
static int is_own(u32 i){ for(u32 k=0;k<nown;k++)if(near(own[k],item_hz(i)))return 1; return 0; }
static void add_own(u32 hz){ if(nown<COUNT(own))own[nown++]=hz; }
static int whole(u32 hz){
    int w=sp?plot.vw.step>=25000 && !sp_fine:ranging && range_wide,ok=way?fast_begin(hz,w):radio_tune(hz,w,"RANGE"); if(!ok)return 0;
    if(!way)fast_scale();
    fast_wait(TICKS,sweep_wait0); return 1;
}
static u32 part_of_band(u32 hz){ return (hz>=170000000u)+(hz>=250000000u)+(hz>=340000000u)+(hz>=500000000u); }      /* other dividers of the synthesiser */
static __attribute__((section(".tiny_meter"))) int measure(u32 i,int *l){                      /* 0 = no valid level: once more */
    u32 hz=item_hz(i); int all=!way || (ranging && !i) || need_full || part_of_band(hz)!=part_of_band(last_hz); last_hz=hz; looked++;
    if(all){
        need_full=1;
        if(!whole(hz))return 0;
        /* SPECTRUM: let the gain settle once at a full tune. Use the same
           gain-corrected RSSI path for all columns, even without fast_full. */
        if(sp && way)fast_wait(TICKS,1377);
        need_full=0;
    }
    else{ u32 t=TICKS; if(!fast_tune(hz)){ need_full=1; return 0; } fast_next(t); }
    *l=fast_level(); if(!way)return 1;
    if(!fast_ok()){ need_full=1; return 0; }           /* somebody has started the receiver again */
    if(gain_test && !fast_full()){
        if(++fulls>(ranging?i:looked)/4+64)gain_test=0;                 /* this receiver never seems to have it: the level is right all the same */
        if(!all){ if(!whole(hz)){ need_full=1; return 0; } *l=fast_level(); }
        need_full=1;
    }
    return 1;
}
/* what the page shows: how far above the noise, the first 8 dB large, 48 more small; with a fixed level just dBm */
static int height(int over){ int e=over<0?0:over; e=e<640?e/20:32+(e-640)/120; return -120+(e>64?64:e); }
static void graph(u32 i){
    u32 x=column(i),e=i+1u<scan.count?column(i+1u):160u; int l=sweep_level(&sw,i),v=level_i?l/80:height(l-sweep_noise(&sw,i)); if(e<=x)e=x+1;
    int fresh=(int)x!=last_col || scan.count<2;        /* several steps share a column: keep the strongest, in both directions */
    last_col=(int16_t)x; if(v<-199)v=-199; if(v>55)v=55;
    for(;x<e && x<160;x++){
        u8 *f=&falls[fall_top*160+x];
        if(fresh || v>plot.levels[x]){ plot.levels[x]=(int16_t)v; plot.real[x]=(int16_t)(l/80); plot.best[x]=(u16)i; }
        if(v+200>*f)*f=(u8)(v+200);
    }
}
static void sweep_abort(void){ fast_end(); scan_stop(&scan); go(HOME); want(free_tune); NOTE155("SCAN STOPPED","receiver does not answer",1,4000); }
static void confirm(u32 i){
    int l=0,floor=sweep_noise(&sw,i); Sense s; scan.item=(u16)i; scan.dbm=(int16_t)(sweep_level(&sw,i)/80);
    if(!stop_i)for(u32 k=0;k<nfound;k++)if(found[k].run==CURRENT_SCAN && near(found[k].hz,item_hz(i))){ shut=found[k].weak; note_found(i); return; }
    fast_end(); need_full=1;
    if(!radio_tune_am(item_hz(i),range_wide,range_am,"RANGE")){ hit_at--; if(++bad>9)sweep_abort(); return; }
    bad=0; fast_scale(); fast_wait(TICKS,sweep_wait0);
    for(int k=1;k<=24;k++){                            /* 72 ms; what is clearly nothing goes after 24 */
        l+=fast_level(); fast_wait(TICKS,49);
        if(k==8 && (sw.fixed?l<sw.fixed-160:l-floor<sw.above/2))return;                              /* a sum of 8 values in 1/10 is their mean in 1/80 */
    }
    l/=3; if(sw.fixed?l<sw.fixed:l-floor<sw.above*3/4)return;
    radio_sense(&s); for(int k=0;k<20 && s.rssi==0x7f;k++){ fast_wait(TICKS,164); radio_sense(&s); }
    if(s.rssi>0 && s.rssi!=0x7f)scan.dbm=(int16_t)-s.rssi;
    shut=!s.open;
    note_found(i); dirty=1; if(!stop_i)return;
    held_level=l; held_min=sw.fixed?sw.fixed-240:floor+(l-floor>sw.above*3/2?(l-floor)/2:sw.above*3/4); scan.threshold=-100; scan.stop=1; scan.state=SCAN_HOLD; scan.held_since=now=millis(); scan.quiet=0;
}
/* it has to be heard: the squelch wants more than the scan. Open while the signal is there, shut in its pauses */
static void hear(const Sense *s,int there){
    if(!there)radio_lift(0); else if(!radio_lift(-1)){ if(s->open)shut-=shut!=0; else if((shut=(u8)(shut+2))>8 && radio_lift(1))found[last_found].weak=1; }
}
/* during a stop: still there? The single levels of the radio jump by several dB, so a mean; half of the dB it had above the noise may go */
static inline __attribute__((always_inline)) void held(Sense *s){
    fast_scale(); int l=fast_level()*8; held_level+=(l-held_level)/8;
    int there=held_level>=held_min;
    if(s->rssi!=0x7f && s->ready)s->rssi=(int16_t)(there?60:140);
    hear(s,there);
}
static void sweep_run(void){
    if(hit_at<sw.hits){ hit_at++; confirm(sw.hit[hit_at-1]); return; }
    for(int k=0;k<16;k++){
        u32 i=sweep_at; int l; scan.item=(u16)i;
        if(!measure(i,&l) && !measure(i,&l)){ bad++; if(way && bad>3){ fast_end(); way=0; bad=0; } if(bad>4)sweep_abort(); return; }
        bad=0; if(sweep_put(&sw,i,l)){ for(;graphed<=i;graphed++)graph(graphed); dirty=1; }
        sweep_at=i+1; scan.looks++;
        if(!sweep_part(&sw,i))continue;
        sweep_find(&sw);
        if(!learning && !range_am)rl_range(&rl,&sw,from_hz,sweep_step,i);
        hit_at=0; if(sweep_at==scan.count){ sweep_at=graphed=0; sw.passes++; scan.passes++; last_col=-1; fall_top=(u8)((fall_top+23)%24); for(int x=0;x<160;x++)falls[fall_top*160+x]=0; }
        if(learning){
            static u8 any; if(i<SWEEP_MAX)any=0;
            any|=sw.hits; for(;hit_at<sw.hits;hit_at++)add_own(item_hz(sw.hit[hit_at]));
            if(!sweep_at && (!any || scan.passes>3)){ learning=0; sw.passes=0; NOTE155("DONE","antenna on again",0,4000); }
        }
        return;
    }
}
/* The channel scan. One look at the level of each channel as in the range sweep, 4.5 ms instead of 143; only where there is more than noise the ordinary visit
   with squelch or DMR decoder. Single levels of noise scatter by 6 dB (recorded on this radio, sessions/noise-20261223-071018.json), so several have to agree.
   A visit for nothing puts the channel to rest for 4 passes unless it gets stronger; a DMR channel only after two of them in a row, because a visit can miss a call.
   In `falls`: 2 bytes for each item, passes left (bit 7: a DMR item with one visit for nothing) and the level of that visit in -dBm */
#define NOBODY 0xffff
u8 chan_way=1;                                         /* 0: ordinary visits only; the cable can change it */
static u8 quick_scan,looking,came,stuck; static u16 visit=NOBODY; static u32 look_at;      /* looking: now, not visiting; visit: the item being visited; came: something was there; stuck: the quick way was given up only because the radio was busy */
/* Two channels on one frequency, DMR first in the list. Which of the two is on the air only a visit to the DMR channel can tell: the squelch opens for DMR too.
   twin: a DMR item whose visit has just met a station; empty: one that has met none; back_to: the FM item that waits for the answer */
static u16 twin=NOBODY,empty=NOBODY,back_to=NOBODY;
static int paired(u32 i){ return i && rec_type(item_ch[i-1])==3 && rec_type(item_ch[i])==1 && item_hz(i-1)==item_hz(i); }
/* The noise in 0.1 dB from -105 dBm on: one value for every 16.8 MHz from 218 MHz on, because beside a computer it differs by 10 dB from band to band. A part with few
   channels shares its neighbour's. One look below it weighs as much as four above, so it follows the lower fifth of the plot.levels, 5.5 dB under the middle of the noise, and
   steady carriers on up to three quarters of the channels do not lift it. Where there are 12 channels or more, four visits for nothing without a quiet channel between them mean
   that the noise has risen, and it is set to what they had. Tried on recorded noise: Research/channel-scan.md */
#define PARTS ((RX_HIGH>>24)-(RX_LOW>>24)+1)
#define FEW 255
static int16_t noises[PARTS]; static u8 shared[PARTS],vain[PARTS];                  /* vain: visits for nothing one after the other; FEW: not counted, too few channels */
static u32 part(u32 hz){ return (hz>>24)-(RX_LOW>>24); }
static void set_noise(u32 g,int x){ int top=vain[g]==FEW?50:350; noises[g]=(int16_t)(x>top?top:x); }      /* never above -100 or -70 dBm: a station that comes up slowly takes the noise of a part with few channels along, and is to be found all the same */
static inline __attribute__((always_inline)) void share_noise(void){
    u8 n[PARTS]; u32 g=PARTS,have=0; for(u32 p=0;p<PARTS;p++)n[p]=0;
    for(u32 i=0;i<scan.count;i++)if(!(skip[i>>3]>>(i&7)&1)){ u8 *p=&n[part(item_hz(i))]; if(*p<255)++*p; }
    for(u32 p=0;p<PARTS;p++){
        if(n[p] && (g==PARTS || (p>=20-(RX_LOW>>24))!=(g>=20-(RX_LOW>>24)) || (have>=8 && n[p]>=8))){ g=p; have=0; }      /* from 335 MHz on, other dividers and another noise */
        shared[p]=(u8)(g==PARTS?p:g); have+=n[p]; if(g<PARTS)vain[g]=have<12?FEW:0;
    }
}
static u16 seen=NOBODY,on_page=NOBODY; static int seen_level;          /* the strongest look since the last picture, 0.1 dBm: that is the channel the page shows next; on_page: the one it shows now */
static u8 mute[128],alien[128];                        /* one bit per item: its last visit has found no voice, and it has not been quiet since; alien: a DMR channel, and what is there is no DMR */
#define PUT(set,i,on) ((set)[(i)>>3]=(u8)(((set)[(i)>>3]&~(1u<<((i)&7)))|(u32)((on)!=0)<<((i)&7)))
static u32 paired_quiet;
/* A long priority call may exceed the interval. Always return to
 * the interrupted list before considering another priority visit. */
static __attribute__((noinline)) int priority_visit(void){
    if(go_on!=NOBODY){
        u16 resume=go_on;go_on=NOBODY;
        if(resume<scan.count && !HAS(skip,resume))scan.item=resume;
        return -1;
    }
    if(first_i>=scan.count || HAS(skip,first_i))return 0;
    if(first_i==scan.item){first_at=now;return 0;}
    if(now-first_at<1000)return 0;
    go_on=scan.item;scan.item=first_i;first_at=now;return 1;
}
static void look_run(void){
    if((int32_t)(now-look_at)<0 && look_at)return;
    u32 t0=TICKS; int only=0;
    int priority=priority_visit();
    if(priority){twin=empty=NOBODY;only=priority>0;}
    for(int k=0;k<8 && TICKS-t0<500;k++){              /* a DMR channel takes up to 65 ms: the keys must not wait for eight of them */
        u32 i=scan.item,hz=item_hz(i),g=shared[part(hz)]; volatile u8 *rest=falls+2*i; int l,v,hit=0,resting=*rest&0x7f,dm=rec_type(item_ch[i])==3,noise=noises[g]-1050,fm2=paired(i);
        if(fm2 && twin==i-1){ twin=NOBODY; scan_look(&scan,0,NO_LEVEL); continue; }      /* the DMR station has just been there: only its rattle would be heard */
        if(!measure(i,&l) && !measure(i,&l)){          /* a call may still have to end; otherwise the ordinary scan finds out what is wrong */
            bad=(u8)(bad+(radio_why==WHY_BUSY || radio_why==WHY_ANSWERS?1:10)); look_at=now+50;
            if(bad>39){ stuck=radio_why==WHY_BUSY || radio_why==WHY_ANSWERS; fast_end(); quick_scan=looking=0; scan_look(&scan,1,NO_LEVEL); }
            return;
        }
        int peak=l; bad=0; v=l; if(seen==NOBODY || l>seen_level){ seen=(u16)i; seen_level=l; }
        if(dm){                                        /* a station without a repeater sends half of the time: 14 looks are its 60 ms */
            for(int n=1,r=0;;n++){
                r=v>=noise+90?r+1:0; if(r==4){ hit=1; break; }
                if(r+14-n<4)break;
                fast_wait(TICKS,74); v=fast_level(); if(v>peak)peak=v;
            }
        }else if(l>=noise+60){ v=0; for(int n=0;n<4;n++){ fast_wait(TICKS,74); v+=fast_level(); } v/=4; hit=v>=noise+70; }
        if(!fast_ok()){ need_full=1; return; }
        rl_observe(&rl,hz,hit);
        if(resting){ --*rest; if(v/10<6-rest[1])hit=0; }else if(!hit)*rest=0;
        if(hit){
            rest[0]&=0x80; rest[1]=(u8)(-v/10);
            if(fm2 && empty!=i-1){ back_to=(u16)i--; scan.item=(u16)i; rest[-1]=rest[1]; }      /* the DMR channel first, also when the scan runs backwards or that one is resting or blocked */
            twin=empty=NOBODY; came=0; visit=(u16)i; looking=0; need_full=1; fast_end(); scan_look(&scan,1,v/10); return;
        }
        twin=empty=NOBODY; if(!resting)PUT(mute,i,0);
        if(l<noise+60 || resting)set_noise(g,noises[g]+(l>noise-55?1:-4));
        if(l<noise+60 && !resting && vain[g]!=FEW)vain[g]=0;
        scan_look(&scan,0,l/10);
        /* The just-completed DMR observation covered the same RF channel.
           Reuse it for its FM twin only if every sample was below the FM
           threshold. Weak peaks, forced skips and reverse scans keep their
           independent visit. Do not age a resting FM record twice. */
        if(dm && !resting && peak<noise+60 && scan.dir>0 &&
           scan.state==SCAN_WAIT && scan.item==i+1 && paired(i+1) &&
           !(rest[2]&0x7f)){
            PUT(mute,i+1,0);paired_quiet++;
            scan_look(&scan,0,peak/10);
        }
        dirty=1; if(only)return;
    }
}
static void scan_go(int mode){
    int range=mode==1;
    if(sp)return;
    monitor(0); if(due)tune_due();
    if(squelch_open() && !range){ NOTE155("SQUELCH IS OPEN","scan needs a squelch",0,2000); return; }
    if(!radio_idle() && !dmr_call()){ NOTE155("NOT NOW","transmitter is busy",0,1500); return; }
    if(range && range_count()>0xffff){ NOTE155("TOO MANY STEPS","choose a wider step",0,2500); return; }      /* the counters are 16 bits: 200 to 550 MHz in 5 kHz would be 70001 */
    shut=0; scan_found=0; scan.skip=skip; scan.count=(u16)collect_mode(mode==2); scan.by_level=0; scan.stop=1;
    bad=0; need_full=gain_test=1; fulls=0; looked=look_at=0; visit=twin=empty=back_to=NOBODY; came=quick_scan=looking=stuck=0; seen=on_page=NOBODY; for(int i=0;i<128;i++)mute[i]=0;
    if(range){
        ranging=1; sweep_step=range_step; scan.count=(u16)range_count(); scan.by_level=1; scan.stop=stop_i; cursor=-1;
        sw.avg=(int16_t*)((u32)lab_mem|0x20000000u); sw.low=sw.avg+SWEEP_MAX; sw.skip=is_own; sweep_init(&sw,scan.count,sweep_step,range_wide?25000:12500); sw.fixed=(int16_t)(level_i?(level_i*5-120)*80:0);
        sweep_clear(); sweep_at=graphed=hit_at=0; learning=0; way=sweep_way;
    }else if(chan_way){ way=quick_scan=looking=1; for(u32 i=0;i<2*COUNT(item_ch);i++)falls[i]=0; share_noise(); }
    scan.hang_ms=(u16)(hang_s[hang_i]*1000); scan.longest_ms=(u16)(longest_s[longest_i]*1000);
    scan_start(&scan,0,now);
    if(scan.state==SCAN_OFF){ say_note("NOTHING TO SCAN",scan.count?"all channels blocked":"no channel here",0,2000); return; }
    if(!range){ star_back(0); rx_for(0); }
    page=range?RANGE:SCAN; dirty=1; due=untuned=0; begin_hits();
}
static void found_scan_go(void){
    if(sp)return;
    if(!nfound)return;
    monitor(0); if(due)tune_due();
    if(squelch_open()){ NOTE155("SQUELCH IS OPEN","scan needs a squelch",0,2000); return; }
    if(!radio_idle() && !dmr_call()){ NOTE155("NOT NOW","transmitter is busy",0,1500); return; }
    shut=0; ranging=0; scan_found=1; for(u32 i=0;i<sizeof skip;i++)skip[i]=0;
    scan.skip=skip; scan.count=nfound; scan.by_level=0; scan.stop=1;
    bad=0; quick_scan=looking=stuck=0; visit=twin=empty=back_to=NOBODY; seen=on_page=NOBODY;
    scan.hang_ms=(u16)(hang_s[hang_i]*1000); scan.longest_ms=(u16)(longest_s[longest_i]*1000);
    scan_start(&scan,0,now);
    if(scan.state==SCAN_OFF)return;
    star_back(0); rx_for(0); page=SCAN; dirty=1; due=untuned=0; begin_hits();
}
/* slots_voice ages in decoder reports. Bound repeated snapshots by wall
   time too, even if RF blocks continue or the other slot is advancing.
   Only accepted addressing LC refreshes the numbers. Voice, aliases and
   slot selection can all advance Heard.at without identifying a caller. */
enum { LAB_ID_MS=SLOT_LC_LIMIT*30 };
static struct { u32 at,seen; u8 state; } lab_id[2];
static int lab_identity(unsigned ts,const Heard *h){
    if(h->lc_age>=SLOT_LC_LIMIT)return 0;
    unsigned i=ts-1;
    if(!lab_id[i].state || lab_id[i].at!=h->numbers_at){
        lab_id[i].at=h->numbers_at;
        lab_id[i].seen=now;
        lab_id[i].state=1;
    }
    return lab_id[i].state==1;
}
/* Either slot may have received addressing LC between observations.
   Reject pre-gap stamps even if voice returns within LAB_ID_MS. */
static void lab_retire(const u32 at[2]){
    for(unsigned i=0;i<2;i++){
        lab_id[i].at=at[i];
        lab_id[i].state=2;
    }
}
static void lab_forget_ids(void){
    u32 at[2];
    heard_stamps(at);
    lab_retire(at);
}
/* Tap the original receiver report before scan overrides squelch. */
static void rl_receive(const Sense *s,int periodic){
    if(rf_am || (!s->dmr && !squelch) || radio_transmitting()){
        rl.active=rl.valid=0;
        return;
    }
    Heard h;
    int synced=s->dmr && s->sync && s->ready && s->rssi>0 && s->rssi!=127;
    if(s->dmr && !synced)lab_forget_ids();
    int ts=synced?dmr.slot:0;
    int known=ts && heard_snapshot(ts-1,&h) && dmr.slot==ts && lab_identity(ts,&h);
    u32 sub=!s->dmr && s->open && rx_sub[1]==on_hz?rx_sub[0]:0;
    rl_sample(&rl,now,on_hz,on_ch,s,sub,ts,known?&h:0,periodic);
#ifdef RL_LAST
    /* The log retains historical LC. Never bind new audio to it on
       the strength of a stale snapshot, including during a PCM gap. */
    if(s->dmr && (!known || !rl.active)){
        RLCall *a=rl.active?rl_event(&rl,0):0;
        if(a && !a->slot && (ts==1 || ts==2))
            last_observe(a->event,on_hz,LAST_PROVISIONAL);
        else last_observe(0,on_hz,3);
    }
    else if(rl.active){
        RLCall *a=rl_event(&rl,0);
        last_observe(a->event,a->hz,a->mode);
    }
#endif
}
static void scan_run(void){
    if(scan.state==SCAN_WAIT){ if(ranging){ sweep_run(); return; } if(looking){ look_run(); return; } }
    Sense s; radio_sense(&s);
    int voice=s.dmr && s.sync && s.voice>=(scan.state==SCAN_HOLD?1:2);
    int skipped_visit=!ranging && visit!=NOBODY && skip[visit>>3]>>(visit&7)&1;
    static u32 scan_previous[2];
    /* Keep retiring LC throughout WAIT and HOLD stalls, even after valid clears. */
    if(!ranging && (!s.ready || s.rssi==0x7f ||
       (s.dmr && (!s.rssi || now-scan.moved>=SCAN_STALE_MS)))){
        if(s.dmr && (rl.valid || scan.seen)){
            /* A delayed poll can already contain a new addressing LC.
               Retire only generations known before the stall in that case. */
            if(s.ready && s.rssi && s.rssi!=127 && s.blocks!=scan.blocks)lab_retire(scan_previous);
            else lab_forget_ids();
        }
        rl.active=rl.valid=0;
    }
    if(!ranging && scan.item<scan.count && scan_observable(&scan,&s) && on_hz==item_hz(scan.item) &&
       on_ch==(scan_found?found[scan.item].ch:item_ch[scan.item])){
        /* Reacquisition within one DMR dwell refreshes Inspector immediately,
           but short gaps must not give this channel extra map samples. */
        int periodic=(!rl.valid && !(s.dmr && scan.heard)) || now-rl.last>=150 ||
                     rl.live.channel!=on_ch || rl.live.hz!=on_hz;
        /* HOLD accepts one voice indication. Preserve scanner input. */
        Sense observed=s;
        /* A blocked twin still contributes sync to the busy map. */
        if(skipped_visit)observed.voice=observed.open=0;
        else if(voice)observed.open=1;
        /* A fresh DMR block may change identity even at constant RSSI. */
        int speech=rl_speech(&observed);
        if(!rl.valid || periodic || (s.dmr && speech) || speech!=rl.active ||
           (rl.active && s.rssi>0 && s.rssi<rl_event(&rl,0)->peak))
            rl_receive(&observed,periodic);
    }
    /* LC reports advance independently of blocks, even during a stall.
       Remember the last poll only after retiring pre-gap generations. */
    if(!ranging && s.dmr){
        heard_stamps(scan_previous);
        /* After first sync, even a sub-period dropout can span new LC.
           No new block means no sample and no extension of the last call. */
        if(scan.heard && !s.sync){
            lab_retire(scan_previous);
            if(rl.active)rl.active=rl.valid=0;
        }
    }
    if(ranging)held(&s);
    else if(voice)s.open=1;      /* somebody speaks; the old firmware opens the call only when it knows the numbers, up to 0.7 s later */
    else if(loud_i && !s.dmr && s.ready && s.rssi!=0x7f){ int hold=scan.state==SCAN_HOLD,there=-s.rssi>=LOUD-(hold?4:0); if(hold)hear(&s,there); if(there)s.open=1; }
    if(skipped_visit)s.open=0;       /* a blocked DMR channel, asked only because of its twin */
    /* Confirmed tones arrive after DO_FOUND. Do not copy stale data
       to another frequency, digital twin, or the next scan. */
    if(scan.state==SCAN_HOLD && !scan.quiet && s.open && !s.dmr &&
       nfound && found[last_found].run==CURRENT_SCAN && found[last_found].hz==item_hz(scan.item) &&
       (ranging || scan_found || found[last_found].ch==item_ch[scan.item]) &&
       rx_sub[1]==found[last_found].hz && rx_sub[0])found[last_found].sub=rx_sub[0];
    switch(scan_step(&scan,&s,now)){
    case DO_TUNE:{
        rl.active=rl.valid=0;
        if(ranging)break;                              /* the sweep goes on by itself */
        if(scan_found){
            const Found *f=&found[scan.item];
            int ok=f->ch<SPARE?radio_channel(f->ch):radio_tune_am(f->hz,f->wide,f->am,"FOUND");
            if(!ok && (radio_why==WHY_BUSY || radio_why==WHY_ANSWERS))ok=-1;
            if(ok>0){ on_ch=f->ch; on_hz=f->hz; }
            scan_tuned(&scan,millis(),ok); dirty=1; break;
        }
        if(scan.item!=visit){
            int some=came || scan.heard,again=0;
            if(visit!=NOBODY){                         /* the visit is over */
                volatile u8 *rest=falls+2*visit; twin=empty=NOBODY; PUT(mute,visit,!came); PUT(alien,visit,rec_type(item_ch[visit])==3 && !some);
                if(rec_type(item_ch[visit])==3){ if(some){ twin=visit; *rest=0; }else{ empty=visit; *rest=*rest&0x80?4:0x80; } }else if(!some)*rest=4;
                u32 g=shared[part(item_hz(visit))]; if(some || !quick_scan){ if(vain[g]!=FEW)vain[g]=0; }else if(vain[g]!=FEW && ++vain[g]>3){ vain[g]=0; set_noise(g,1050-10*rest[1]); }
                visit=NOBODY; if(back_to!=NOBODY && !some){ scan.item=back_to; again=1; }      /* no DMR station there: now the FM channel itself, in whatever direction the scan runs */
                back_to=NOBODY;
            }
            if(quick_scan && !again){ looking=1; break; }                /* looking again, from here on */
            /* Finish the DMR and FM pair before interrupting or resuming. */
            if(!again && !(paired(scan.item) && (empty==scan.item-1 || twin==scan.item-1)))priority_visit();
            if(paired(scan.item)){
                if(twin==scan.item-1){ twin=NOBODY; scan_look(&scan,0,NO_LEVEL); break; }
                if(empty!=scan.item-1)back_to=scan.item--;
            }
            visit=scan.item; came=0;
        }
        u32 c=item_ch[scan.item]; int ok=radio_channel(c); if(!ok && (radio_why==WHY_BUSY || radio_why==WHY_ANSWERS))ok=-1; if(ok>0){ on_ch=(u16)c; on_hz=rec_hz(c); if(stuck){ stuck=0; quick_scan=need_full=1; } } scan_tuned(&scan,millis(),ok); dirty=1; break; }
    case DO_FOUND: came=1; if(!ranging)shut=0; note_found(scan.item); dirty=1; break;
    case DO_LEFT: dirty=1; break;
    case DO_ABORT: scan_found=0; go(HOME); if(free_tune)tune_free(); else show(); NOTE155("SCAN STOPPED","receiver does not answer",1,4000); break;
    }
}
static void scan_leave(int stay){
    u32 i=scan.item; int there=scan.state==SCAN_HOLD,hold=there,sf=scan_found; scan_found=0; scan_stop(&scan); dirty=1; fast_end(); if(!hold && !ranging && !sf && on_page<scan.count){ i=on_page; hold=1; }
    if(ranging && !hold && cursor>=0){ i=plot.best[cursor]; hold=1; }
    if(stay && (hold || ranging)){
        if(ranging){ int w=0; u32 hz=item_hz(i); for(u32 k=0;k<nfound;k++)if(found[k].weak && near(found[k].hz,hz))w=1; page=HOME; u32 c=stored_dmr(hz); if(c<SPARE)open_ch(c); else if(free_tune && VFO[2]==3 && in_band(hz,3)){ place_free(hz,3); tune_free(); }else listen(hz,range_wide,w,range_am); }
        else if(sf){ const Found *f=&found[i]; page=HOME; if(f->ch<SPARE)open_ch(f->ch); else listen(f->hz,f->wide,f->weak,f->am); }
        else{
            int w=radio_lift(-1); find(item_ch[i]); page=HOME; show();
            if(rec_type(item_ch[i])==3){ if(there)due=0; }                    /* the receiver holds this very channel: the call goes on */
            else if(w && !monitoring()){ monitor(1); mon=2; mon_hz=item_hz(i); }
        }
    }else{ page=HOME; if(free_tune)tune_free(); else show(); }
}
static void simplex(void){ split=0; fixed_tx=0; planned=0; }      /* a place that was found: the distance belonged to another one */

/* who has spoken on a DMR channel, in either slot: every caller once, the last one first. ch: ffff = heard in free tuning */
typedef struct { u32 from,to,when,hz; u16 ch; u8 kind,slot,cc,crypt,key; char name[17]; } Call;
static Call calls[24]; static u8 ncalls;
static void see(void){ if(sel<first)first=sel; if(sel>=first+6u)first=(u16)(sel-5); }            /* the list shows the chosen line */
typedef struct { u32 hz,code,when; u8 peak,wide,am; } FmCall;
static FmCall analog[24];
static u8 nfm;
static u32 log_count(void){return fm_log?nfm:ncalls;}
static void fm_note(u32 hz,u8 open){
    static u8 active;
    if(!open || monitoring()){
        if(active)analog[0].when=now;
        active=0;
        return;
    }
    if(!active || analog[0].hz!=hz || !tone_open){
        if(nfm<COUNT(analog))nfm++;
        for(u32 j=nfm-1;j;j--)analog[j]=analog[j-1];
        if(fm_log && (page==CALL || (page==CALLS && sel)) && sel+1u<nfm){sel++;see();}
        extern u8 rf_wide;
        analog[0].wide=rf_wide;
        analog[0].am=rf_am; analog[0].peak=0; analog[0].hz=hz;
        active=1;
    }
    analog[0].code=tone_code; analog[0].when=now;
}
static __attribute__((noinline)) void note_calls(void){
    for(u32 i=0,k;i<2;i++){
        Heard report;const Heard *h=&report;
        if(!heard_snapshot(i,&report))continue;
        /* A caller can use both slots, several groups and private calls. */
        for(k=0;k<ncalls;k++){
            const Call *q=&calls[k];
            if(q->from==h->from && q->to==h->to && q->kind==h->kind &&
               q->slot==i+1 && q->cc==h->cc && q->hz==on_hz && q->ch==on_ch)break;
        }
        if(k==ncalls || now-calls[k].when>2000){       /* speaks again: to the top */
            Call c; if(k<ncalls)c=calls[k]; else{ c.name[0]=0; if(ncalls<COUNT(calls))ncalls++; else k--; }
            if(!fm_log && (page==CALL || (page==CALLS && sel))){ sel=(u16)(sel==k?0:sel<k?sel+1:sel); if(sel>=ncalls)sel=(u16)(ncalls-1); see(); }        /* the cursor stays with its caller */
            for(;k;k--)calls[k]=calls[k-1];
            calls[0]=c;
        }
        Call *c=&calls[k]; c->from=h->from; c->to=h->to; c->when=now; c->ch=on_ch; c->hz=on_hz; c->kind=h->kind; c->slot=(u8)(i+1); c->cc=h->cc; c->crypt=h->crypt; c->key=h->key;
        if(h->got&1)slots_alias(h,c->name);
        if(on_ch==0xffff && free_tune && on_hz==vfo_hz){ VFO[0x10]=h->cc; cc_hz=on_hz; if(dmr_rx==RX_ALL && !rx_before[1])VFO[0x11]=(u8)(i+1); }      /* free tuning learns from what it hears */
    }
}
static const char *contact(u32 id){ for(u32 r=CPS+0x1024;r<CPS+0x7024;r+=0x18)if(MEM32(r+4)==id && MEM16(r))return label(r+8); return 0; }      /* id: the number, in the top byte the kind: 0x40 a person, 0x80 a group */
static const char *who(u32 from){                      /* a name: from the owner's own list, or the one that came with a call. 0: none */
    const char *n=contact(from|0x40000000); if(n && !*n)n=0; for(u32 k=0;!n && k<ncalls;k++)if(calls[k].from==from && calls[k].name[0])n=calls[k].name; return n;
}
static u8 sms_at; static u32 sms_when[8];
static Write wr_t; static u32 wr_to,wr_sent; static u8 wr_one,wr_dial;
extern u8 mic_try; extern volatile u32 mic_now,mic_best,mic_high;
/* dB under full strength: of the mean square * 15 (mic_level), or of a highest number */
static u32 mic_db(u32 v,int power){ if(!v)return 99; int e=0; while(v>>e>1)e++; int f=(int)(((e>7?v>>(e-7):v<<(7-e))&127)*8/128),q=(e*8+f)*301*(power?1:2)/800,d=power?102-q:90-q; return (u32)(d<0?0:d); }      /* 10 lg 15 + 90.3 = 102 */
static const char *person(u32 from){ const char *n=who(from); return n?n:num("",from,""); }
static const char *group(u32 kind,u32 to){ if(kind==3)return num("PRIVATE ",to,""); if(to==0xffffff)return "ALL CALL"; const char *n=contact(to|0x80000000u); return n?n:num("TG ",to,""); }
/* two texts in the 16 px letters that share `room` pixels. A cut number reads as another number, so nothing is cut: r, or the shorter s, or nothing */
static int both(const char *l,const char *r,int room){ return (l?width(N_,l):0)+width(N_,r)<=room; }
static const char *beside(const char *l,const char *r,const char *s,int room){ return !r || both(l,r,room)?r:s && both(l,s,room)?s:0; }
/* who has called whom: the name if it fits beside the group or at least beside its number, else the number */
static void talk(const char **l,const char **r,u32 kind,u32 to,u32 from,int named,int room){
    const char *g=group(kind,to),*s=kind==3?"PRIVATE":to==0xffffff?g:num("TG ",to,""),*n=named?who(from):0;
    if(!n || !both(s,n,room))n=num("",from,"");
    *l=both(g,n,room)?g:s; *r=n;
}
static const char *cipher(u32 crypt,u32 key){ return !crypt?0:crypt==1?"ENCRYPTED":num(crypt==2?"KEY ":"NO KEY ",key,""); }
/* Spectrum around the frequency of HOME: the sweep of the range scan (measure) over the window of mod/view.c. `ranging` is set for it, as measure and whole ask it.
   Holding tunes free tuning; what HOME had is put back on leaving. FM or DMR: as a channel stored there, else as HOME */
static u8 sp_max,sp_mask; /* one-based column, zero disables */
static u8 sp_help,sp_span=2,sp_thr,sp_view,sp_mode; static int sp_col; static u16 sp_i; static u32 sp_mark,sp_t,sp_aged,sp_ms;
static struct { u32 rec[11],cc; u8 used,free,lent,slot,set,before,rx,am; } sp_was __attribute__((section(".small_bss")));       /* free tuning as it was: a hold makes use of it */
static void sp_pass(void){ sp_i=0; need_full=1;gain_test=0; fulls=0; sp_t=millis(); }
/* SPECTRUM owns the uncached range scratch only while the scanner is off.
   Keep the 24-row scan tail and its independent index untouched. */
enum { HD_ROWS=64, HD_BYTES=HD_ROWS*VIEW_COLS };
_Static_assert(HD_BYTES+VIEW_COLS<=LAB_LOG*4,"HD scratch");
#define hd ((u8*)((u32)lab_mem|0x20000000u))
static u8 hd_top,hd_n,hd_speed;
/* Repeat only the last complete row, spaced by tuner progress. */
extern void hd_repeat(u8 *base,unsigned top);
static void sp_forget(void){ sp_mask=sp_max=0; for(u32 i=0;i<HD_BYTES+VIEW_COLS;i++)hd[i]=0; hd_top=hd_n=0; sp_ms=0; sp_pass(); }          /* the window has changed */
static void sp_start(void){
    if(sp || rl.mode || scan.state!=SCAN_OFF)return;
    monitor(0); if(due)tune_due();
    if(!radio_idle() && !dmr_call()){ NOTE155("NOT NOW","transmitter is busy",0,1500); return; }
    u32 r=rec_now(),hz=MEM32(r+4); if(hz<RX_LOW || hz>RX_HIGH || !type_now()){ r=(u32)vfo_rec; hz=vfo_hz; }
    sp_mode=(u8)(MEM8(r+2)==3?2:MEM8(r+0x19)==2); sp_mark=hz;
    for(int i=0;i<11;i++)sp_was.rec[i]=vfo_rec[i]; sp_was.am=vfo_am; sp_was.cc=cc_hz; sp_was.used=vfo_used; sp_was.free=free_tune; sp_was.lent=lent; sp_was.slot=slot_1[1]; sp_was.set=rx_set[1]; sp_was.before=rx_before[1]; sp_was.rx=rx_free?dmr_rx:rx_kept;
    view_window(&plot.vw,hz,sp_span); sp_col=view_col(&plot.vw,hz); if(sp_col<0)sp_col=VIEW_COLS-1;
    sp_help=0; sp=SP_SWEEP; ranging=1; way=sweep_way; bad=0; page=SPECTRUM; dirty=1; due=untuned=0; sp_aged=now; sp_forget();
}
/* The frequency of the cursor. A column is seldom on a channel: a stored one within half a column is meant, else one of the VFO raster */
static u32 sp_channel(u32 hz){                         /* the nearest stored channel within half a tuning, SPARE = none */
    u32 best=SPARE,tol=plot.vw.step/plot.vw.parts/2; if(tol<3125)tol=3125;
    for(u32 c=0;c<SPARE;c++)if(rec_type(c)){ u32 f=rec_hz(c),d=f>hz?f-hz:hz-f; if(d<tol || (d==tol && best==SPARE)){ tol=d; best=c; } }
    return best;
}
static u32 sp_at(void){
    u32 hz=view_hz(&plot.vw,sp_col),c; if(hz==sp_mark)return hz;
    c=sp_channel(hz); if(c<SPARE)return rec_hz(c);
    u32 r=steps[step_i],g=(hz+r/2)/r*r,h=plot.vw.step/plot.vw.parts/2; return g-hz+h<=2*h?g:hz;      /* the raster is the step of the VFO */
}
static int sp_level(u32 hz){ return whole(hz)?fast_level():-9999; }
static u32 sp_pick(void){                              /* sp_at; but when a neighbour in the same tuning may be meant, all with the narrow filter: a signal on the neighbour is as strong there, and far weaker on the other side */
    u32 hz=view_hz(&plot.vw,sp_col),tol=plot.vw.step/plot.vw.parts/2,a=sp_at(),best=a,by[2]={0,0}; int la=-9999,top=0; if(tol<3125)tol=3125;
    for(u32 c=0;c<SPARE;c++)if(rec_type(c)){ u32 f=rec_hz(c); if(f<=hz && hz-f<=tol && f>by[0])by[0]=f; if(f>hz && f-hz<=tol && (!by[1] || f<by[1]))by[1]=f; }
    sp_fine=1;
    for(int k=0;k<2;k++){
        u32 f=by[k]; if(!f || f==a)continue;
        if(la==-9999)la=sp_level(a);
        int l=sp_level(f); if(l>=la-30 && l>sp_level(2*a-f)+60 && (best==a || l>top)){ best=f; top=l; }
    }
    sp_fine=0; return best;
}
static void sp_open(u32 hz){
    u32 c=first_channel(hz,MATCH_EITHER);
    int m=c==SPARE || hz==sp_mark?sp_mode:rec_type(c)==3?2:MEM8(CH_REC(c)+0x19)==2;
    if(m==2 && in_band(hz,3)){ place_free(hz,3); tune_free(); }else listen(hz,m==1,0,c==SPARE && is_airband(hz));
}
static void sp_to(int state){                          /* sweep, hold at the cursor, hold with the squelch open */
    dirty=1;
    if(state==SP_OPEN && VFO[2]==3)state=SP_SWEEP;     /* a digital call has no squelch */
    if(state==SP_SWEEP){ monitor(0); due=untuned=0; need_full=1; sp=SP_SWEEP; sp_aged=now; sp_t=0; return; }          /* goes on with the same tuning */
    if(sp==SP_SWEEP){ u32 hz=sp_pick(); fast_end(); need_full=1; sp=(u8)state; sp_open(hz); }
    sp=(u8)state; if(state==SP_OPEN)monitor(1);
}
static void sp_leave(int stay){
    u32 hz=sp==SP_SWEEP?stay?sp_pick():sp_at():vfo_hz; int go_there=stay && hz!=sp_mark && (sp!=SP_SWEEP || sp_col!=view_col(&plot.vw,sp_mark));
    monitor(0); fast_end(); sp=SP_OFF; ranging=0; need_full=1; page=HOME; dirty=1;
    if(lab_scope && !stay)page=RADIO_LAB;
    lab_scope=0;
    for(int i=0;i<11;i++)vfo_rec[i]=sp_was.rec[i]; vfo_am=sp_was.am; cc_hz=sp_was.cc; vfo_used=sp_was.used; free_tune=sp_was.free; lent=sp_was.lent; slot_1[1]=sp_was.slot; rx_set[1]=sp_was.set; rx_before[1]=sp_was.before; if(rx_free)dmr_rx=sp_was.rx; else rx_kept=sp_was.rx;
    if(!go_there){ want(free_tune); return; }
    simplex(); u32 c=stored_dmr(hz); if(c<SPARE)open_ch(c); else sp_open(hz);
}
/* PTT is pressed. What is swept ends first: where it stays on a signal that one is answered, else the place from before it. 1: tuned, may be sent. The other pages stay and come back afterwards */
u32 app_parrot_context(int save){
#ifdef OWN_TX
    static u32 record,hz,rx,tx,watts_used;
    if(due || untuned || rev || sp || scan.state!=SCAN_OFF || (!free_tune && !nchan) ||
       type_now()!=1 || !app_may_send() || (ptt_down() && !rec_parrot_tx))return 0;
    u32 r=rec_now(),f=MEM32(r+4);
    if(f!=on_hz || f!=tx_hz())return 0;
    if(save){record=r;hz=f;rx=tone_at(r+0x1c);tx=app_send_tone();watts_used=tx_power();}
    if(record==r && hz==f && rx==tone_at(r+0x1c) && tx==app_send_tone() &&
       watts_used==tx_power())return r;
#else
    (void)save;
#endif
    return 0;
}
static u8 auto_draft,auto_edit;
int app_ptt(void){ if(guide_text || page==SAT_RX)return 0;
    if(rl.mode || survey_inhibit)return 0;
    int moved=0; wake(); if(power==P_OFF)return 1;       /* refused anyway: the scan goes on */
    if(sp){ int stay=sp!=SP_SWEEP; sp_leave(stay); moved=1; }
    else if(scan.state!=SCAN_OFF){ int stay=scan.state==SCAN_HOLD,found=ranging; scan_leave(stay); if(stay && found)simplex(); moved=1; }
    return !moved && (!app_may_send() || (!due && !untuned && (free_tune || nchan)));
}
static int sending(void){ return radio_transmitting() && ptt_down(); }      /* then keys and knob change nothing */
static void sp_run(void){
    static u32 t_draw;
    if(sp!=SP_SWEEP){ tune_due(); wake(); if(now-t_draw>=150){ t_draw=now; dirty=1; } return; }
    u32 t0=TICKS;
    for(int k=0;k<16 && TICKS-t0<500;k++){
        int l;
        if(!measure(sp_i,&l) && !measure(sp_i,&l)){
            bad++; if(way && bad>3){ fast_end(); way=0; bad=0; need_full=1; }
            if(bad>4){ sp_leave(0); NOTE155("SPECTRUM STOPPED","receiver does not answer",1,4000); }
            return;
        }
        bad=0; if(sp_i/plot.vw.parts+1!=sp_mask)view_put(&plot.vw,sp_i,l,sp_max); dirty=1;
        if(++sp_i<VIEW_COLS*plot.vw.parts){
            /* The first full tune already costs about 23 fast steps. On the
               160-point raster charge it to the first display interval. */
            unsigned phase=plot.vw.parts==1?sp_i+22u:sp_i;
            unsigned interval=plot.vw.parts==1?23u:40u;
            if(hd_speed<3 && !(phase%(interval<<hd_speed))){
                hd_repeat(hd,hd_top);
                hd_top=(hd_top+63)&63;if(sp_view==SPEC_FALL && !urgent_draw)urgent_draw=2;
            }
            continue;
        }
        if(sp_t)sp_ms=millis()-sp_t; sp_pass();                 /* not after a hold: that pass was cut in two */
        view_scale(&plot.vw);
        /* Store contrast at acquisition. A new noise floor must not recolour history. */
        int commit=hd_speed<=3 || ++hd_n>=(1u<<(hd_speed-3));
        if(commit){hd_n=0;hd_top=(hd_top+63)&63;if(sp_view==SPEC_FALL)urgent_draw=1;}
        for(int x=0;x<VIEW_COLS;x++){
            int d=(plot.vw.level[x]-plot.vw.floor)/10;
            /* Preserve weak signals, reserve warm colours for strong peaks. */
            int k=d<=10?4+d/3:d<=25?10+2*(d-10):40+(d-25)*23/60;
            u8 *peak=hd+HD_BYTES+x;
            if(k>*peak)*peak=k>63?63:k;
            if(commit){hd[hd_top*160+x]=*peak;*peak=0;}
        }
        break;
    }
    view_age(&plot.vw,now-sp_aged); sp_aged=now;
}
static inline __attribute__((always_inline)) void sp_turn(int d){                            /* the knob moves the window by half its width; it ends a hold */
    if(dark){ wake(); return; }
    if(lab_scope && (ptt_down() || radio_transmitting()))return;
    last_key=now; if(sp!=SP_SWEEP)sp_to(SP_SWEEP);
    if(view_move(&plot.vw,d))sp_forget();
    dirty=1;
}
/* UP, DOWN: to the next signal, held column by column.  * hold, open, on.  # strongest.  5 width, 7 threshold, 8 view.  MENU stays there, EXIT goes back */
static void sp_key(u32 k,int how,int d,int n){
    int c=-1;
    if(k==K_EXIT){ sp_leave(0); return; }
    if(k==K_MENU){ sp_leave(1); return; }
    if(k==K_STAR)sp_to(sp==SP_OPEN?SP_SWEEP:sp+1);
    if(lab_scope && n>=1 && n<=3){
        c=rl_peak(&plot.vw,view_threshold(&plot.vw,sp_thr),n-1);
        if(c<0)NOTE155("NO PEAK","Check threshold",0,900);
    }
    if(n==5){ u32 hz=sp==SP_SWEEP?sp_at():vfo_hz; sp_span=(u8)((sp_span+1)%VIEW_SPANS); view_window(&plot.vw,hz,sp_span); sp_col=view_col(&plot.vw,hz); if(sp_col<0)sp_col=VIEW_COLS-1; sp_forget(); }
    if(n==9){
        sp_mask=sp_mask==sp_col+1?0:sp_col+1;
        if(sp_mask){
            plot.vw.peak[sp_col]=plot.vw.level[sp_col]=VIEW_NONE;
            hd[HD_BYTES+sp_col]=0;
        }
        say_note(sp_mask?"MASK":"UNMASK","9 TOGGLE",0,900);
    }
    if(n==4)sp_max^=1;
    if(n==0)sp_help^=1;
    if(n==6)hd_speed=hd_speed==6?0:hd_speed+1;
    if(n==7)sp_thr=(u8)((sp_thr+1)%VIEW_THRESHOLDS);
    if(n==8)sp_view=(u8)((sp_view+1)%SPEC_VIEWS);
    if(k==K_HASH)c=view_strongest(&plot.vw);
    if(d){
        if(how==KEY_DOWN)c=view_next(&plot.vw,sp_col,d,view_threshold(&plot.vw,sp_thr));
        if(c<0){ c=sp_col+d; c=c<0?0:c>=VIEW_COLS?VIEW_COLS-1:c; }
    }
    if(c>=0){ sp_col=c; if(sp!=SP_SWEEP){ sp_open(sp_at()); if(sp==SP_OPEN){ if(VFO[2]==3)sp=SP_HOLD; else monitor(1); } } }
}
static void sp_draw(Head h,int16_t live){
    static const char *const width_l[VIEW_SPANS]={"0.4M","0.8M","1.6M","4M","8M","0.2M"},*const auto_l[5]={"AUTO","AUTO+3","AUTO+6","AUTO+10","AUTO+15"};
    u32 hz=sp==SP_SWEEP?sp_at():vfo_hz,c=sp_channel(hz),k=dmr.slot?dmr.slot-1u:0,by=sp==SP_HOLD && VFO[2]==3 && dmr.slot && (dmr.heard[k].known&7)==3?dmr.heard[k].from:0;      /* by: who speaks where the page holds */
    h.tag=sp_view==SPEC_FALL?"WATERFALL":sp_view==SPEC_GRAPH?"GRAPH":"SPECTRUM"; h.info[0]=width_l[sp_span]; h.ic[1]=C_DIM; h.ic[2]=C_GR; h.info[2]=sp==SP_HOLD?"HOLD":sp==SP_OPEN?"OPEN":0;
    if(sp_ms){ char *s=room(),*p=decimal(s,(sp_ms+50)/100,2,10); add(p,"S"); h.info[1]=s; }
    SpecView v={h,hz,sp==SP_SWEEP?(int16_t)(plot.vw.level[sp_col]/10):live,sp_thr<5?auto_l[sp_thr]:num("-",135u-sp_thr*5u," DBM"),
        {mhz(plot.vw.left,3),mhz(plot.vw.left+(VIEW_COLS-1)*plot.vw.step,3),C_DIM,C_DIM},by?person(by):c<SPARE?chname(c):"NEW",&plot.vw,hd,HD_ROWS,hd_top,(int16_t)view_threshold(&plot.vw,sp_thr),(int16_t)view_col(&plot.vw,sp_mark),(int16_t)sp_col,sp_view};
    if(lab_scope && !by && sp==SP_SWEEP)v.name="1-3 PEAK";
    if(sp_view==SPEC_FALL){
        static const char *const speeds[]={"0 Help 6:8x","0 Help 6:4x","0 Help 6:2x","0 Help 6:1x","0 Help 6:1/2","0 Help 6:1/4","0 Help 6:1/8"};
        v.name=speeds[hd_speed];
    }
    if(sp_help){
        v.foot.l="5 WIDTH";v.foot.r="8 VIEW";v.name="6 Speed 0 Back";
        v.h.tag="HELP";v.h.info[0]="4 MAX";v.h.info[1]="9 MASK";
    }else if(sp==SP_SWEEP && sp_view!=SPEC_FALL && !lab_scope)v.name="0 HELP";
    if(sp_max && !sp_help && sp==SP_SWEEP)v.name="MAX # GO";
    page_spectrum(&v);
}

/* frequency entry. entry_for: 0 free tuning, 1 and 2 the ends of the range scan, 3 and 4 receive and transmit in the channel editor */
static void edit_typed(int what,u32 hz);
static u8 editor_mode(void);
static u8 entry_mode,entry_step;                       /* 0 FM 12.5, 1 FM 25, 2 AM, 3 DMR; the step, which counts only when a frequency is taken */
static void entry(int what){ entry_for=(u8)what; u32 r=vfo_used || !nchan?(u32)vfo_rec:CH_REC(cur_ch()); entry_mode=(u8)(what==5?MEM8(r+2)==3?3:MEM8(r+0x19)==2:what>2?editor_mode():what?range_wide:MEM8(r+2)==3?3:vfo_used && vfo_am?2:MEM8(r+0x19)==2); entry_mode_set=0; entry_step=step_i; page=ENTRY; ntyped=0; typed[0]=0; bad_entry=0; dirty=1; }
static void entry_done(void){
    u32 k=0; for(int i=0;i<6;i++)k=k*10+(u32)(i<ntyped?typed[i]-'0':0);
    u32 hz=k*1000,g=(hz+6249)/6250*6250;               /* 446.006 means 446.00625, 433.012 means 433.0125 */
    if(k%5 && g/1000==k)hz=g;
    if(!in_band(hz,entry_for==5?VFO[2]:1)){ bad_entry=1; ntyped=0; typed[0]=0; dirty=1; return; }
    if(entry_for==5){set_tx(hz);page=QUICK;return;}
    if(entry_for==0){                                  /* DMR where there is none: taken all the same, in FM */
        int t=entry_mode==3 && may_be(hz,3)?3:1; place_free(hz,t); step_i=entry_step;
        if(entry_mode_set){ vfo_am=(u8)(t==1 && entry_mode==2); VFO[0x19]=(u8)(entry_mode==1?2:1); }
        else if(t==1 && is_airband(hz)){ vfo_am=1; VFO[0x19]=1; }
        page=HOME; tune_free(); return;
    }
    if(entry_for>2){ edit_typed(entry_for,hz); return; }
    band_i=0;
    if(entry_for==1){ from_hz=hz; if(to_hz<=hz)to_hz=hz+1000000>RX_HIGH?RX_HIGH:hz+1000000; }
    else{ to_hz=hz; if(from_hz>=hz)from_hz=hz<RX_LOW+1000000?RX_LOW:hz-1000000; }
    page=RANGESET; sel=(u16)entry_for; dirty=1;
}

static inline __attribute__((always_inline)) u32 tone_index(u32 v){ u32 i=0; for(;i<COUNT(tones) && tones[i]!=v;i++); return i<COUNT(tones)?i:0; }
static void arts_move(u32,u32);
static u8 clip_slot,tx_choice;
static u8 full_seen;
static u32 clip_revision,tx_revision,clip_shown[REC_SLOTS];
static int clip_current(void){
    return rec_slot_head(clip_slot) && rec_revision(clip_slot)==clip_revision;
}
static int clip_tx_candidate(unsigned slot){
    return rec_tx_candidate(slot);
}
static const char *clip_length(const RecHead *h){
    if(!(h->flags&LAST_FLAG) && h->pad[10]!=LAST_TAG)
        return num("",(h->frames+49u)/50u,"s");
    if(h->flags!=LAST_FLAG || h->pad[10]!=LAST_TAG ||
       !h->frames || h->frames>LAST_LIMIT)return "ERR";
    unsigned ms=15u*h->frames;
    char *s=room(),*p=dec(s,ms/1000u,0);
    *p++='.';
    add(dec(p,ms%1000u,3),"s");
    return s;
}
static const char *clip_name(u8 slot,int numbered){
    const RecHead *h=rec_slot_head(slot);
    if(!h)return numbered?num("",slot+1," EMPTY"):"";
    char *s=room(),*p=s;
    if(numbered)p=add(dec(s,slot+1,0),rec_protection(slot)==2?"*":" ");
    if(h->pad[0]){
        for(unsigned j=0;j<9 && h->pad[j];j++)
            *p++=h->pad[j]>=32 && h->pad[j]<=126?h->pad[j]:'?';
        *p=0;
    }else if(!numbered)return "";
    else add(p,h->flags&LAST_FLAG?"LAST":h->flags&REC_IMPORT?"IMPORT":h->flags&REC_MANUAL?"MIC":
        h->flags&REC_FLAG_TX?"TX":h->mode==REC_AM?"AM":h->mode==REC_DMR?"DMR":"FM");
    return s;
}
#include "app_edit.h"
#ifdef OWN_TX
static const char *tx_label(u32 tone){
    u32 kind=tone>>14,v=tone&0x3fff;
    if(!kind || !v)return 0;
    char *b=room(),*p=add(b,"TX ");
    if(kind==1)add(p,tone_text(v));
    else add(dec(add(p,"D"),v,3),kind==2?"N":"I");
    return b;
}
#endif
#include "arts_ui.h"

/* lists */
/* lines the knobs already know. My ID is the next one, so those numbers stay put */
static u32 radio_base(void){
    u32 n=type_now()==3 && !free_tune?7u:8u;
#ifdef OWN_TX
    if(!tx_home)n++;                                   /* Amplifier, after Global power */
#endif
    return n;
}
static int rx_bank(int digital){return digital+2*((digital?dmr_level:fm_level)==2);}
static const char *rx_value(int bank,int k){
    int v=dynamics[bank][k],comp=bank>=2;
    if(k==3)return num("",rx_ms(v)," ms");
    int ratio=comp && k==1;
    int x=ratio?v+10:5*(!k?v-(comp?120:72):k==1?v:comp?v-24:-v);
    char *s=room(),*p=s;
    if(x<0){*p++='-';x=-x;}else if(x && !ratio)*p++='+';
    add(decimal(p,x,2,10),ratio?":1":" dB");return s;
}
static u32 list_total(void){
    switch(page){ case ZONES: return ZONE0+nzones(); case LIST: return nchan; case SCANSET: return 6+(scope==ALL || scope==MINE); case RANGESET: return 9; case FOUND: return nfound?nfound+1u:0; case CALLS: return log_count(); case RADIO: return radio_base()+(arts_available()?5:1); case KEYS: return 8; case FMAGC: return 13; case TXAUDIO: return 10; case REC: return 8; case CLIPS: return 1+REC_SLOTS; case CLIP: return 3+!!rec_protection(clip_slot); case SCREEN: return SCREEN_N; case QUICK: return nquick; case EDIT: return e_new?E_DELETE:E_DELETE+1; case MEMBERS: return nzones()+(nzones()<32); }
    return 0;
}
static u32 item(u32 i){ return page==QUICK?quick[i]:page*8u+i; }
static inline __attribute__((always_inline)) int skipped(u32 c){ return blocked[c>>3]>>(c&7)&1; }
static Row row(u32 i){
    if(page==EDIT)return edit_row(i);
    if(page==MEMBERS)return tick_row(i);
    Row r={0,0,0,C_FG,C_DIM,0,-1}; u32 c=cur_ch(),rec=rec_now(),p=page; int digi=type_now()==3;
    static const char *const quick_l[]={"Start scan","Monitor","In the scan","Step","Range scan","Copy to VFO","Last calls","Spectrum"},*const keys_l[]={"TOP","TOP+SIDE 1","SIDE 1","SIDE 1 hold","SIDE 2","SIDE 2 hold","Long press","Defaults"};
    if(p==QUICK){ p=quick[i]>>3; i=quick[i]&7; }
    static const char *const scan_l[]={"Scan","After signal","Stay","Stop at","Blocked","START","SMART SCAN"},*const range_l[]={"Band","From","To","Step","Mode","Width","Signal from","On signal","START"},
        *const radio_l[]={"Squelch","Channel width","Power","RX CTCSS/DCS","TX CTCSS/DCS","Global power"},*const screen_l[]={"Brightness","Light","After that","RX hold","Time","Key beep"};
    switch(p){
    case ZONES: r.l=scope_name(i); if(i<ZONE0)r.lc=C_CY; else{ int m=(int)(marked>>(i-ZONE0)&1); r.r=i==scope?(m?"+ ON":"ON"):num(m?"+ ":"",ZONE_COUNT(i-ZONE0),""); if(m)r.lc=r.rc=C_OR; char *q=room(); add(add(dec(q,i-ZONE0+1,0)," "),r.l); if(i<ZONE0+9 && both(q,r.r,146))r.l=q; }      /* the digit that calls it with TOP held */ if(i==MINE){ u32 k=0; for(u32 m=marked;m;m&=m-1)k++; r.r=k?num("+ ",k,""):"# MARKS"; } if(i==scope){ if(i<ZONE0)r.r="ON"; r.rc=C_GR; } break;
    case LIST:{ char *s=room(); add(add(add(s,mhz(rec_hz(chan[i]),3)),"  "),chname(chan[i])); r.l=s; r.r=rec_type(chan[i])==1?"FM":"DMR"; if(i==at)r.lc=C_GR; break; }
    case SCANSET: r.l=scan_l[i];
        if(i==0){ r.r=scope_name(scope); if(page==QUICK)r.l="Zone"; } if(i==1)r.r=num("wait ",hang_s[hang_i]," s"); if(i==2)r.r=longest_s[longest_i]?num("",longest_s[longest_i]," s"):"until end";
        if(i==3)r.r=loud_i?num("-",(u32)-LOUD," dBm"):"VOICE"; if(i==4){ u32 n=nown; for(u32 k=0;k<1024;k++)n+=blocked[k>>3]>>(k&7)&1; r.r=num("",n,n?"  clear":""); } if(i==5 || i==6){ r.lc=r.rc=C_GR; r.r=num("",i==6?smart_count:nscan," ch"); } break;
    case RANGESET: r.l=range_l[i];
        if(i==0){ r.r=bands[band_i].name; r.rc=band_i?C_CY:C_DIM; } if(i==1)r.r=mhz(from_hz,3); if(i==2)r.r=mhz(to_hz,3); if(i==3)r.r=khz(range_step); if(i==4){ r.r=range_am?"AM":"FM"; r.rc=range_am?C_CY:C_FG; } if(i==5)r.r=range_wide?"25 kHz":"12.5 kHz";
        if(i==6)r.r=level_i?num("-",120u-level_i*5u," dBm"):"AUTO"; if(i==7)r.r=stop_i?"stop":"go on"; if(i==8){ r.lc=r.rc=C_GR; r.r=num("",range_count()," steps"); } break;
    case FOUND:{ if(i==nfound){ r.l="SCAN FOUND"; r.r=num("",nfound," ch"); r.lc=r.rc=C_GR; break; } const Found *f=&found[i]; int b=(f->dbm+120)*28/60; r.l=mhz(f->hz,3); r.m=f->sub?found_sub(f->sub):f->ch<SPARE?chname(f->ch):f->am?"AM":0; r.r=num("x",f->times,""); r.bar=(int8_t)(b<1?1:b>28?28:b); r.bc=heat(f->dbm); break; }
    case CALLS:{ if(fm_log){const FmCall *a=&analog[i]; r.l=mhz(a->hz,3); if(a->code)r.r=found_sub(a->code);break;} const Call *q=&calls[i]; talk(&r.r,&r.l,q->kind,q->to,q->from,1,144); if(q->kind==3)r.r="PRIVATE"; if(now-q->when<1000)r.lc=C_GR; break; }
    case TXAUDIO:{                                     /* how the own voice goes on the air, FM and DMR */
        static const char *const l[]={"Mic gain","Mic fine","Compressor","Bass","Middle","Treble","Speaker amp","Speaker level","Talker Alias","Alias text"},*const c[]={"OFF","LOW","MID","HIGH"};
        r.l=l[i]; if(!i)r.r=num(mic_step>8?"+":"",(mic_step-8u)*3,"dB"); else if(i==2){ r.r=c[tx_comp&3]; r.rc=tx_comp?C_GR:C_DIM; }
        else if(i==6)r.r=num("",spk_amp,"");
        else if(i==8){ r.r=alias_tx?"ON":"OFF"; r.rc=alias_tx?C_GR:C_DIM; }
        else if(i==9){ r.r=ta_text[0]?ta_text:"SET"; r.rc=ta_text[0]?C_CY:C_DIM; }
        else{ int v=i==7?(int)spk_level-26:i==1?2*((int)mic_step2-MIC_FINE):3*((int)tx_eq[i-3]-3); r.r=num(v>0?"+":v<0?"-":"",(u32)(v<0?-v:v),"dB"); r.rc=i==7?C_FG:v?C_CY:C_DIM; } break; }
    case CLIP:
        r.l=i==0?(rec_play_spk && rec_play_slot==clip_slot?"Stop":"Play"):i==1?"Rename":i==2?"Delete":
            rec_protection(clip_slot)==2?"Unprotect":"Protect";
        if(i==2)r.lc=C_RD;
        break;
    case CLIPS:{
        if(!i){ r.l="Record mic"; r.r=rec_manual?num("STOP ",rec_active_ms(now)/1000u,"s"):"START"; r.rc=rec_manual?C_RD:C_GR; break; }
        u8 sl=i-1;
        const RecHead *h=rec_slot_head(sl);
        /* A pending recording already has its new revision. An EMPTY
           row must not authorize it when finish_slot publishes it. */
        clip_shown[sl]=rec_revision(sl)-!h;
        r.l=clip_name(sl,1);
        if(h){
            int playing=rec_play_spk && rec_play_slot==sl;
            r.r=playing?"PLAY":clip_length(h);
            r.rc=playing?C_GR:rec_tx_arm && rec_tx_slot==sl?C_OR:C_FG;
        }else r.lc=C_DIM;
        break;
    }
    case REC:{
#ifdef OWN_TX
        if(i==0){ static const char *const m[]={"OFF","RX","RX+TX","PARROT 1X"}; r.l="Auto rec"; r.r=m[(auto_edit?auto_draft:rec_auto)%4]; r.rc=rec_auto==3?C_OR:rec_auto?C_GR:C_DIM; break; }
#else
        if(i==0){ static const char *const m[]={"OFF","RX","RX+TX"}; r.l="Auto rec"; r.r=m[rec_auto%3]; r.rc=rec_auto?C_GR:C_DIM; break; }
#endif
        if(i==1){ r.l="Recordings";r.r=rec_manual?"REC":">";break; }
        if(i==2){ r.l="TX Replay";r.r=rec_tx_arm && !rec_parrot_tx?clip_name(rec_tx_slot,1):"OFF";r.rc=rec_tx_arm?C_OR:C_DIM;break; }
        if(i==3){r.l="Instant replay";r.r=replay_left?"STOP":replay_blocks?num("",(replay_blocks*15+999)/1000," s"):"EMPTY";r.rc=replay_left?C_GR:C_CY;break;}
        if(i==4){r.l="Replay depth";r.r=num("",replay_depth()," s");r.rc=C_CY;break;}
        if(i==5){r.l="Hold for USB";r.r=replay_held()?"HELD":"OFF";r.rc=replay_held()?C_OR:C_DIM;break;}
        if(i==7){r.l="Play level";r.r=rec_level?"ON":"OFF";break;}
        if(i==6){r.l="Replay mode";r.r=replay_time().chain?"CHAIN":"LAST";r.rc=C_CY;break;}
        break;
    }
    case FMAGC:{
        int digital=i>=8,mode=digital?dmr_level:fm_level,j=i&7;
        if(!j){r.l=digital?"DMR Mode":"FM Mode";r.r=modes[mode];r.rc=mode?C_CY:C_DIM;break;}
        if(j<=4){
            static const char *const names[]={"Target","Max boost","Max cut","Release","Threshold","Ratio","Make-up","Release"};
            int bank=rx_bank(digital);
            r.l=names[(bank>=2)*4+j-1];r.r=rx_value(bank,j-1);
            r.rc=mode?C_CY:C_DIM;break;
        }
        static const char *const ceilings[]={"-1.2 dBFS","-3 dBFS","-6 dBFS","-9 dBFS"};
        if(i==6){ extern u8 lna_mode; static const char *const m[]={"AUTO","ON","OFF -30 dB"}; r.l="Input amp"; r.r=m[lna_mode%3]; r.rc=lna_mode==2?C_OR:C_FG; break; }
        if(i==7){ static const char *const g[]={"-6 dB","0 dB","+6 dB","+12 dB","+18 dB"}; r.l="AM gain"; r.r=g[am_gain%5]; r.rc=am_gain!=1?C_CY:C_FG; break; }
        r.l="Soft limit";r.r=ceilings[fm_agc[4]];
        r.rc=fm_level?C_GR:C_DIM;break;
    }
    case RADIO:
        if(page==RADIO && i>radio_base()){
            if(i==radio_base()+1){r.l="ARTS RX"; r.r=!arts_on?"OFF":arts.lost?"OUT":arts.heard?"IN":"RX"; r.rc=arts.lost?C_OR:arts_on?C_GR:C_DIM;}
            else if(i==radio_base()+2){r.l="ARTS Beep";r.r=arts_beep?"ON":"OFF";}
            else if(i==radio_base()+3){r.l="ARTS TX";r.r=arts_send?"AUTO":"OFF";r.rc=arts_send?C_OR:C_DIM;}
            else{r.l="ARTS Time";r.r=arts_fast?"25 s":"55 s";}
            break;
        }
        if(page==RADIO && i==radio_base()){ u32 me=MEM32(0x82023fc8u)&0xffffffu; r.l="My ID"; r.r=me?num("",me,""):"NONE"; r.rc=me?C_CY:C_OR; break; }
#ifdef OWN_TX
        if(!tx_home && i==6){ r.l="Amplifier"; r.r=amp_s[amp_i()]; r.rc=amp_i()==2?C_RD:amp_i()?C_OR:C_DIM; break; }
        if(!tx_home && i>6)i--;
#endif
        if(i==7 && digi){
            u32 k=free_tune?tx_contact:MEM16(rec+0x0c),id=k && k<=1024?MEM32(K_REC(k)+4):0; const char *n=id>>24==0x40?person(id&0xffffff):id>>24==0x80?group(0,id&0xffffff):0;
            r.l="Call to"; if(n && !both(r.l,n,144))n=num(id>>24==0x40?"ID ":"TG ",id&0xffffff,""); r.r=n?n:"SELECT"; r.rc=C_CY; break;
        }
        if(i>=6){
            int on=i==7?fm_nr:digi?dmr_level:fm_level;
            r.l=i==7?"FM denoiser":digi?"DMR Level":"FM Level";
            r.r=i==7?(on?"ON":"OFF"):modes[on];r.rc=on?C_GR:C_DIM;break;
        }
        r.l=radio_l[i];
        if(i==0)r.r=squelch==255?"AS SET":num("",squelch,""); if(digi && i==1){ r.l="Receive"; r.r=rx_name[dmr_rx]; r.rc=dmr_rx?C_DIM:C_GR; break; } if(digi && (i==3||i==4)){ if(dmr_rx==(i==3?RX_ALL:RX_OWN)?i==4:i==3)r.rc=C_FG; r.l=i==3?"Time slot":"Colour code"; r.r=num("",MEM8(rec+(i==3?0x11:0x10)),""); break; } if(i==1)r.r=MEM8(rec+0x19)==2?"25 kHz":"12.5 kHz"; if(i==2){ if(free_tune){ r.l="Mode"; r.r=digi?"DMR":vfo_am?"AM":"FM"; r.rc=C_CY; }else r.r=own_text(own_power(rec)); } if(free_tune && vfo_am && (i==3||i==4)){ r.r="--"; break; }
        if(i==3||i==4)r.r=tone_name(tone_at(rec+(i==3?0x1c:0x20)));
        if(i==5){ if(tx_state==TX_FAULT){ r.r="NOT SAFE"; r.rc=C_RD; }else{ r.r=power_text(); r.rc=power==1 || power==2?C_OR:C_CY; } } break;
    case SCREEN:
        if(i==SCREEN_N-1){ r.l="UART port"; r.r=uart_cps?"CPS":"HOST"; r.rc=uart_cps?C_OR:C_GR; break; }
        r.l=screen_l[i]; if(i==0)r.r=num("",bright,""); if(i==1)r.r=light?num("",light_s[light]," s"):"always on"; if(i==2){ r.r=!light?"-":dims?"DIM":"OFF"; if(!light)r.rc=C_DIM; } if(i==3)r.r=num("",hold_s[hold_i]," s"); if(i==4)r.r=time_text(); if(i==5){ r.r=beeps?(beep_soft?"LOW":"ON"):"OFF"; r.rc=beeps?C_GR:C_DIM; }
        break;
    case KEYS: r.l=keys_l[i]; r.r=i<6?fn_name[key_fn[i]]:i==6?num("",long_press*100," ms"):"OK"; r.rc=i<7?C_CY:C_OR; break;
    case PLAIN: if(i){
            static const char *const labels[]={"TX freq","Freq bind","Swap RX/TX","RX to TX","TX to RX","Shift"};
            u32 tx=proposed();
            r.l=labels[i-1];
            if(i==1)r.r=valid_tx()?mhz(tx,4):"INVALID";
            if(i==2)r.r=fixed_tx?"OFF":"ON";
            if(i==6)r.r=tx==vfo_hz?"Simplex":num(tx<vfo_hz?"-":"+",(tx<vfo_hz?vfo_hz-tx:tx-vfo_hz)/1000," kHz");
            r.rc=C_CY;break;
        }
        r.l=free_tune?"Save as channel":"Edit channel"; r.lc=free_tune?C_GR:C_FG; break;
    case QUICK: r.l=quick_l[i]; r.lc=i==0||i==4?C_GR:C_FG; if(i==0)r.r=scope<ZONE0?group_tag[scope]:"ZONE"; if(i==1)r.r=monitoring()?"ON":"OFF"; if(i==2)r.r=skipped(c)?"SKIPPED":"YES"; if(i==3)r.r=khz(steps[step_i]); if(i==6)r.r=num("",ncalls,""); break;
    }
    return r;
}
static void list(int p,u32 at_line){ go(p); sel=(u16)at_line; if(sel>5)first=(u16)(sel-5); }
static void retune(void){ if(free_tune)tune_free(); else show(); }
/* the value in the chosen line one step on or back; 0 = this line has none. d=0: only asks */
/* Two bits each for target, boost and cut. Bit 6 selects release. */
enum { DMR_DEFAULT=1+3*4+2*16 };
volatile u8 dmr_curve=DMR_DEFAULT;
static u8 editing,touched; static int moved;                   /* the value window: open, steps made since */
static u32 kept[11] __attribute__((section(".small_bss"))),kept_rec; static u16 kept_ch; static u8 kept_v;                 /* what EXIT brings back: the channel record (a tone may be none of ours), the value of the big scale. kept_ch: the channel from before the scan setup */
static int comp_panel(void){return page==FMAGC && (sel<5 || sel>=8);}
static void comp_snapshot(int restore){
    static u8 old[19];
    for(int i=0;i<19;i++){
        volatile u8 *p=i==18?&low_cut:i==17?&dmr_level:i==16?&fm_level:&dynamics[i/4][i%4];
        if(restore)*p=old[i];else old[i]=*p;
    }
}
static void rx_adjust(int delta){
    int bank=rx_bank(sel>=8),k=(sel&7)-1,top=rx_max(bank>=2,k);
    volatile u8 *p=&dynamics[bank][k];
    int v=*p+(bank<2 && k==2?-delta:delta);
    *p=v<0?0:v>top?top:v;
    dirty=1;
}
static int spin_dir,spin_run;
static u32 spin_at;
static void keep_choice(int back){                      /* with the record: what is heard, and what * has changed */
    static u8 *const all[]={&dmr_rx,&star_width,&star_slot,slot_1,slot_1+1,rx_set,rx_set+1,rx_before,rx_before+1,&lent}; static u8 kept_all[sizeof all/sizeof*all]; static u32 rec;
    for(u32 i=0;i<COUNT(all);i++)if(back)*all[i]=kept_all[i]; else kept_all[i]=*all[i];
    if(back)star_rec=rec; else rec=star_rec;
}
static void quick_fill(void);
static int change(u32 id,int d){
    u32 c=cur_ch(),rec=rec_now(),i; int stored=nchan && !free_tune,t=type_now(); dirty=1;
    if(id==RADIO*8+radio_base())return 0;              /* digits, not the knob */
    if(comp_panel()){
        if(sel&7){if(d)rx_adjust(d);}
        else if(d&1){
            u8 *mode=sel?&dmr_level:&fm_level;
            *mode=TURN(*mode,3u);
        }
        return 1;
    }
    if(id>=FMAGC*8 && id<FMAGC*8+8){
        i=id-FMAGC*8; if(i==6){ extern u8 lna_mode; if(d)lna_mode=TURN(lna_mode,3u); return 1; }
        if(i==7){ if(d)am_gain=TURN(am_gain,5u); return 1; }
        if(!i){if(d&1)fm_level=TURN(fm_level,3u);}
        else if(d)fm_agc[i-1]=TURN(fm_agc[i-1],(i==5?4u:3u));
        return 1;
    }
    if(page==REC){
        u32 r=id-REC*8u;
#ifdef OWN_TX
        if(!r){
            if(!d){auto_draft=rec_auto;auto_edit=1;}
            else if(auto_edit)auto_draft=TURN(auto_draft,4);
            return 1;
        }
#else
        if(!r){ if(d)rec_auto=TURN(rec_auto,3); return 1; }
#endif
        return 0;
    }
#ifdef OWN_TX
    if(!tx_home && id==RADIO*8+6){ if(d){ u32 a=TURN(amp_i(),3); tx_pin=a>0; tx_strong=a>1; } return 1; }
    if(!tx_home && id>RADIO*8+6 && id<RADIO*8+9)id--;          /* the lines under it keep their old numbers */
#endif
    switch(id){
    case RADIO*8+5:
        if(d)power=power_step(power,d);
        return 1;
    case Q_BIND: if(d){u32 tx=proposed();fixed_tx^=1;set_tx(tx);}return 1;
    case Q_TX: if(d){
        u32 f=proposed()+(u32)d*steps[step_i];
        if(in_band(f,VFO[2]))set_tx(f);
    }return 1;
    case SCANSET*8: if(d){ u32 n=ZONE0+nzones(),z=scope; for(i=0;i<n;i++){ z=(z+n+(u32)d)%n; if(pick(z))break; } find(kept_ch); note.until=0; want(free_tune); if(page==SCANSET)collect(); if(page==QUICK)quick_fill(); } return 1;
    case SCANSET*8+1: hang_i=TURN(hang_i,COUNT(hang_s)); return 1;
    case SCANSET*8+2: longest_i=TURN(longest_i,COUNT(longest_s)); return 1;
    case SCANSET*8+3: loud_i=TURN(loud_i,12); return 1;
    case RANGESET*8: if(d){ band_i=TURN(band_i,COUNT(bands)); if(band_i){ from_hz=bands[band_i].from; to_hz=bands[band_i].to; range_step=bands[band_i].step; range_am=bands[band_i].am; range_wide=bands[band_i].wide; } } return 1;
    case RANGESET*8+3: range_step=steps[TURN(step_index(),COUNT(steps))]; return 1;
    case RANGESET*8+4: range_am^=d&1; return 1;
    case RANGESET*8+5: range_wide^=d&1; return 1;
    case RANGESET*8+6: level_i=TURN(level_i,13); return 1;
    case RANGESET*8+7: stop_i^=d&1; return 1;
    case RADIO*8: i=TURN(squelch==255?0:squelch+1u,11); squelch=(u8)(i-1); if(d && squelch==255)retune(); return 1;      /* Night sets its own level again only when it tunes */
    case RADIO*8+1: if(t==3){ if(d){ rx_set[free_tune]=dmr_rx=TURN(dmr_rx,free_tune?2u:3u); slot_1[free_tune]=rx_before[free_tune]=0; if(star_rec==rec)MEM8(rec+0x11)=star_slot; retune(); } return 1; }
        if(!t)return 0; if(d){ MEM8(rec+0x19)=MEM8(rec+0x19)==2?1:2; if(star_rec==rec)star_width=MEM8(rec+0x19); retune(); } return 1;      /* chosen here it is meant to last */
    case RADIO*8+2: if(free_tune){ if(d){ int m=t==3?2:vfo_am?1:0; m=(m+3+(d>0?1:-1))%3; if(m==2 && !in_band(vfo_hz,3))m=d>0?0:1; vfo_am=(u8)(m==1); VFO[2]=(u8)(m==2?3:1); lent=0; retune(); quick_fill(); } return 1; } if(!stored)return 0; if(d){ own_set(rec,own_step(own_power(rec),d)); if(tx_allowed(c))retune(); } return 1;
    case RADIO*8+3: case RADIO*8+4:
        if(t==3){                                      /* DMR: slot 1 or 2, colour code 0..15 */
            if(d){                                     /* who chooses a slot wants to hear that one, on this channel */
                if(id==RADIO*8+3){ star_keep(); MEM8(rec+0x11)=MEM8(rec+0x11)==1?2:1; if(star_rec==rec)star_slot=MEM8(rec+0x11); slot_1[free_tune]=rx_before[free_tune]=0; if(dmr_rx==RX_ALL)dmr_rx=RX_SLOT; }else MEM8(rec+0x10)=TURN(MEM8(rec+0x10)&15,16);
                if(dmr_rx!=RX_ALL)retune();
            }
            return 1;
        }
        if(t!=1 || (free_tune?vfo_am:!stored))return 0;
        if(d){ if(free_tune)lent=0; u32 o=rec+(id==RADIO*8+3?0x1c:0x20),v=tone_step(tone_at(o),d); MEM16(o)=(u16)(v&0x3fff); MEM8(o+2)=(u8)(v>>14); retune(); } return 1;
    case RADIO*8+6: if(d&1){if(t==3)dmr_level=TURN(dmr_level,3u);else fm_level=TURN(fm_level,3u);} return 1;
    case RADIO*8+7:
        if(t==3){
            if(!free_tune)return 0;
            if(d){ do tx_contact=(u16)contact_step(tx_contact,d); while(tx_contact && MEM8(K_REC(tx_contact)+7)!=0x80 && MEM8(K_REC(tx_contact)+7)!=0x40); retune(); }
            return 1;
        }
        if(d&1)fm_nr^=1;return 1;
    case SCREEN*8: if(d){ bright=(u8)(TURN(bright-1u,6)+1); set_bright(); } return 1;
    case SCREEN*8+2: if(d&1)dims^=1; return 1;
    case SCREEN*8+3: hold_i=TURN(hold_i,COUNT(hold_s)); return 1;
    case TXAUDIO*8: mic_step=(u8)(8+TURN(mic_step-8u,8)); return 1;
    case TXAUDIO*8+1: if(d>0?mic_step2<15:d<0 && mic_step2>1)mic_step2=(u8)(mic_step2+d); return 1;
    case TXAUDIO*8+6: if(d>0?spk_amp<15:d<0 && spk_amp>0){ spk_amp=(u8)(spk_amp+d); sound_gain(); } return 1;
    case TXAUDIO*8+7: if(d>0?spk_level<31:d<0 && spk_level>0){ spk_level=(u8)(spk_level+d); sound_gain(); } return 1;
    case TXAUDIO*8+2: tx_comp=TURN(tx_comp,4); return 1;
    case TXAUDIO*8+3: case TXAUDIO*8+4: case TXAUDIO*8+5: { u8 *q=&tx_eq[(id&7)-3]; if(d && (d>0?*q<6:*q>0))*q=(u8)(*q+d); return 1; }      /* a scale with two ends, it does not go round */
    case TXAUDIO*8+8: if(d&1)alias_tx^=1; return 1;
    case SCREEN*8+5: if(d){ int v=(beeps+beep_soft+(d>0?1:2))%3; beeps=v!=0; beep_soft=v==2; sound_beep(); } return 1;
    case SCREEN*8+6: if(d&1)uart_set(!uart_cps); return 1;
    case SCREEN*8+1: light=TURN(light,COUNT(light_s)); return 1;
    case Q_MONITOR: if(d)monitor(!monitoring()); return 1;
    case Q_SKIP: if(!stored)return 0; if(d)blocked[c>>3]^=(u8)(1<<(c&7)); return 1;
    case Q_STEP: step_i=TURN(step_i,COUNT(steps)); return 1;
    }
    if(id-EDIT*8<=E_DELETE)return edit_change(id-EDIT*8,d);
    if(id>=KEYS*8 && id<KEYS*8+6){ key_fn[id-KEYS*8]=TURN(key_fn[id-KEYS*8],F_COUNT); return 1; }
    return 0;
}
/* only what makes sense for what is received now */
static void quick_fill(void){
    u8 *q=quick; int t=type_now();
    if(free_tune){
        *q++=RADIO*8+2; *q++=RADIO*8+1; *q++=Q_STEP;
        if(t==3){ *q++=RADIO*8+3; *q++=Q_CALLS; }else{ *q++=RADIO*8; *q++=Q_MONITOR; }
        *q++=Q_TX; *q++=Q_BIND; *q++=Q_SHIFT; *q++=Q_SWAP; *q++=Q_SIMPLEX; *q++=Q_RX;
        *q++=Q_EDIT; *q++=Q_SPECTRUM; *q++=Q_RANGE; *q++=Q_SCAN; *q++=SCANSET*8;
    }else{
        *q++=Q_SCAN; *q++=SCANSET*8;
        if(t==3){ *q++=RADIO*8+1; *q++=RADIO*8+3; *q++=Q_CALLS; *q++=Q_COPY; }
        if(t==1){ *q++=RADIO*8; *q++=Q_MONITOR; }
        if(t)*q++=Q_SKIP;
        if(t==1){ *q++=RADIO*8+1; *q++=RADIO*8+3; *q++=Q_COPY; }
        if(t){ *q++=RADIO*8+2; *q++=Q_EDIT; }
        *q++=Q_SPECTRUM;
    }
    nquick=(u8)(q-quick);
}
static inline __attribute__((always_inline)) void quick_open(void){ kept_ch=(u16)cur_ch(); quick_fill(); go(QUICK); }
static void scale(int what){ back=page; page=VALUE; value_for=(u8)what; kept_v=what?bright:squelch; dirty=1; }
/* both slots, the busy one, the other one, both again; then the channel has its own slot back. With own calls only just the slot of the channel */
static void slot_step(void){
    rx_before[free_tune]=0;
    u32 a=rec_now()+0x11; u8 *one=&slot_1[free_tune]; star_keep();
    if(dmr_rx==RX_OWN)MEM8(a)=MEM8(a)==2?1:2;
    else if(dmr_rx==RX_ALL){ MEM8(a)=*one=dmr.slot?dmr.slot:slots_voice(&dmr,2) && !slots_voice(&dmr,1)?2:1; dmr_rx=RX_SLOT; }
    else if(!*one || MEM8(a)==*one){ *one=MEM8(a)==2?2:1; MEM8(a)=(u8)(3-*one); }
    else{ *one=0; if(!free_tune)MEM8(a)=star_slot; dmr_rx=RX_ALL; }
    dirty=1; retune();
}
/* as on the owner's other radio: * alone is the width in FM and the slot in DMR; with TOP or SIDE 2 held it changes between the two. A stored channel stays as it is, the other one opens in free tuning */
static inline __attribute__((always_inline)) void next_width(void){ u32 a=rec_now()+0x19; if(type_now()!=1)return; star_keep(); MEM8(a)=MEM8(a)==2?1:2; retune(); say_note(MEM8(rec_now()+0x19)==2?"FM 25 kHz":"FM 12.5 kHz",0,0,1000); }
static void next_slot(void){
    slot_step(); say_note(dmr_rx==RX_ALL?"BOTH SLOTS":MEM8(rec_now()+0x11)==2?"TIME SLOT 2":"TIME SLOT 1",dmr_rx==RX_ALL?"both slots, any CC":dmr_rx==RX_OWN?"group + all-call":"one slot, all calls",0,1200);
}
static void other_mode(void){
    int t=type_now(); if(t!=1 && t!=3)return;
    if(free_tune && lent)show();                       /* the second press leads back to the channel */
    else{
        if(!free_tune){
            if(!may_be(MEM32(rec_now()+4),4-t))return;
            u8 used=vfo_used; u32 was[11]; for(int i=0;i<11;i++)was[i]=vfo_rec[i]; if(!vfo_from(cur_ch()))return; for(int i=0;i<11;i++)vfo_was[i]=was[i]; vfo_was_used=used; lent=1;
            VFO[2]=(u8)(4-t); vfo_am=0; tune_free();
        }else{
            if(vfo_am){ vfo_am=0; VFO[2]=1; }
            else if(t==1 && is_airband(vfo_hz)){ vfo_am=1; }
            else{ if(!may_be(vfo_hz,4-t))return; VFO[2]=(u8)(4-t); }
            tune_free();
        }
    }
    if(type_now()==3)say_note("DMR",dmr_rx==RX_ALL?"both slots, any CC":dmr_rx==RX_SLOT?"one slot, all calls":"group + all-call",0,1200);
    else say_note(free_tune && vfo_am?"AM":"FM",MEM8(rec_now()+0x19)==2?"25 kHz":"12.5 kHz",0,1200);
}
static u32 replay_at;
static u8 replay_guard;
static int block_knob(void){
    if(replay_left)return 1;
    if(replay_guard && now-replay_at>=600)replay_guard=0;
    return replay_guard;
}
static void play_recent(void){
    int n=replay_toggle();
    if(n>0 || n==-1){replay_guard=1;replay_at=now;}
    if(n>0){if(!note.alarm)note.until=0;}
    else say_note("INSTANT REPLAY",n==-2?"BUSY":n<0?"STOPPED":"NO AUDIO",0,900);
    dirty=1;
}
static void do_fn(u32 f){
    switch(f){
    case F_QUICK: quick_open(); break;
    case F_SCAN: case F_RANGE: scan_go(f==F_RANGE); break;
    case F_FOUND: go(FOUND); break;
    case F_MONITOR:
        if(type_now()==3){                             /* everything, and with the next press what was chosen before */
            u8 *b=&rx_before[free_tune]; if(dmr_rx!=RX_ALL){ *b=dmr_rx; dmr_rx=RX_ALL; retune(); }else if(*b){ dmr_rx=*b; *b=0; retune(); }
            say_note(rx_name[dmr_rx],dmr_rx==RX_ALL?"both slots, any CC":dmr_rx==RX_SLOT?"one slot, all calls":"group + all-call",0,1500);
        }
        else monitor(!monitoring());
        break;
    case F_SQUELCH: scale(0); break;
    case F_ZONES: kept_ch=(u16)cur_ch(); list(ZONES,scope); break;
    case F_LIST: list(LIST,at); break;
    case F_VFO: if(free_tune)show(); else vfo(); break;
    case F_SLOT:
        if(type_now()!=3)say_note("NOT A DMR CHANNEL",0,0,1200); else next_slot();
        break;
    case F_POWER: if(!free_tune && change(RADIO*8+2,1))say_note("POWER",own_text(own_power(rec_now())),0,1200); break;
    case F_WEAK: {                                     /* for a weak station (the owner, 25.12.2026): squelch open, the input amplifier on whatever comes in; the same key takes both back */
        extern u8 lna_mode; static u8 max_rx,was; max_rx^=1; if(max_rx){ was=lna_mode; lna_mode=1; } else lna_mode=was;
        if(type_now()!=3)monitor(max_rx); say_note("MAX RX",!max_rx?"off":type_now()==3?"input amplifier on":"squelch open, amplifier on",0,1500); dirty=1; break; }
    case F_REVERSE: {
        u32 h=tx_hz(); if(rev){ retune(); say_note("REVERSE OFF",0,0,1000); break; }
        if(h==MEM32(rec_now()+4) || !in_band(h,1)){ say_note("NO REVERSE",in_band(h,1)?"sends where it hears":"input out of range",0,1500); break; }
        want(free_tune); rev=1; say_note("REVERSE",full(h),0,1500); break; }
    case F_FIRST: if(free_tune || !nchan)NOTE155("PRIORITY","choose a channel first",0,1500); else{ int off=prio_ch==cur_ch(); prio_ch=off?0xffff:(u16)cur_ch(); say_note(off?"NO PRIORITY":"PRIORITY",off?"scan in order":chname(prio_ch),0,1800); } break;
    case F_REPLAY: play_recent();break;
    case F_SHIFT:
        if(due || monitoring() || !shift_command(1))NOTE155("AUDIO BUSY","Try again later",0,1200);
        break;
    case F_HUNT: hunt_lna=lna_mode; hunt_audio=0; back=page; page=VALUE; value_for=2; hunt_db=hunt_top=NO_LEVEL; hunt_at=now; dirty=1; break;
    case F_DARK: dark=1; dim=0; n_dark(); break;
    case F_CALLS: go(CALLS); break;
    case F_SPECTRUM: sp_start(); break;
    case F_EDIT: edit_here(); break;
    case F_LOCK: locked=1; NOTE155("KEYS LOCKED","hold # to unlock",0,1200); break;
    }
}
/* PTT on the main page. Our own sound of reception has to end before Night may transmit, so the first press makes ready, and every one after it transmits.
   As the owner has laid down there are only two prohibitions: the global power TX OFF and TX OFF in the channel; no rule of bands any more.
   Most of the stored channels are satellites with a transmit frequency of their own. The choice is gone after a restart */
#ifndef OWN_TX
static void ptt_ready(void){
    static u8 down; int d=ptt_down(),let=down && !d; down=(u8)d;
    if(!let || bench || page!=HOME || dark || locked || sp || due || untuned || mon || lent || scan.state!=SCAN_OFF || (!free_tune && !nchan))return;
    if(mic_try)return;
    if(!app_may_send()){ app_refused(); return; }
    NOTE155("NO TX YET","this build only receives",0,1500);
    dirty=1;
}
#endif
static void state_defaults(void);
enum { TX_WINDOW=5, DELETE_WINDOW };
static u32 delete_started;
static void clip_key(u32 k,int step){
    dirty=1;
    if(editing==DELETE_WINDOW){
        editing=0;
        if(k!=K_MENU || now-delete_started>=4000u)return;
        if(clip_current()){
            rec_slot_delete(clip_slot);
            if(rec_slot_head(clip_slot))NOTE155("DELETE","BUSY",0,900);
        }else NOTE155("CHANGED","SELECT AGAIN",0,1200);
        list(CLIPS,clip_slot+1);return;
    }
    if(step){
        do tx_choice=(tx_choice+(step>0?1:REC_SLOTS))%(REC_SLOTS+1);
        while(tx_choice!=REC_SLOTS && !clip_tx_candidate(tx_choice));
        tx_revision=rec_revision(tx_choice);
    }
    if(k==K_MENU || k==K_EXIT){
        editing=0;
        if(k==K_MENU && (tx_revision!=rec_revision(tx_choice) || !rec_tx_select(tx_choice)))
            NOTE155("TX REPLAY","CHECK SLOT / BUSY",0,1200);
    }
}
/* Stage durations until MENU. A real depth change discards captured audio. */
enum { DEPTH_WINDOW=2, PERIOD_WINDOW=3, MODE_WINDOW=4 };
static u8 draft_seconds;
static void duration_key(int k,int step){
    if(page==KEYS){
        int v=draft_seconds+step;
        draft_seconds=v<3?3:v>15?15:v;
        if(k==K_MENU)long_press=draft_seconds;
        if(k==K_MENU || k==K_EXIT)editing=0;
        dirty=1;return;
    }
    if(editing==MODE_WINDOW){
        if(step)draft_seconds^=1;
        if(k==K_MENU && !replay_mode(draft_seconds))NOTE155("REPLAY","BUSY",0,900);
        if(k==K_MENU || k==K_EXIT)editing=0;
        dirty=1;return;
    }
    int depth=editing==DEPTH_WINDOW;
    dirty=1;
    if(step){
        if(!depth)draft_seconds=80-draft_seconds;
        else if(step>0)draft_seconds=draft_seconds==60?15:draft_seconds*2;
        else draft_seconds=draft_seconds==15?60:draft_seconds/2;
    }
    if(k==K_MENU){
        if(depth){
            int old=replay_depth();
            if(old!=draft_seconds && !replay_config((old==60?15:old*2)==draft_seconds?1:-1))
                say_note("REPLAY",replay_held()?"RELEASE HOLD":"BUSY",0,900);
        }else if(draft_seconds!=(arts_fast?25:55))arts_toggle(4);
    }
    if(k==K_EXIT || k==K_MENU)editing=0;
}
static void list_ok(void){
    dirty=1;
    if(page==MEMBERS){ tick(sel); return; }
    if(page==EDIT && edit_ok(sel))return;
    if(page==CLIPS){
        if(!sel){ int starting=!rec_manual; rec_manual_toggle(free_tune?vfo_hz:rec_hz(cur_ch()),type_now()==3?REC_DMR:(free_tune && vfo_am)?REC_AM:REC_FM,now); if(starting && !rec_manual){full_seen=rec_full;say_note(rec_full?"STORAGE FULL":"MIC BUSY","NO RECORDING",0,1200);}dirty=1;return; }
        clip_slot=sel-1;
        clip_revision=clip_shown[clip_slot];
        if(rec_manual || !clip_current())return; /* list_ok requests redraw */
        list(CLIP,0);return;
    }
    if(page==CLIP){
        if(!clip_current()){list(CLIPS,clip_slot+1);NOTE155("CHANGED","SELECT AGAIN",0,1200);return;}
        if(!sel){
            if(rec_play_spk && rec_play_slot==clip_slot)rec_play_stop();
            else if(!rec_play_start(clip_slot))NOTE155("PLAY","BUSY",0,900);
        }else if(sel==1)name_open(NAME_CLIP,clip_name(clip_slot,0));
        else if(sel==2){delete_started=now;editing=DELETE_WINDOW;}
        else if(sel==3){
            if(rec_toggle_protection(clip_slot,clip_revision)){
                clip_revision=rec_revision(clip_slot);
                dirty=1;
            }else NOTE155("CLIP","BUSY",0,900);
        }
        return;
    }
    if(page==REC){
        if(sel==1){list(CLIPS,0);return;}
        if(sel==2){
            editing=TX_WINDOW;
            tx_choice=rec_tx_arm && !rec_parrot_tx?rec_tx_slot:REC_SLOTS;
            tx_revision=rec_revision(tx_choice);return;
        }
        if(sel==7){rec_level=!rec_level;dirty=1;return;}
        if(sel==3){play_recent();return;}
        if(sel==6){editing=MODE_WINDOW;draft_seconds=replay_time().chain;return;}
        if(sel==4){editing=DEPTH_WINDOW;draft_seconds=replay_depth();return;}
        if(sel==5){if(!replay_config(0))say_note("REPLAY",replay_held()?"RELEASE HOLD":!replay_blocks?"NO AUDIO":"BUSY",0,900);dirty=1;return;}
    }
    { u32 id=page==ZONES||page==LIST||page==FOUND||page==CALLS?page*8u:item(sel);
    if(page==RADIO && sel>radio_base() && arts_available()){
        if(sel==radio_base()+4){editing=PERIOD_WINDOW;draft_seconds=arts_fast?25:55;}
        /* Dismiss a covering notice before enabling beacons. OFF stays immediate. */
        else if(sel==radio_base()+3 && !arts_send && note.until){note.until=0;dirty=1;}
        else arts_toggle(sel-radio_base());
        return;
    }
    if(page==RADIO && id==RADIO*8+radio_base()){ own_draft=0; own_bad=0; own_dial=1; return; }
#ifdef OWN_TX
    if(!tx_home && page==RADIO && id>RADIO*8+6 && id<RADIO*8+9)id--;
#endif
    switch(id){
    case ZONES*8: if(pick(sel)){ home(); show(); } return;
    case LIST*8: at=sel; home(); show(); return;
    case FOUND*8: if(nfound){ if(sel==nfound){ found_scan_go(); return; } const Found *f=&found[sel]; home(); if(f->ch<SPARE)open_ch(f->ch);else listen(f->hz,f->wide,f->weak,f->am); } return;
    case CALLS*8: direct_card=0; if(log_count())page=CALL; return;
    case Q_CALLS: go(CALLS); return;
    case SCANSET*8: list(ZONES,scope); return;
    case SCANSET*8+4: for(int i=0;i<128;i++)blocked[i]=0; nown=0; collect(); return;
    case SCANSET*8+5: scan_go(0); return;
    case SCANSET*8+6: if(scope==ALL || scope==MINE)scan_go(2); return;
    case RANGESET*8+1: case RANGESET*8+2: entry(sel); return;
    case RANGESET*8+8: scan_go(1); return;
    case RADIO*8: scale(0); return;
    case SCREEN*8: scale(1); return;
    case TXAUDIO*8+9: name_open(NAME_TA,ta_text); return;
    case KEYS*8+6: editing=DEPTH_WINDOW;draft_seconds=long_press;return;
    case KEYS*8+7: { static u32 asked; if(!asked || (int32_t)(millis()-asked)>4000){ asked=millis()|1; NOTE155("ALL DEFAULTS?","OK again - channels stay",0,4000); return; } asked=0; state_defaults(); retune(); NOTE155("DEFAULTS SET","channels unchanged",0,1600); return; }
    case SCREEN*8+4: NOTE155("TIME","type 4 digits",0,3000); return;
    case Q_SCAN: scan_go(0); return;
    case Q_RANGE: scan_go(1); return;
    case Q_SPECTRUM: home(); sp_start(); return;
    case RADIO*8+7: if(type_now()==3 && !free_tune){ edit_here(); return; } break;      /* a channel keeps its contact in the channel itself */
    case Q_TX: entry(5); return;
    case Q_BIND: change(Q_BIND,1);return;
    case Q_SHIFT:{
        u32 f=proposed()==vfo_hz?vfo_hz-7600000:proposed()==vfo_hz-7600000?vfo_hz+7600000:vfo_hz;
        if(in_band(f,VFO[2])){fixed_tx=0;set_tx(f);}
        else say_note("OUT OF RANGE",0,0,1100);
        return;
    }
    case Q_SIMPLEX: fixed_tx=0;set_tx(vfo_hz);return;
    case Q_SWAP: case Q_RX:{
        if(!valid_tx()){say_note("OUT OF RANGE",0,0,1100);return;}
        u32 old=vfo_hz;
        vfo_hz=proposed();lent=0;
        set_tx(item(sel)==Q_SWAP?old:vfo_hz);
        tune_free();return;
    }
    case Q_EDIT: if(free_tune && planned && !valid_tx()){say_note("INVALID TX",0,0,1200);return;}edit_here(); return;
    case Q_MONITOR: case Q_SKIP: change(item(sel),1); if(item(sel)==Q_MONITOR)home(); return;
    case Q_COPY: lent=vfo_used=0; vfo(); fixed_tx=0;
        {u32 tx=MEM32(CH_REC(cur_ch())+8);set_tx(in_band(tx,VFO[2])?tx:vfo_hz);}home();return;
    }
    }
    if(comp_panel()){spin_dir=meter_curve=0;comp_snapshot(0);}
    editing=(u8)change(item(sel),0); moved=touched=0; keep_choice(0); kept_rec=rec_now(); for(u32 i=0;i<11;i++)kept[i]=MEM32(kept_rec+4*i);
}
/* a message: to the group of the channel, or to one who has written to us; the knob chooses. What was typed stays until it is sent */
static int wr_contacts(int d,int draw){
    u32 to[10],one=0,n=0,c=dmr_contact(),p=c?0:dmr_person(); int at=0; if(c || p){ to[n]=c?c:p; one=p!=0; n++; }
    for(u32 i=0;i<8 && i<sms_count;i++){ u32 f=sms_box[(sms_count-1-i)&7].from,k=c?1:0; while(k<n && to[k]!=f)k++; if(k==n && f){ to[n]=f; one|=1u<<n; n++; } }
    if(!n)return 0;
    while(at<(int)n && !(to[at]==wr_to && (one>>at&1)==wr_one))at++;
    if(draw){if(at<(int)n)page_scroll(at,1,n,98);return 0;}
    if(at==(int)n)at=0; else at=(at+d+(int)n)%(int)n;
    wr_to=to[at]; wr_one=(u8)(one>>at&1); return 1;
}
static int wr_choose(int d){return wr_contacts(d,0);}
static void write_open(void){
    if(!dmr_works()){ NOTE155("NO DMR CHANNEL","messages go over DMR",0,2000); return; }
    if(!wr_t.len){                                                    /* a new one: an answer to the message on the screen, else to the group of the channel */
        wr_to=0; if(sms_count){ const SmsText *o=&sms_box[(sms_count-1-sms_at)&7]; wr_one=!o->group; wr_to=o->group?o->to:o->from; }
    }
    wr_dial=0; if(!wr_to && !wr_choose(0))wr_dial=1;                 /* nobody known: ask for the number first */
    if(!wr_t.len)write_start(&wr_t); page=WRITE; dirty=1;
}
static void write_send(void){
    static uint16_t out[WRITE_MAX]; int n=write_plain(&wr_t,out); if(!n){ say_note("NOTHING WRITTEN",0,0,1500); return; }
    int r=dmr_write(out,n,wr_to,wr_one);
    if(r==1){ wr_sent=1; say_note("SENDING",0,0,8000); }
    else if(r!=0)say_note(r==-1?"NOT YET":r==-2?"NO OWN NUMBER":"NOT SENT",r==-1?"this build only receives":r==-2?"RADIO / My ID":0,0,2500);
}
/* 1 .. ED_IDMAX. The live word is the one Night copied from the codeplug. Flash is left alone, so power-off brings that number back */
static void own_store(u32 v){ MEM32(0x82023fc8u)=v&0xffffffu; }
static void own_key(u32 k,int d,int n){
    dirty=1;
    if(n>=0){ u32 v=own_draft*10u+(u32)n; if(own_draft>ED_IDMAX/10 || v>ED_IDMAX)own_bad=1; else{ own_draft=v; own_bad=0; } return; }
    if(k==K_MENU || k==K_STAR){
        if(own_draft){ own_store(own_draft); say_note("DMR ID",num("",own_draft,""),0,1500); }
        else NOTE155("DMR ID","unchanged",0,1200);
        own_dial=own_bad=0; own_draft=0; return;
    }
    if(k==K_EXIT || d<0){ if(own_draft){ own_draft/=10; own_bad=0; }else own_dial=0; }
}
static void write_key(u32 k,int d,int n){
    dirty=1;
    if(wr_dial){                                                      /* the number: digits, # group or person, EXIT takes one away, MENU or * takes it */
        if(n>=0){ u32 v=wr_to*10+(u32)n; if(v<=ED_IDMAX)wr_to=v; }
        else if(k==K_HASH)wr_one^=1;
        else if(k==K_EXIT){ if(wr_to)wr_to/=10; else{ wr_dial=0; if(!wr_choose(0))page=PLAIN; } }
        else if((k==K_MENU || k==K_STAR) && wr_to)wr_dial=0;
        else if(d && wr_choose(d>0?1:-1))wr_dial=0;
        return;
    }
    if(k==K_STAR){ wr_t.key=0; wr_to=0; wr_dial=1; return; }
    if(n>=0)write_digit(&wr_t,(u32)n,now); else if(k==K_HASH)write_set(&wr_t); else if(k==K_EXIT){ if(!write_back(&wr_t))page=PLAIN; } else if(k==K_MENU)write_send(); else if(d)wr_choose(d>0?1:-1);
}
static void list_key(u32 k,int d){
    if(page==CLIPS || page==CLIP){
        if(k==K_EXIT){if(page==CLIP)list(CLIPS,clip_slot+1);else if(rec_manual)rec_manual_stop(now);else list(REC,1);return;}
        if(k==K_STAR || k==K_HASH)return;
    }
    if(page==EDIT && edit_key(k))return;
    if(page==MEMBERS && k==K_EXIT){ list(EDIT,E_ZONES); return; }
    u32 n=list_total();
    if(d && n){ sel=(u16)(d>0?(sel+1u<n?sel+1u:0):(sel?sel-1u:n-1)); see(); dirty=1; }
    if(k==K_MENU)list_ok();
    if(k==K_EXIT){ page=page==QUICK || by_key?HOME:MENU; dirty=1; }
    if(k==K_STAR || k==K_HASH){
        if(page==MEMBERS)tick(sel);
        else if(page==LIST){ if(k==K_HASH && n)edit_open(chan[sel]); }

        else if(page==REC && sel==7)list_ok();
        else if(page==REC && !sel){list_ok();change(item(sel),k==K_HASH?1:-1);touched=1;}
        else if(page==REC && sel==2){list_ok();clip_key(k,k==K_HASH?1:-1);}
        else if((page==KEYS && sel==6) || (page==REC && (sel==4 || sel==6)) || (page==RADIO && arts_available() && sel==radio_base()+4)){
            list_ok();duration_key(k,k==K_HASH?1:-1);
        }
        else if(page==RADIO && sel>radio_base())return; /* MENU only, no aliased row IDs */
        else if(page!=ZONES && page!=FOUND && page!=REC && n)change(item(sel),k==K_HASH?1:-1);
    }
    if(page==FOUND && k==K_STAR && nfound && sel<nfound){ const Found *f=&found[sel]; if(f->ch<SPARE)edit_open(f->ch); else edit_new(f->hz,ED_FM,f->wide,1,1,fm_repeater(f->hz),0); }
    if(page==ZONES && k==K_STAR && pick(sel)){ show(); scan_go(0); }
    if(page==ZONES && k==K_HASH)mark(sel);
    if(page==FOUND && k==K_HASH && nfound && sel<nfound){ drop(sel); if(sel && sel>=nfound)sel--; if(sel<first)first=sel; dirty=1; }
}
#include "satapp.h"
#define TILES 18
static u8 lab_parent;
static void lab_open(int start);
static void open(int i){ fm_log=direct_card=0;
    static const u8 to[TILES]={ZONES,SCANSET,RANGESET,ENTRY,FOUND,LIST,RADIO,SCREEN,KEYS,INFO,PLAIN,CALLS,SPECTRUM,FMAGC,TXAUDIO,REC};
    if(i>=TILES)return;
    sel_menu=(u8)i;
    if(i==17){lab_open(0);return;}
    if(i==16){sat_enter();return;}
    kept_ch=(u16)cur_ch(); if(to[i]==ENTRY){ entry(0); return; }
    if(to[i]==SPECTRUM){ sp_start(); return; }
    list(to[i],to[i]==ZONES?scope:to[i]==LIST?at:0); if(page==SCANSET)collect();
}
/* TOP or SIDE 2 held and another key: UP and DOWN go through the zones, a digit is the number of a zone, 0 is ALL, * changes between FM and DMR. A running scan goes on in the new zone */
/* FM bench only. Shift+# reports the preceding interval, then switches
   periodic HOME refresh. No receiver writes, no serial traffic. */
enum { FM_AUTO,FM_STILL,FM_LIVE };
static u8 fm_still=FM_LIVE,fm_prev;
static u16 fm_drops;
extern u32 radio_stat[6];
static u32 fm_base;
static inline __attribute__((always_inline)) void fm_compare(void){
    u32 bw=MEM8(MB+0x15), hops=radio_stat[4]-fm_base;
    char *s=room(),*p=add(s,bw==1?"12.5":bw==2?"25":"?");
    p=dec(add(p," C"),fm_drops,0);
    dec(add(p," T"),hops>9999?9999:hops,0);
    fm_base=radio_stat[4]; fm_drops=0; fm_still=(u8)((fm_still+1)%3);
    say_note(fm_still==FM_STILL?"LCD PAUSED":fm_still==FM_LIVE?"LCD LIVE":"LCD AUTO",s,0,2500);
}
static u8 show_dec;  /* DMR only, opt in each session with Shift+# */
static void recall(int card){
    go(CALLS);
    fm_log=type_now()==1;
    note.until=0;
    if(card){
        if(log_count()){page=CALL;direct_card=1;}
        else{home();say_note("NO CALLS",0,0,1100);}
    }
}
static void shifted(u32 k,int d,int n){
    int s=page==SCAN; u32 z=scope,all=ZONE0+nzones(); note.until=0;
    if(page==HOME && k==K_MENU){recall(0);return;}
    if(page==HOME && k==K_HASH && !due){
        if(type_now()==1)fm_compare();
        else if(type_now()==3){show_dec^=1; say_note(show_dec?"DEC ON":"DEC OFF",0,0,700);}
        return;
    }
    if(page==HOME && k==K_STAR)other_mode();
    if((page!=HOME && !s) || (!d && n<0) || (n>0 && ZONE0+(u32)n-1>=all))return;
    if(s)scan_leave(0);
    int ok=0; if(d)for(u32 k=0;k<all && !ok;k++)ok=pick(z=(z+all+(u32)d)%all); else ok=pick(n?ZONE0+(u32)n-1:ALL);
    if(ok){ show(); char *q=room(); add(dec(add(scope<ZONE0?q:add(dec(add(q,"zone "),scope-ZONE0+1u,0),", "),""),nchan,0)," channels"); say_note(scope_name(scope),q,0,1200); }
    if(s)scan_go(0);
}
static int digit(u32 code){ static const u8 d[]={35,26,10,18,27,11,19,29,13,21}; for(int i=0;i<10;i++)if(d[i]==code)return i; return -1; }
/* Ignore an extra EXIT in a burst backing out of nested menus. */
static inline __attribute__((always_inline)) int exit_guard(u32 k,u32 screen,u32 ms){
    static u32 stamp;
    static u8 backing;
    if(k!=K_EXIT){backing=0;return 0;}
    int ignore=screen==HOME && backing && ms-stamp<600u;
    stamp=ms;backing=screen!=HOME || ignore;
    return ignore;
}
#include "survey.h"
static void lab_open(int start){
    unsigned bank=!free_tune && scope>=ZONE0?RL_ZONE+scope-ZONE0:rl.bank;
    if(!survey_load(bank))survey_load(0);
    lab_parent=page;
    page=RADIO_LAB;rl.tab=rl.row=rl.pending=lab_choice=0;
    if(start){rl.tab=RL_MAP;survey_key(K_MENU,-1,0);}
}
#include "guide.h"
void app_key(u32 k,int how){
    /* TOP chords cancel the pending hold in keys(). Never send the event
       that closed HELP to an underlying editor or confirmation dialog. */
    if(guide_exit && k==K_EXIT && how!=KEY_DOWN)return;
    if(how==KEY_DOWN)guide_exit=0;
    if(guide_text){
        if((k==K_EXIT && how==KEY_DOWN) || (k==K_TOP && how==KEY_HELD)){
            guide_exit=k==K_EXIT;guide_text=0;key_shift=0;
            guide_step(0);exit_guard(K_EXIT,MENU,now);
        }else if(how==KEY_DOWN && (k==K_UP || k==K_DOWN))guide_step(k==K_DOWN?1:-1);
        return;
    }
    if(k==K_TOP && how==KEY_HELD){
        key_shift=0;
        if(!bench && !ptt_down() && !radio_transmitting())guide_open();
        return;
    }
    if(k==K_TOP && how==KEY_LONG)return;
    if(k==K_TOP && how==KEY_DOWN && editing==DELETE_WINDOW){wake();return;}
    if(how==KEY_SHIFTED && k==K_P1 && (key_shift&1)){
        if(!dark && !locked && !editing && !replay_left && page==HOME && !sending() && !bench)do_fn(key_fn[1]);
        return;
    }
    if(page==SAT_RX){
        if(how!=KEY_DOWN || sat_ui.mode==SU_LEAVE)return;
        int off=dark;wake();
        if(off && k!=K_EXIT)return;
        int n=digit(k);
        if(n<0)n=k==K_DOWN?SU_NEXT:k==K_UP?SU_PREV:k==K_MENU?SU_OK:
                 k==K_STAR?SU_STAR:k==K_HASH?SU_HASH:k==K_EXIT?SU_EXIT:-1;
        if(n>=0 && (!sat_return || n==SU_EXIT)){su_key(&sat_ui,n,millis());dirty=1;}
        return;
    }
    if(how==KEY_DOWN && exit_guard(k,page,now))return;
    /* An alarm can hide a prompt or a direct RADIO toggle such as ARTS TX. */
    if(k==K_MENU && note.until && note.alarm && (editing || e_ask || page==RADIO)){
        if(editing==DELETE_WINDOW || editing==TX_WINDOW || auto_edit){
            editing=auto_edit=0;dirty=1;
        }
        return;
    }
    /* Only a standalone MENU may confirm recording or transmit choices. */
    if(how==KEY_SHIFTED && k==K_MENU && (editing==DELETE_WINDOW || editing==TX_WINDOW || auto_edit)){
        editing=auto_edit=0;dirty=1;return;
    }
    if(editing==DELETE_WINDOW && how==KEY_DOWN && (k!=K_MENU || locked || dark || sending() || page!=CLIP)){editing=0;dirty=1;return;}
    if(bench){if(k==K_EXIT && how==KEY_DOWN)bench_cancel();return;}
    if(sending() || ((page==INFO || page==RADIO_LAB || lab_scope ||
        (page==VALUE && value_for==2 && back==RADIO_LAB)) &&
        (ptt_down() || radio_transmitting()))){ armed=0; return; }
    /* Require a visible prompt and a standalone MENU before replacing a map row. */
    if(page==RADIO_LAB && k==K_MENU && (rl.tab==RL_LOG || rl.tab==RL_MAP) &&
       (note.until || (rl.pending && how==KEY_SHIFTED))){
        rl.pending=0;
        if(!note.alarm)note.until=0;
        dirty=1;return;
    }
    static u16 from; static u8 spent,began;                  /* UP held on a channel: the channel before the press, and nothing more until the key is let go */
    int d=(k==K_UP)-(k==K_DOWN),n=digit(k),side=k==K_TOP?0:k==K_P1?2:k==K_P2?4:-1,holds=k==K_TOP || k==K_P2; dirty=1;       /* on lists DOWN moves down; holds: another key may come while it is held, so it acts when it is released */
    int typing=page==RADIO && sel==5 && !editing?1:page==RADIO && sel==2 && !free_tune && nchan?2:page==EDIT && sel==E_POWER && !e_ask?3:0;
    if(how==KEY_DOWN && n>=0 && typing && !dark && !locked){                        /* the code of the power typed: global, on this channel, in the editor. 0: LOW, on a channel GLOBAL */
        static u32 digit_at; static u16 value; static u8 before;
        if(now-digit_at>1800 || value>=100 || before!=typing)value=0;
        digit_at=now; before=(u8)typing; value=(u16)(10*value+n);
        if(value>171){ value=0; say_note("APC 1-171",typing==1?"0 = 3 W":"0 = GLOBAL",1,1200); }else note.until=0;
        u32 v=value?value+3u:0;
        if(typing==1)power=(u8)(v?v-1:0);
        else if(typing==2){ own_set(rec_now(),v); touched=1; }
        else{ e_c.power=(u8)v; e_c.high=own_high(v,e_c.high); }
        wake(); return;
    }
    if(how==KEY_DOWN && n>=0 && page==SCREEN && sel==4 && !editing && !dark && !locked){      /* the time typed, four digits */
        static u32 digit_at; static u16 value; static u8 count; if(now-digit_at>4000 || count>3)value=count=0;
        wake(); digit_at=now; value=(u16)(10*value+n); if(++count<4){ say_note("TIME",num("",value,""),0,3000); return; }
        note.until=0; if(value/100>23 || value%100>59 || !time_set(value/100u,value%100u))NOTE155("TIME","0000 - 2359",1,1500); return;
    }
    if(how==KEY_DOWN)armed=!dark;
    if(how==KEY_SHORT && !armed)return;                             /* the press that switched the light on does nothing else when it is let go: # opened the spectrum here */
    if(dark){ if(how==KEY_DOWN || how==KEY_SHIFTED)wake(); return; }      /* the first press only switches the light on, */
    if(how==KEY_REPEAT && !armed)return;                   /* also when it is held */
    wake();                                            /* only darkened the page can be read: the key works at once */
    if(how==KEY_DOWN){ spent=0; from=at; began=page; }
    /* The countdown covers the list. Never edit a hidden row. */
    if(replay_left && side<0){
        if(how==KEY_DOWN && (k==K_EXIT || k==K_MENU)){
            replay_stop();armed=0;spent=1;replay_at=now;replay_guard=1;
        }
        return;
    }
    if(how==KEY_SHIFTED){
        if(locked)NOTE155("KEYS LOCKED","hold # to unlock",0,1200);
        else if(page==HOME || page==SCAN)shifted(k,d,n);
        /* A chord may dismiss a notice but must never toggle beacons. */
        else if(k==K_MENU && page==RADIO && sel==radio_base()+3)note.until=0;
        else if(side<0)app_key(k,KEY_DOWN);
        return;
    }
    if(how==KEY_HELD && k==K_UP && page==FOUND && nfound && !locked && armed){ spent=1; found_scan_go(); return; }
    if(how==KEY_HELD && k==K_UP && page==HOME && !free_tune && !locked && armed){ spent=1; at=from; due=1; scan_go(0); return; }      /* as in OpenGD77: the chosen zone is scanned */
    if(spent)return;
    /* Only HOME defers MENU. Release after a hold must not select a call. */
    if(k==K_MENU && page==HOME && !locked){
        if(how==KEY_DOWN)return;
        if(!armed || began!=HOME)return;
        if(how==KEY_HELD){spent=1;recall(1);return;}
        if(how==KEY_SHORT)how=KEY_DOWN;
    }
    if(side>=0 && !locked && armed){                       /* a key with a second function acts when it is released or held, else at once */
        int wait=holds || key_fn[side+1]!=F_NONE; u32 f=how==(wait?KEY_SHORT:KEY_DOWN)?key_fn[side]:how==KEY_HELD && !(holds && page==SCAN)?key_fn[side+1]:F_NONE;      /* held in a scan it only waits for the zone */
        if(holds && how==KEY_HELD && f!=F_NONE)key_shift=0;
        if(replay_left){
            if(f==F_REPLAY){
                replay_stop();note.until=0;replay_at=now;replay_guard=1;
            }
            return;
        }
        if(holds && how==KEY_HELD && page==SCAN)NOTE155("SHIFT","UP DOWN 0-9 ZONE",0,20000);
        if(holds && how==KEY_HELD && f==F_NONE && page==HOME)say_note("SHIFT",type_now()==3?"* FM  # DEC  0-9 ZONE":in_band(MEM32(rec_now()+4),3)?"* DMR   UP DOWN 0-9 ZONE":"UP DOWN 0-9 ZONE",0,20000);
        if(holds && how==KEY_LONG && (page==SCAN || !key_fn[side+1]))note.until=0;
        if(f!=F_NONE && !editing){
            note.until=0;
            if(page==SPECTRUM)sp_leave(0);
            else if(page==SCAN || page==RANGE)scan_leave(0);    /* any of them ends a scan */
            else if(page==QUICK && f==F_QUICK)home();
            else if(page==HOME || page==QUICK){ if(page==QUICK)home(); do_fn(f); }
        }
        return;
    }
    if(how!=KEY_DOWN && !(how==KEY_REPEAT && d) && !(page==NAME && k==K_EXIT && how==KEY_HELD) && !(k==K_HASH && page!=NAME && (how==KEY_HELD || (how==KEY_SHORT && began==HOME))))return;
    if(how==KEY_HELD && page!=NAME){ if(page==HOME||locked){ locked^=1; say_note(locked?"KEYS LOCKED":"KEYS FREE",locked?"hold # to unlock":0,0,1200); } return; }
    if(locked){ if(how==KEY_DOWN)NOTE155("KEYS LOCKED","hold # to unlock",0,1200); return; }
    if(note.until && note.alarm){ note.until=0; }
    if(page==NAME){ if(how!=KEY_SHORT)name_key(k,how,d,n); return; }
    if(own_dial){ if(how==KEY_DOWN || (how==KEY_REPEAT && d))own_key(k,d,n); return; }
    if(page==WRITE){ if(how==KEY_DOWN)write_key(k,d,n); return; }
    if(how==KEY_SHORT){ if(page==HOME)sp_start(); return; }         /* # let go: held it locks the keys */
    int e=d?d:(k==K_HASH)-(k==K_STAR);                 /* * back, # on */
    if(editing && auto_edit && page==REC && !sel){
        if(e){change(item(sel),e);touched=1;}
        if(k==K_MENU || k==K_EXIT){
            if(k==K_MENU && touched){
                rec_parrot_abort();
                if(auto_draft!=3)rec_auto=auto_draft;
                else if(!rec_parrot_once(millis()))NOTE155("PARROT OFF","CHECK FM / BUSY",0,1600);
                else NOTE155("PARROT 1X","60s / ONE REPLY",0,1400);
            }
            auto_edit=editing=0;dirty=1;
        }
        return;
    }
    if(editing==TX_WINDOW || editing==DELETE_WINDOW){clip_key(k,e);return;}
    if(editing>=DEPTH_WINDOW){duration_key(k,e);return;}
    if(editing){
        if(comp_panel()){
            if(n>=0 && n<=5){spin_dir=0;sel=n==5?(sel^8):((sel&8)+n);see();return;}
            if(n==6 && sel<8){low_cut=(low_cut+1)&3;return;}
            if(n==7){meter_curve^=1;return;}
            if(how==KEY_REPEAT && d && (sel&7)){rx_adjust(d*5);return;}
            if(k==K_EXIT){comp_snapshot(1);editing=0;return;}
        }
        if(e){ change(item(sel),e); moved+=e; touched=1; }
        if(k==K_EXIT && page==EDIT)e_c=e_was;
        else if(k==K_EXIT && touched){ for(;moved;moved-=e){ e=moved>0?1:-1; change(item(sel),-e); } if(item(sel)>>3==RADIO){ for(u32 i=0;i<11;i++)MEM32(kept_rec+4*i)=kept[i]; keep_choice(1); quick_fill(); retune(); } }
        if(k==K_EXIT || k==K_MENU)editing=0;
        return;
    }
    switch(page){
    case HOME:
        if(shift_status && (n==1 || k==K_EXIT)){
            shift_command(n==1?2:0);
            break;
        }
        if(d){
            if(free_tune){ u32 h=step_hz(vfo_hz,steps[step_i],d); if(in_band(h,VFO[2])){ lent=0; vfo_hz=h; if(VFO[2]==1 && is_airband(h))vfo_am=1; tune_free(); }else if(how==KEY_DOWN)say_note("END OF THE BAND",VFO[2]==3?"200 - 550 MHz":"60 - 960 MHz",0,1200); }
            else if(nchan){ at=(u16)(d>0?(at+1u<nchan?at+1u:0):(at?at-1u:nchan-1u)); show(); }
        }
        if(n>0||(n==0)){ entry(0); goto type; }
        if(k==K_MENU){ page=MENU; if(sel_menu>=9)sel_menu=0; }      /* always the first page of tiles: MENU and a digit open the same every time */
        if(k==K_EXIT){ if(free_tune)show(); else vfo(); }
        if(k==K_STAR){ if(type_now()==3)next_slot(); else next_width(); }
        break;
    case ENTRY: type:
        if(n>=0){ bad_entry=0; if(ntyped<6){ typed[ntyped++]=(char)('0'+n); typed[ntyped]=0; } if(ntyped==6)entry_done(); }
        if(k==K_MENU && ntyped)entry_done();
        if(k==K_EXIT){ bad_entry=0; if(ntyped){ ntyped=0; typed[0]=0; }else if(entry_for)page=entry_for==5?QUICK:entry_for>2?EDIT:RANGESET; else home(); }
        if(d<0 && ntyped)typed[--ntyped]=0;            /* DOWN or the knob to the left: one digit */
        if(k==K_STAR && !entry_for)entry_step=(u8)((entry_step+1)%COUNT(steps));
        if(k==K_HASH && !entry_for){ entry_mode=(u8)((entry_mode+1)%4); entry_mode_set=1; bad_entry=0; }
        break;
    case MENU:
        if(n==0){lab_open(1);break;}
        if(d)sel_menu=(u8)((sel_menu+(d>0?TILES-1:1))%TILES);
        if(k==K_STAR || k==K_HASH)sel_menu=(u8)(sel_menu<9?9:0);      /* the other page of tiles */
        if(n>0)open(sel_menu/9*9+n-1);
        if(k==K_MENU)open(sel_menu);
        if(k==K_EXIT)home();
        break;
    case SCAN: case RANGE:
        if(k==K_EXIT){ scan_leave(0); break; }
        if(k==K_MENU){ scan_leave(1); break; }
        if((k==K_HASH || (n==0 && !ranging && !scan_found)) && scan.state==SCAN_HOLD){ u32 i=scan.item; if(ranging){ add_own(item_hz(i)); scan.state=SCAN_WAIT; break; } u32 c=item_ch[i];
            if(!scan_found && !(skip[i>>3]>>(i&7)&1)){
                if(nscan)nscan--;
                if(rec_type(c)==3 && scan_dmr)scan_dmr--;
            }
            skip[i>>3]|=(u8)(1<<(i&7)); if(!scan_found && k==K_HASH)blocked[c>>3]|=(u8)(1<<(c&7)); scan.dbm=NO_LEVEL; scan_next(&scan,1); if(scan.state==SCAN_OFF){ scan_leave(0); NOTE155("ALL BLOCKED","nothing left to scan",0,2000); } break; }
        if(page==RANGE && scan.state!=SCAN_HOLD){ if(d){ cursor=(int16_t)(cursor<0?80:cursor+d*(how==KEY_REPEAT?4:1)); if(cursor<0)cursor=159; if(cursor>159)cursor=0; } if(k==K_STAR){ stop_i^=1; scan.stop=stop_i; say_note(stop_i?"STOPS":"GOES ON",stop_i?"at every signal":"only notes the signals",0,1500); } if(k==K_HASH){ learning=1; sweep_at=graphed=0; hit_at=sw.hits=0; sw.passes=scan.passes=0; NOTE155("TAKE ANTENNA OFF","learns own signals",0,3000); } }
        else if(d){ if(ranging)scan.state=SCAN_WAIT; else scan_next(&scan,d); }
        break;
    case VALUE:
        if(value_for==2){                              /* * takes the input amplifier out, 30 dB less, when the transmitter is near; # forgets the highest level */
            if(n==1)hunt_audio^=1;
            if(k==K_STAR){ lna_mode=lna_mode==2?0:2; hunt_top=NO_LEVEL; } if(k==K_HASH)hunt_top=NO_LEVEL;
            if(k==K_MENU||k==K_EXIT){ lna_mode=hunt_lna; hunt_audio=0; page=back; } break; }
        if(e && value_for){ int v=bright+e; if(v>=1 && v<=6){ bright=(u8)v; set_bright(); } }
        else if(e){ int v=(squelch==255?4:squelch)+e; if(v>=0 && v<=9)squelch=(u8)v; }
        if(k==K_EXIT){ if(value_for){ bright=kept_v; set_bright(); }else if(squelch!=kept_v){ squelch=kept_v; if(squelch==255)retune(); } }
        if(k==K_MENU||k==K_EXIT)page=back;
        break;
    case SPECTRUM: sp_key(k,how,d,n); break;
    case PLAIN: if(d){ u32 c=sms_count>8?8:sms_count; if(c)sms_at=(u8)((sms_at+(d>0?c-1:1))%c); } if(k==K_EXIT)page=MENU; if(k==K_MENU)write_open(); break;
    case INFO:
        if(n==1 || n==0)lab_open(!n);
        else if(k==K_EXIT||k==K_MENU)page=MENU;
        break;
    case RADIO_LAB:
        if(rl.tab==RL_MAP && !rl.pending && (rl.row<RL_CAP || k!=K_MENU || rl.mode)){survey_key(k,n,d);break;}
#ifdef RL_LAST
        if(!rl.tab){
            air_detail=disc_view=0;
            if(n>0){lab_choice=n-1;k=K_MENU;}
            if(k==K_MENU && lab_choice==1){home();do_fn(F_SHIFT);break;}
            if(k==K_MENU && lab_choice==6)disc_view=1;
        }
        if(rl.tab==RL_LOG && !rl.pending){
            if(n==7){disc_view^=1;air_detail=0;break;}
            if(disc_view){
                Discovery *q=&discovered[disc_pos];
                if(k==K_EXIT){
                    if(rl.mode)survey_stop();
                    else{
                        disc_view=0;
                        if(lab_choice==6)rl.tab=RL_MENU; /* direct Discovery, not Air Log */
                    }
                    break;
                }
                if(d && disc_count){disc_pos=rl_move(disc_pos,-d,disc_count);break;}
                if(n==2 && !rl.mode && disc_count){
                    if(!air_has(q->last.event,q->last.hz) || !air_play(q->last.event,q->last.hz))
                        NOTE155("NO AUDIO","",0,900);
                    break;
                }
                if(!rl.mode && k==K_STAR && disc_count){
                    RLCall *a=&q->last;
                    edit_new(a->hz,a->mode,q->wide,a->slot?a->cc:1,a->slot?a->slot:1,0,
                             a->slot && a->kind!=3?a->to:0);
                    break;
                }
                if(n!=0 && n!=5 && (n!=1 || rl.mode))break;
            }
            if(rl.mode && n==5){
                air_record^=1;
                if(!air_record)air_bind(0,0);
                break;
            }
            if(!rl.mode && n==2 && rl.count){
                RLCall *a=rl_event(&rl,rl.offset);
                if(air_has(a->event,a->hz)){
                    if(!air_play(a->event,a->hz))NOTE155("AUDIO BUSY","Try again later",0,1200);
                    break;
                }
                if(!air_detail){NOTE155("NO AUDIO","",0,900);break;}
            }
            if(air_detail && k==K_EXIT){air_detail=0;break;}
            if(rl.mode && (k==K_EXIT || n==0)){survey_stop();break;}
            if(n==0 || n==5 || (disc_view && n==1)){
                if(n==1 && (scope<ZONE0 || !survey_load(RL_ZONE+scope-ZONE0))){
                    NOTE155("SELECT ZONE","Choose a zone first",0,1200);break;
                }
                if(n!=1)survey_load(0);rl.row=rl.offset=air_detail=0;
                survey_key(K_MENU,-1,0);
                if(rl.mode==1){auto_rx=1;air_record=n==5;}
                break;
            }
            if(k==K_MENU && (!air_detail || rl.mode)){air_detail=!!rl.count;break;}
        }
        if(rl.tab==RL_LOG && !rl.mode && air_detail && !rl.pending && rl.count && (n==1 || n==2)){
            RLCall *a=rl_event(&rl,rl.offset);
            int result=n==1?last_save(a->event,a->hz,a->mode,a->start,a->from):
                            last_play(a->event,a->hz,a->audio-1u);
            if(result==LAST_PENDING){
                rl.saving=1;rl.save_event=a->event;rl.save_channel=on_ch;rl.save_hz=on_hz;
            }else if(result<0){
                if(n==2 && result==LAST_NONE)a->audio=0;
                say_note(n==1?"SAVE LAST CALL":"CALL AUDIO",
                         result==LAST_BUSY?"Audio busy":
                         result==LAST_FULL?"No free slot":
                         result==LAST_LONG?"Call too long":
                         result==LAST_CHANGED?"Replay changed":"No matching audio",0,1400);
            }else if(n==1){
                a->audio=(u8)(result+1);
                say_note("CALL SAVED",num("Protected slot ",a->audio,""),0,1200);
            }
            dirty=1;break;
        }
#endif
        /* The disabled live IQ reader is never launched by this menu. */
        if(rl_key(&rl,-d,k==K_MENU,k==K_EXIT,(k==K_HASH)-(k==K_STAR)))page=lab_parent;
        else if(rl.tab==RL_MAP){while(rl.row<RL_CAP-1 && !rl_freq(&rl,rl.row))rl.row++;}
        else if(rl.tab==RL_SCOPE || rl.tab==RL_HUNT){
            int scope=rl.tab==RL_SCOPE;
            rl.row=rl.tab-1;rl.tab=RL_MENU;
            if(scope){
                if(monitoring())NOTE155("MONITOR ACTIVE","Close monitor first",0,1600);
                else{sp_start();lab_scope=page==SPECTRUM;}
            }
            else do_fn(F_HUNT);
        }
        break;
    case CALL: if(d){u32 count=log_count();sel=(u16)((sel+(d>0?count-1u:1u))%count);}
        if(k==K_EXIT){if(direct_card)home();else{page=CALLS;see();}}
        if(k==K_MENU && fm_log){ const FmCall *a=&analog[sel]; home(); listen(a->hz,a->wide,0,a->am); break; }
        if(k==K_MENU && !fm_log){ const Call *q=&calls[sel]; home(); if(q->ch<SPARE)open_ch(q->ch); else{ place_free(q->hz,3); VFO[0x11]=q->slot; VFO[0x10]=q->cc; cc_hz=q->hz; tune_free(); } if(dmr_rx!=RX_ALL)say_note(rx_name[dmr_rx],"SIDE 2 held opens all",0,2000); } break;
    case EDIT: if(n>=0 && !e_ask && (sel==E_RX || sel==E_TX)){ entry(sel+2); goto type; }      /* typed at once */ /* fall through */
    default: list_key(k,-d);
    }
    if(survey_inhibit!=1)
        survey_inhibit=page==RADIO_LAB && rl.tab==RL_MAP && !rl.mode?2:0;
}

void app_turn(int d){
    if(guide_text){guide_step(d);return;}                                  /* clockwise: next channel, next line, higher value */
    if(sending())return;
    if(dark || dim)wake();                             /* the knob lights the screen and works at once, other than a key (the owner, 25.12.2026) */
    if(block_knob())return;
    if(editing && comp_panel() && (sel&7)){
        if(!d || locked)return;
        int dir=d>0?1:-1;u32 t=millis();
        if(dir!=spin_dir || t-spin_at>90)spin_run=0;
        spin_dir=dir;spin_at=t;
        if(d>256)d=256;if(d< -256)d=-256;
        int delta=0;
        while(d){if(spin_run<9)spin_run++;delta+=spin_run>=9?6:spin_run>=4?3:1;d-=dir;}
        rx_adjust(dir*delta);last_key=t;return;
    }
    int up=d>0; if(!up)d=-d;
    if(page==SPECTRUM){ while(d--)sp_turn(up?1:-1); return; }
    for(;d--;){ int list=page==MENU||(page>=ZONES && page!=VALUE && page!=SCAN && page!=RANGE && page!=NAME && !editing); app_key(up!=list?K_UP:K_DOWN,KEY_DOWN); }
}
void app_twist(int d){ if(guide_text){guide_step(d);return;} if(sending() || block_knob())return; if(page==HOME || page==SCAN)app_key(d>0?K_UP:K_DOWN,KEY_SHIFTED); else app_turn(d); }      /* the knob while TOP or SIDE 2 is held: through the zones, on all other pages as ever */
#include "state.h"
extern const unsigned char pair_stream[];
extern unsigned char labels_start[],labels_end[];
static unsigned char *expand_pair(unsigned char *dst,unsigned c){
    if(c>=96){
        const unsigned char *pair=pair_stream+96+2*(c-96);
        dst=expand_pair(dst,pair[0]);
        return expand_pair(dst,pair[1]);
    }
    *dst++=pair_stream[c];return dst;
}
static const char release_number[]=VERSION;
void __attribute__((noinline)) unpack_labels(void){
    /* Installer verifies the image checksum. Expand only our own linked
       renderer before the first LCD frame through uncached PSRAM. */
    extern const u8 lcd_blob[];
    extern u32 lcd_start[],lcd_end[];
    volatile u32 *out=(volatile u32 *)((u32)lcd_start|0x20000000u);
    u32 count=(u32)(lcd_end-lcd_start);
    const u8 *in=lcd_blob;
    for(u32 i=0;i<count;){
        unsigned mask=*in++;
        for(int j=0;j<8 && i<count;j++,mask>>=1){
            u32 v=in[0]|in[1]<<8;in+=2;
            if(mask&1){
                unsigned n=1+(v>>12),d=1+(v&4095);
                while(n--){out[i]=out[i-d];i++;}
            }else{
                out[i++]=v|in[0]<<16|(u32)in[1]<<24;in+=2;
            }
        }
    }
    const unsigned char *src=pair_stream+416;
    for(unsigned char *dst=labels_start;dst<labels_end;)dst=expand_pair(dst,*src++);
}
void app_init(void){
    u32 v=MEM8(APP_CTX+0x8a); for(bright=6;bright>1 && bright_v[bright]>v;bright--){}
    last_key=millis(); book_open(); state_begin();
    set_scope(ALL); find(MEM16(APP_CTX+0x70)); for(int i=0;i<160;i++)trace[i]=NO_LEVEL; sweep_clear();
    page=HOME; dirty=1; radio_init(); show();
}
static void follow(void){                              /* Night has another channel than we show */
    u32 c=MEM16(APP_CTX+0x70); if(c>=SPARE || !rec_type(c) || (c==cur_ch() && !free_tune))return;
    find(c); if(!nchan || chan[at]!=c){ set_scope(ALL); find(c); }
    show();
}
void app_pause(void){
    guide_text=0;
    /* Resume calls want(), Night uses its own handover. */
    if(page==SAT_RX){air_bind(0,0);rl.active=0;sat_ui.armed=sat_return=0;sat_rx.tuned=0;page=MENU;}
    survey_stop();
    rl_track(&rl.history,millis(),0,0,0,0,0);
    if(page==VALUE && value_for==2){lna_mode=hunt_lna;page=back;}
    hunt_audio=0;
    auto_edit=0; rec_parrot_abort();
    app_live[1]=0; wake(); monitor(0); editing=0; edit_drop(); note.until=0; if(scan.state!=SCAN_OFF)scan_leave(0); if(sp)sp_leave(0); star_back(0); due=untuned=0; }
void app_resume(void){ last_key=now=millis(); left=MEM16(APP_CTX+0x70); want(free_tune); }
void app_leave(void){ app_pause(); if(nchan)radio_handover(chan[at]); dmr_off(); radio_night(1); left=MEM16(APP_CTX+0x70); }
void app_enter(void){                                  /* a channel chosen on Night's screen is taken over; otherwise all is as it was left */
    radio_night(0);                                    /* our own rule again: closed until PTT is asked for here */
    last_key=now=millis();
    static u8 started;
    if(MEM16(APP_CTX+0x70)!=left)follow();
    if(!started){started=1;state_load();st_ready=1;}
    if(!due)want(free_tune);
}
void app_retune(void){ want(free_tune); }
int app_urgent(void){
    if(guide_text)return urgent_draw==1?1:0;
    if(!urgent_draw || (scan.state==SCAN_OFF && sp!=SP_SWEEP))return 0;
    if(sp==SP_SWEEP && sp_view==SPEC_FALL && sp_i && sp_ms && !note.until &&
       urgent_draw==2 && now-last_key>400)return 2;
    return 1;
}
int app_busy(void){ if(sp==SP_SWEEP)return millis()-last_key<1500?1:3;          /* 1: a key has just been used, draw sooner */
    return scan.state==SCAN_OFF?0:scan.state==SCAN_WAIT && (ranging || looking)?ranging?2:3:1; }
static u8 bar;                                         /* only the level bars have changed */
int app_dirty(void){ if(guide_text)return !!dirty; return dirty || (meter_pick && !dark)?1:bar?2:0; }
u32 app_state(void){ return (u32)page<<24|(u32)scan.state<<20|scan.item; }
static u32 t_turn;                                     /* the last time free tuning changed between repeater and station itself */
static int16_t level(const Sense *s){                  /* the change is not to be seen: for a moment the last level stays */
    static int16_t last=NO_LEVEL; if(s->rssi==0x7f && now-t_turn<300)return last;
    return last=(int16_t)(s->rssi==0x7f || s->rssi<=0?NO_LEVEL:-s->rssi);
}
static const Heard *last_call(void){ const Heard *a=&dmr.heard[0],*b=&dmr.heard[1]; if(dmr.slot)return dmr.slot==2?b:a; return !(b->known&2) || (a->known&2 && a->at-b->at<0x80000000u)?a:b; }
/* Only the selected voice slot can populate the idle display. Never
   extend the audio gate, scan hang time or live telemetry. */
static void remember_call(u8 open){
    if(open){
        const Heard *q=last_call();
        if((q->known&6)==2){last_rx=*q;held_slot=dmr.slot;}
        else if(!(q->known&4) || !dmr_open)last_rx.known=0;
    }else if(dmr_open)closed=now;
    else if(expired())last_rx.known=0;
    dmr_open=open;
}
static inline __attribute__((always_inline)) int note_visible(void){
    return note.until && (note.alarm || (!replay_left && !editing && !e_ask));
}
void app_tick(u32 ms,int visible){
    static u32 t_trace; static u8 was_tx,fm_open; now=ms;
    if(page==SAT_RX){if(visible)sat_tick();return;}
    /* Baseline belongs only to uninterrupted, stationary digital RX. */
    /* A delayed tick may see both a timeout and a new block. Retire
       only the LC generations sampled at the end of the last poll. */
    static u32 lab_previous[2];
    static u32 lab_blocks,lab_hz;
    static u16 lab_ch;
    static u8 lab_stalled;
    u8 expired_home=lab_hz && rl.valid && ms-rl.last>=SCAN_STALE_MS;
    rl_clock(&rl,ms);
    for(unsigned i=0;i<2;i++){
        if(lab_id[i].state==1 && ms-lab_id[i].seen>=LAB_ID_MS){
            lab_id[i].state=2;
            if(rl.valid && rl.live.slot==i+1){
                rl.live.slot=rl.live.cc=rl.live.kind=0;
                rl.live.from=rl.live.to=0;
                dirty=1;
            }
        }
    }
#ifdef RL_LAST
    if(rl.saving){
        int cancel=!visible || due || bench || ptt_down() || radio_transmitting() ||
                   on_ch!=rl.save_channel || on_hz!=rl.save_hz;
        int status=last_step(cancel);
        if(status==LAST_PENDING){
            unsigned progress=1+last_progress();
            if(progress/10!=rl.saving/10)dirty=1;
            rl.saving=(u8)progress;
        }else{
            rl.saving=0;dirty=1;
            if(status>=0)for(unsigned i=0;i<rl.count;i++){
                RLCall *a=rl_event(&rl,i);
                if(a->event==rl.save_event)a->audio=(u8)(status+1);
            }
            if(visible && page==RADIO_LAB && !bench && !ptt_down() && !radio_transmitting() && !(note.until && note.alarm)){
                if(status>=0)say_note("CALL SAVED",num("Protected slot ",status+1,""),0,1200);
                else NOTE155("SAVE STOPPED","Source or slot busy",0,1400);
            }
        }
    }
#endif
    if(shift_status && (!visible || page!=HOME || sp ||
       due || bench || ptt_down() || radio_transmitting() || monitoring()))shift_command(0);
    /* Redraw once more when catch-up reaches live audio in the ISR. */
    static u32 refreshed;
    if(shift_status){
        if(!refreshed || ms-refreshed>=150){dirty=1;refreshed=ms;}
    }else if(refreshed){dirty=1;refreshed=0;}
    if(due || sp || bench || !visible || (scan.state!=SCAN_OFF && ranging))rl.valid=rl.active=0;
    if(due || sp || bench || !visible || scan.state!=SCAN_OFF || lab_hz!=on_hz || lab_ch!=on_ch){
        if(lab_hz)rl.valid=rl.active=0;
        lab_hz=0;
    }
    if(editing==DELETE_WINDOW && now-delete_started>=4000u){editing=0;dirty=1;}
    if(!rec_full)full_seen=0;
    else if(!full_seen && visible && !editing && !e_ask && !replay_left && !note.until){
        NOTE155("STORAGE FULL","NO RECORDING",0,1800);
        full_seen=1;
    }
    u8 before_tx=bench;
    static u32 last_clock;
    if(replay_left || last_clock){
        ReplayTime t=replay_time();
        u32 stamp=((t.total*15+999)/1000)<<20 | ((t.current*15+999)/1000)<<10 | t.more;
        if(stamp!=last_clock){last_clock=stamp;dirty=1;}
        replay_at=now;replay_guard=1;
    }else if(replay_guard)block_knob();
    extern void css_mode(int);css_mode(monitoring());
    if(!ptt_down() && !due)survey_inhibit=page==RADIO_LAB && rl.tab==RL_MAP && !rl.mode?2:0;
    radio_watch();
    if(rl.mode){
        lab_hz=0;
        if(ptt_down())survey_inhibit=1;
        if(survey_inhibit || !visible || page!=RADIO_LAB || (rl.tab!=RL_MAP && rl.tab!=RL_LOG) || bench || radio_transmitting())survey_stop();
        else{survey_tick();goto display_timers;}
    }
    arts_update(ms);
    rl_track(&rl.history,ms,visible && arts_on && arts.active && arts.heard &&
             !bench && !ptt_down() && !radio_transmitting(),
             arts.lost,arts_channel,arts_freq,arts_code);
    if(visible && page==HOME && !dark && (arts_on || arts_send)){
        static u32 refreshed;
        if(ms-refreshed>=160){dirty=1;refreshed=ms;}
    }
    { static u32 told; if(sms_count!=told){ while(told!=sms_count){ sms_when[told&7]=now; told++; } sms_at=0; wake(); if(page==PLAIN)dirty=1; else say_note("MESSAGE",person(sms_box[(told-1)&7].from),0,4000); } }
    { static int minute; int m=time_now(); if(m!=minute){ minute=m; if(page==HOME || page==SCREEN)dirty=1; } }
    if(before_tx && !bench){dirty=1;if(free_tune)tune_free();else retune();}
#ifndef OWN_TX
    if(visible)ptt_ready();
#endif
    if(bench!=before_tx)dirty=1;
    if(dmr_works())note_calls(); if(night_at && (int32_t)(now-night_at)>0)link_night(); if(!visible)return;
    if(scan.state!=SCAN_OFF)scan_run();
    else if(sp)sp_run();
    else if(!bench){ if(!due && MEM16(APP_CTX+0x70)!=SPARE && !radio_transmitting())follow(); tune_due(); }
    if(!bench && scan.state==SCAN_OFF && sp!=SP_SWEEP && !due && free_tune && VFO[2]==3){ Sense s; radio_sense(&s); if(origin_step(&origin,&s)){
        due=1; tune_due(); t_turn=now=millis();
        if(untuned && (radio_why==WHY_BUSY || radio_why==WHY_ANSWERS || radio_why==WHY_SCREEN)){ due=untuned=0; origin.direct^=1; vfo_rec[2]=origin.direct?vfo_hz:0; }      /* not now, e.g. while PTT is held: the receiver goes on as it was, asked again later */
    } }
display_timers:
    if(note.until && (int32_t)(now-note.until)>0){ note.until=0; urgent_draw=dirty=1; }
    if(page==NAME && text_tick(&name_t,now))dirty=1;
    if(page==WRITE && write_tick(&wr_t,now))dirty=1;
    if(wr_sent){ int r=dmr_written(); if(r){ wr_sent=0; if(r==1){ write_start(&wr_t); if(page==WRITE)page=PLAIN; } say_note(r==1?"SENT":"NOT SENT",0,0,2000); dirty=1; } }
    if(scan.state==SCAN_HOLD || radio_transmitting())wake();
    if(scan.state==SCAN_HOLD && now-t_trace>=150){ t_trace=now; dirty=1; }      /* level and time go on while it stays */
    if(light && !dark && !dim && (int32_t)(now-last_key)>(int32_t)(light_s[light]*1000u)){ if(dims){ dim=1; n_bright(bright_v[1]); }else{ dark=1; n_dark(); } }
    { static u32 t0,n0; if(scan.state==SCAN_OFF)rate=0; if(scan.state==SCAN_OFF || scan.state==SCAN_HOLD){ t0=now; n0=scan.looks; }else if(now-t0>=1000){ rate=((scan.looks-n0)*1000u+(now-t0)/2)/(now-t0); t0=now; n0=scan.looks; } }      /* without the time it stays on a call */
    if(was_tx!=radio_transmitting()){ was_tx=(u8)radio_transmitting(); dirty=1; }
    if(was_tx){lab_hz=0;rl.valid=rl.active=0;} /* TX can start between two 150 ms observations. */
    if(was_tx){ static u32 t_tx; if(now-t_tx>=200){ t_tx=now; dirty=1; } }      /* time and level go on */
    /* Night 880d11c8 disables charge detection when the pin is absent. */
    static u32 pct_time,pct_sum;
    static u8 samples;
    if(was_tx || now-pct_time>5000){ samples=0; pct_sum=0; }
    if(!was_tx && now-pct_time>=1000){
        pct_time=now;
        u32 sum=MEM32(0x82062644);
        if(sum<8*250 || sum>8*1023){
            samples=0; pct_sum=0;
            if(have_pct){have_pct=0; dirty=1;}
        }else{
            if(!have_pct){ shown_pct=battery_pct((sum+4)/8,MEM32(0x82062624),MEM32(0x82062620),MEM8(APP_CTX+0x86)); have_pct=1; dirty=1; }      /* the first reading is shown at once, the mean of eight follows */
            pct_sum+=sum;
            if(++samples==8){
                u8 pct=battery_pct((pct_sum+32)/64,MEM32(0x82062624),
                                   MEM32(0x82062620),MEM8(APP_CTX+0x86));
                if(display_pct()!=pct)dirty=1;
                shown_pct=pct; have_pct=1; pct_sum=0; samples=0;
                /* every eight seconds. Ten percent and less is said once in five minutes; empty for half a minute: the radio switches itself off, before the cells are harmed (Night 880d13c0). Transmitting is not forbidden */
                static u32 said; static u8 empty; empty=pct?0:(u8)(empty+1);
                if(empty>=4)power_down(); if(empty)NOTE155("BATTERY EMPTY","switching off",1,9000); else if(pct<=10 && (!said || now-said>300000)){ said=now; say_note("BATTERY LOW",num("",pct," %"),1,3000); }
            }
        }
    }
    u8 before=battery.mark;
    battery_update(&battery,now,was_tx?0:MEM32(0x82062644),
                   MEM8(0x820b84b8)==1,MEM8(0x820b84b9)==1,MEM32(0x820b84b4));
    if(before!=battery.mark){ dirty=1; if(battery.mark)wake(); }      /* put into the cradle */
    if(rl.mode)return;
    extern volatile u32 afc_home;
    if(page==VALUE && value_for==2 && now-hunt_at>=150){ Sense q; radio_sense(&q); int16_t v=due || untuned || bench || was_tx ||
            !q.ready || q.rssi<=0 || q.rssi>=127?NO_LEVEL:(int16_t)-q.rssi;
        hunt_at=now;
        if(hunt_audio && rl_beep(&hunt_sound_at,now,v,1,bench || untuned ||
            ptt_down() || radio_transmitting() || replay_left || arts_notes))sound_ready();
        if(v!=hunt_db){ hunt_db=v; dirty=1; } if(v!=NO_LEVEL && (hunt_top==NO_LEVEL || v>hunt_top)){ hunt_top=v; dirty=1; } wake(); }
    int fm_home=page==HOME && scan.state==SCAN_OFF && !sp && !due && type_now()==1;
    afc_home=fm_home && !mon && !was_tx;
    /* AUTO normally stops repainting after carrier onset. A new
       confirmed tone needs one repaint, never one per audio block. */
    u8 level_now=knob_read();
    if(level_now!=knob_level){knob_level=level_now;dirty=1;}
    { static u8 lit; int m=(int)knob_level-lit; if(m>=2 || m<=-2){ lit=knob_level; wake(); } }      /* turning the volume lights the screen (the owner, 25.12.2026); one percent up and down is only the converter */
    u32 previous=tone_code;
    int holding=scan.state==SCAN_HOLD;
    u32 tuned_fm=0;
    if(!sp && !was_tx){
        if(holding && (ranging || rec_type(item_ch[scan.item])==1))tuned_fm=item_hz(scan.item);
        else if(scan.state==SCAN_OFF && !due && type_now()==1)tuned_fm=free_tune?vfo_hz:rec_hz(cur_ch());
    }
    u8 receiving=tuned_fm && (rf_am?am_open:MEM8(MB+0x1f));
    /* A carrier gap can fit between UI ticks. Archive a confirmed code
       once, without splitting the log on every muted block. */
    if(receiving && !rf_am){
        u32 epoch=rx_sub[4];
        if(tone_code && tone_epoch!=epoch)tone_open=0;
        tone_epoch=epoch;
    }
    if(!tuned_fm || tone_hz!=tuned_fm || (receiving && !tone_open))tone_code=0;
    tone_hz=tuned_fm;
    if(receiving){
        if(!rf_am && rx_sub[1]==tuned_fm && rx_sub[0])tone_code=rx_sub[0];
    }else if(tone_open)closed=now;
    else if(expired())tone_code=0;
    if(tuned_fm || sp || due || was_tx || scan.state!=SCAN_OFF)last_rx.known=dmr_open=0;
    if((previous!=tone_code || (tone_code && tone_open!=receiving)) &&
       (holding || (fm_home && fm_still!=FM_STILL)))dirty=1;
    fm_note(tuned_fm,receiving);
    tone_open=receiving;
    if(fm_home){
        u8 open=(u8)(rf_am?am_open:MEM8(MB+0x1f)!=0);
        if(!open && fm_prev && fm_drops<65535)fm_drops++;
        fm_prev=open;
    }else fm_prev=0;
    if(scan.state==SCAN_OFF && !sp && !due && now-t_trace>=150){
        Sense s; radio_sense(&s); if(s.open && s.ready)wake();
        if(!was_tx && !bench){
            if(!s.dmr || !s.ready){
                lab_hz=0;
                rl_receive(&s,1);
            }else if(s.rssi<=0 || s.rssi==127){
                /* A failed reading breaks continuity even at unchanged blocks. */
                lab_blocks=s.blocks;
                rl_receive(&s,1);
            }else if(!lab_hz || lab_hz!=on_hz || lab_ch!=on_ch){
                lab_hz=on_hz;lab_ch=on_ch;lab_blocks=s.blocks;lab_stalled=0;
                rl.valid=rl.active=0;
            }else if(lab_blocks!=s.blocks){
                if(expired_home){
                    lab_retire(lab_previous);
                    rl.active=rl.valid=0;dirty=1;
                }
                lab_blocks=s.blocks;lab_stalled=0;
                rl_receive(&s,1);
                heard_stamps(lab_previous);
            }else if(!s.sync && rl.valid && rl.busy){
                /* HOME lost sync without a new block. End the call without
                   adding a map sample or attaching mixed PCM to either ID. */
                lab_forget_ids();
                lab_stalled=1;
                rl.active=rl.valid=0;dirty=1;
#ifdef RL_LAST
                last_observe(0,on_hz,3);
#endif
            }else if(lab_stalled){
                /* LC seen during a continuing stall cannot identify later audio. */
                lab_forget_ids();
            }
        }
        if(receiving && !monitoring() && s.rssi>0 && s.rssi<127 && (!analog[0].peak || s.rssi<analog[0].peak))analog[0].peak=(u8)s.rssi;
        t_trace=now; trace[trace_head]=level(&s); trace_head=(u8)((trace_head+1)%160);
        if(!was_tx && type_now()==3)remember_call(s.open);
        /* Voice RX runs at the same priority as this task. Keep sensing
           every 150 ms, paint on carrier edges only. No periodic LCD work during speech.
           Key events, notes and tune completion remain independent. */
        if(!fm_home || fm_still==FM_LIVE ||
           (fm_still==FM_AUTO && (!s.open || !fm_open))){
            dirty=1;
        }else if(fm_still==FM_AUTO)bar=1;
        fm_open=(u8)(fm_home && s.open);
    }
    if(lab_hz && expired_home && now-rl.last>=SCAN_STALE_MS){
        lab_stalled=1;
        lab_forget_ids();
#ifdef RL_LAST
        /* A frozen decoder can still supply PCM before the next report. */
        last_observe(0,on_hz,3);
#endif
        rl.active=rl.valid=0;dirty=1;
    }
}
/* the DMR call that is heard, otherwise the last one */

static Head head(const char *tag,u32 c){ Head h={tag,(u16)c,{0,0,0},{C_FG,C_FG,C_CY},display_pct(),0,battery.mark,knob_level}; return h; }
static const Row blank={0,0,0,C_FG,C_FG,0,-1};
static void lines(const char *tag,const char *big,const char *a,const char *b,const char *c,Pair f){ Row r[3]={blank,blank,blank}; r[0].l=a; r[1].l=b; r[2].l=c; InfoView v={head(tag,C_CY),big,0,0,r,3,f}; page_info(&v); }
static void own_draw(void){
    u32 me=MEM32(0x82023fc8u)&0xffffffu; char *big=room(); if(own_draft)add(dec(big,own_draft,0),"_"); else add(big,"_");
    lines("MY ID",big,own_bad?"last digit left out":"1 - 16776415",me?num("now ",me,""):"none saved","until switched off",(Pair){"MENU OK",own_draft?"EXIT DELETE":"EXIT BACK",C_DIM,C_DIM});
}
u32 app_live[16]={0x4556494c,0,0,0,0,0,0,0,0,0,(u32)VERSION[0]|(u32)VERSION[1]<<8|(u32)VERSION[2]<<16|(u32)VERSION[3]<<24};
static const char *step_text(const char *before,u32 i){ char *a=room(); add(add(a,before),khz(steps[i]))[-4]=0; return a; }      /* without the unit */
/* a box over the page. The lines it would cover only in part go away altogether: the upper or lower half of a letter looks like a fault */
static void window(const char *title,const char *line,int alarm){
    if(page==HOME || page==SCAN)rect(BOX(0,88,W_,27),C_BG);
    else if(page!=ENTRY && page!=MENU && page!=RANGE)rect(BOX(0,51,W_,54),C_BG);
    overlay(title,line,alarm);
}
/* DEC counts status reports, not all damaged or lost frames. */
static u8 decoder_status(void){
    if(!show_dec)return 0;
    int fer=dmr_fer();
    return (u8)((fer+1) | (fer>40 && (now&512)?128:0));
}
static const char *v_mic(int bars){ return bars<1?"MIC --":bars>36?"MIC 0 dB":num("MIC -",(u32)(37-bars)*8/5," dB"); }      /* the same scale as the bar: 1.6 dB each */
void app_draw(void){
    static u32 since; static u8 was_open; dirty=bar=urgent_draw=0; nbuf=0;
    if(guide_text && radio_transmitting())guide_text=0;
    if(guide_text){meter_pick=0;guide_draw();return;}
    if(!(editing && comp_panel()))meter_pick=0;
    if(page==SAT_RX){
        static const SatUI restoring={.mode=SU_LEAVE};
        su_draw(sat_return?&restoring:&sat_ui);
        return;
    }
    Head h=head(0,C_OR); Sense s; radio_sense(&s); int lost=due && scan.state==SCAN_OFF; if(lost)s.open=0; int16_t dbm=lost?NO_LEVEL:level(&s);
    if(s.open!=was_open){ was_open=s.open; since=now; }
    int hold=scan.state==SCAN_HOLD; u32 hz=scan.state!=SCAN_OFF?item_hz(scan.item):sp==SP_SWEEP?sp_at():free_tune?vfo_hz:rec_hz(cur_ch());
    int tx_now=radio_transmitting(); if(rev && scan.state==SCAN_OFF && !sp)hz=tx_hz();
    if(!tx_now && (page==SCAN || (page==RANGE && hold))){
        h.tag=page==SCAN?"SCAN":"RANGE"; h.info[0]=page==SCAN?scope<ZONE0?group_tag[scope]:"ZONE":0;
        if(hold){
            u32 c=ranging?SPARE:scan_found?found[scan.item].ch:item_ch[scan.item];
            int digital=c<SPARE && rec_type(c)==3;
            u32 q=now-scan.held_since; HitView v={h,hz,c<SPARE?chname(c):known(hz),0,dbm,clock(q/1000),0,{ranging||scan_found?"UP SKIP  # BLOCK":"0 TEMP  # BLOCK","MENU STAY",C_DIM,C_DIM},0,s.open,0,0};
            v.h.c=C_GR; v.h.info[1]="HOLD"; v.h.ic[1]=C_GR;
            v.h.info[2]=ranging?(range_am?"AM":range_wide?"FM":"NFM"):digital?"DMR":scan_found?(found[scan.item].am?"AM":found[scan.item].wide?"FM":"NFM"):MEM8(CH_REC(c)+0x19)==2?"FM":"NFM"; v.h.ic[2]=C_CY; if(scan.quiet){ u32 w=now-scan.quiet_since; v.next=num("next in ",w<scan.hang_ms?(scan.hang_ms-w+999)/1000:0," s"); }
            if(digital && dmr.slot){ if(MEM32(CH_REC(c)+8)!=hz)v.right=dmr.slot==2?"TS2":"TS1"; if(!v.next){ const Heard *q=last_call(); v.next=(q->known&6)!=2?0:who(q->from); if(!v.next && q->known&2)v.next=group(q->kind,q->to); } }
            if(!digital){ v.tone=sub_label(hz); v.af=s.open?fm_meter():0x8000; }else v.af=s.open?dmr_meter():0x8000;
            if(s.open && !v.tone && digital)v.dec_status=decoder_status();
            page_hit(&v);
        }else{
            /* of the channels looked at since the last picture the strongest one, with its own level: nothing strong passes by unseen, and what was visited in vain says so */
            u32 nf=found_now(),i=looking && seen<scan.count?seen:scan.item; char *p=room(); add(dec(add(dec(p,i+1u,0),"/"),scan.count,0),""); h.info[1]=p; h.ic[1]=C_CY;
            /* a call kept out by the choice of what is heard says so */
            const char *n=scan_found?"FOUND":chname(item_ch[i]),*why=!quick_scan || !HAS(mute,i)?0:HAS(alien,i)?"NO DMR":rec_type(item_ch[i])==3 && dmr_rx!=RX_ALL?rx_name[dmr_rx]:"NO VOICE"; ScanView v={h,item_hz(i),n,why?why:rate?beside(n,num("",rate," ch/s"),num("",rate,"/s"),148):0,i==seen?(int16_t)(seen_level/10):scan.dbm,(u16)nf,0,{"MENU STAY","EXIT STOP",C_DIM,C_DIM}}; seen=NOBODY; on_page=(u16)i;
            if(nf){ char *q=room(); add(add(q,"last "),mhz(found[last_found].hz,3)); v.last=q; }
            page_scan(&v);
        }
    }else if(!tx_now && page==RANGE){
        h.tag="RANGE"; h.info[0]=range_wide?"25K":"12.5K"; h.info[1]=learning?"LEARN":rate?num("",rate,"/s"):0; h.ic[1]=C_CY; { u32 nf=found_now(); h.info[2]=nf?num("",nf," FOUND"):0; } h.ic[2]=C_GR;
        int x=cursor<0?(int)column(scan.item):cursor; if(cursor>=0)hz=item_hz(plot.best[cursor]);
        RangeView v={h,hz,0,plot.real[x],(int16_t)(level_i?level_i*5-120:sw.above?height(sw.above):NO_LEVEL),plot.levels,falls,24,fall_top,(int16_t)x,{mhz(from_hz,3),mhz(to_hz,3),C_DIM,C_DIM}}; page_range(&v);
    }else if(tx_now || page==HOME){
        u32 c=cur_ch(),rec=rec_now(); int t=free_tune?VFO[2]:rec_type(c),wide=MEM8(rec+0x19)==2;
        if(t==3 && !lost && !sp && !radio_transmitting())remember_call(s.open);
        int recent=!s.open && last_rx.known;
        h.tag=free_tune?"VFO":scope<ZONE0?group_tag[scope]:"ZONE"; if(rev){ h.tag="REV"; h.c=C_CY; } h.info[0]=t==1?(free_tune && vfo_am?"AM":"FM"):t==2?"PDT":"DMR";
        if(t==1){ h.info[1]=wide?"25K":"12.5K";
            if(free_tune && vfo_am && afc_on && s.open && (rf_shifted>=100 || rf_shifted<=-100)){
                int a=rf_shifted<0?-rf_shifted:rf_shifted; char *q=room(),*p=q; *p++=rf_shifted<0?'-':'+'; p=dec(p,(u32)a/1000,0); *p++='.'; *p++=(char)('0'+((a%1000+50)/100%10)); *p++='k'; *p=0;
                h.info[1]=q; h.ic[1]=C_GR;
            }
            if(monitoring())h.ic[2]=C_GR; h.info[2]=monitoring()?"MON":squelch==255?"SQ":num("SQ ",squelch,""); }
        else{
            /* what the channel has, dim while it does not decide what is heard; during a call what is on the air, inverse where that is something else */
            const Heard *q=recent?&last_rx:last_call(); int own=MEM8(rec+0x10),cc=(recent || s.open) && q->known&2?q->cc:own,ts=MEM8(rec+0x11)==2?2:1,on=recent?held_slot:s.open && dmr.slot?dmr.slot:ts;
            h.info[1]=direct(rec)?"DIRECT":!recent && !s.open && dmr_rx==RX_ALL?"TS1+2":on==2?"TS2":"TS1"; h.ic[1]=s.open || dmr_rx!=RX_ALL?C_CY:C_DIM; if(on!=ts && !direct(rec) && !free_tune){ h.inv=2; h.ic[1]=C_OR; }
            h.info[2]=free_tune && !recent && !s.open && cc_hz!=hz?0:num("CC",(u32)cc,""); h.ic[2]=s.open || dmr_rx==RX_OWN?C_CY:C_DIM; if(cc!=own && !free_tune){ h.inv|=4; h.ic[2]=C_OR; }
        }
        /* Leave space for the lightning bolt and 100% on crowded DMR headers. */
        if(h.volume && t==3 && h.info[2] && (h.charge || (!free_tune && direct(rec)))){
            if(direct(rec))h.info[1]="DIR";
            else if(!recent && !s.open && dmr_rx==RX_ALL)h.info[1]="1+2";
        }
        const char *tx=tx_state!=TX_FAULT?power_name(tx_power()):"TX NOT SAFE"; u16 txc=tx_state==TX_FAULT || tx_power()==P_MAX?C_RD:C_DIM;
#ifdef OWN_TX
        if(tx_state!=TX_FAULT && amp_i()<2)tx=amp_s[amp_i()];                 /* so nobody looks for power that cannot be there */
#endif
        if(radio_transmitting()){ u32 to=radio_sending_to(),n=radio_sent_for(); char *s=room(),*p=dec(s,n/60,1); *p++=':'; dec(p,n%60,2);
            TxView v={h,MEM32(MB+0x110),to?group(to>>24?3:0,to&0xffffff):free_tune?"VFO":chname(c),tx,(int16_t)radio_voice(),radio_calling()?"CALLING":s,radio_calling()?"REPEATER":v_mic(radio_voice()),{0,0,C_DIM,C_DIM}}; v.h.tag="TX"; v.h.c=C_RD;
#ifdef OWN_TX
            extern u16 tx_sub;
            extern u8 tx_sub_kind;
            if(rec_tx_session){v.foot.r=num("TX PLAY ",rec_tx_slot+1,"");v.foot.rc=C_OR;}
            if(t==1 && !mic_try){
                u32 kind=tx_sub_kind==2?1:tx_sub_kind==1?2:tx_sub_kind==129?3:0;
                v.foot.l=tx_label((kind<<14)|tx_sub); v.foot.lc=C_OR;
            }
#endif
            if(mic_try){ v.h.tag="MIC"; v.name="MIC TEST"; v.right="NO TX"; v.time=num("VOICE -",mic_db(mic_best,1),""); v.limit=num("PEAK -",mic_db(mic_high,0),""); } page_tx(&v); }
        else{
            HomeView v={h,hz,s.open,free_tune?(t==3?rx_name[dmr_rx]:"FREE TUNING"):chname(c),0,dbm,{0,0,C_OR,C_FG},trace,trace_head,{scope_name(scope),tx,C_DIM,txc},0,t==1?sub_label(hz):0,s.open?t==3?dmr_meter():t==1?fm_meter():0x8000:0x8000,0};
            if(t==1 && rf_am && (s.open || rf_shifted)){ int df=rf_shifted; u32 a=(u32)(df<0?-df:df),k=(a+50u)/100u; char *p=room(); char *e=add(p,"AM AFC "); if(k){ *e++=df<0?'-':'+'; } e=dec(e,k/10u,0); *e++='.'; e=dec(e,k%10u,0); add(e," kHz"); v.tone=p; }
            else if(t==1 && !v.tone && !s.open && time_now()>=0)v.tone=time_text();
            if(free_tune){ u32 k=first_channel(hz,t); if(k<SPARE)v.name=chname(k); v.foot.l="EXIT CHANNELS"; if(tx_state!=TX_FAULT)v.foot.r=t==3?"SIDE2+* FM":in_band(hz,3)?"SIDE2+* DMR":0; }
            v.right=untuned?"NOT TUNED":s.open?clock((now-since)/1000):free_tune?beside(v.name,step_text("STEP ",step_i),step_text("",step_i),148):num("CH ",c+1,"");
            if(bench){v.tone=0;v.name=bench==1?"PTT READY":"RELEASE PTT";v.right=power_name(tx_power());v.foot.l=mhz(tx_hz(),4);v.foot.r="EXIT";v.foot.lc=C_RD;}
            if(t==3 && !bench){
                if(s.open && !untuned)v.dec_status=decoder_status();
                const Heard *q=recent?&last_rx:last_call(); u32 g=dmr_contact();
                if(recent || (s.open && (q->known&6)==2)){
                    if(!free_tune)v.foot.l=v.name;
                    const char *n=who(q->from); v.name=n?n:num("",q->from,"");
                    v.panel.l=q->kind==3 || q->to==0xffffff?group(q->kind,q->to):num("TG ",q->to,"");
                    if(n)v.panel.r=beside(v.panel.l,num("",q->from,""),0,146);
                    v.inv=s.open && !dmr_known(q);
                    if(recent)v.right="LAST";
                }
                else if(free_tune && !s.open && !s.sync && origin.tries>1 && !origin.known){ v.panel.l="NOT DMR?"; v.panel.r="TRY FM"; }      /* a strong signal, and neither kind of frames in it */
                else{ v.panel.l=s.open?"VOICE":free_tune?"LISTENING":g?num("TG ",g,""):"NO GROUP"; v.panel.r=free_tune && v.name==rx_name[dmr_rx]?s.open || time_now()<0?0:time_text():rx_name[dmr_rx]; }
                if(!s.open)v.panel.lc=v.panel.rc=C_DIM; if(!s.open && dmr_rx==RX_OWN && !(q->known&2))v.panel.lc=C_CY;
                if(s.open && q->crypt)v.foot.l=cipher(q->crypt,q->key); else if(s.open && dmr.slot && slots_voice(&dmr,3-dmr.slot))v.foot.l=dmr.slot==2?"TS1 BUSY":"TS2 BUSY";
            }
#ifdef OWN_TX
            const char *css_tx=tx_label(app_send_tone());
            if(css_tx && !bench){v.foot.l=css_tx;v.foot.lc=C_OR;}
            /* Resolve after VFO hints and bench labels. Never mask a fault. */
            if(tx_state==TX_FAULT){ v.foot.r="TX NOT SAFE"; v.foot.rc=C_RD; }
            else if((free_tune || nchan) && !app_may_send()){ v.foot.r="TX OFF"; v.foot.rc=C_OR; }
            else if(rec_tx_arm && !rec_parrot_tx && !bench){v.foot.r=num("TX PLAY ",rec_tx_slot+1,"");v.foot.rc=C_OR;}
            else if(amp_i()<2){ v.foot.r=amp_s[amp_i()]; v.foot.rc=amp_i()?C_OR:C_DIM; }
#endif
            u32 delay=shift_status;
            if(delay && page==HOME && !tx_now){
                unsigned mode=delay&3;
                v.foot.l=num(mode==1?"PAUSE ":mode==2?"PLAY ":"2x ",(delay>>8)*15,delay&4?"ms !":"ms");
                v.foot.lc=delay&4?C_RD:mode==1?C_YE:C_CY;
            }
            /* Keep sampling the trace so OFF can restore it immediately. */
            int link_panel=page==HOME && !bench && (arts_on || arts_send) && arts_channel==arts_key();
            if(link_panel){ v.trace=0; v.tone=0; }
            page_home(&v);
            if(link_panel){
                unsigned state=!arts.active || due || untuned || monitoring() || rev?0:
                    !arts_on?4:!arts.heard?1:arts.lost?3:2;
                page_arts(arts_on+2u*arts_send,arts_fast?25:55,state,
                    state==3?(arts.long_outage?360000000u:now-arts.last_loss_alert):now-arts.last_rx);
                page_arts_status(arts_pause(),arts_pixels(now));
            }
        }
    }else if(page==ENTRY){
        static const char *const w[]={"VFO","FROM","TO","RECEIVE","TRANSMIT","VFO TX"}; static const char *const m[]={"# FM 12.5K","# FM 25K","# AM","# DMR"}; h.tag=w[entry_for]; h.info[0]=entry_mode==3?"DMR":entry_mode==2?"AM":"FM"; h.info[1]=entry_mode>=2?0:entry_mode?"25K":"12.5K";
        const char *a=step_text("* STEP ",entry_step);
        EntryView v={h,typed,{bad_entry?"OUT OF RANGE":"60 - 960 MHz",0,bad_entry?C_RD:C_CY,C_FG},{entry_for?0:a,entry_for?0:m[entry_mode],C_FG,C_FG},{"MENU OK",ntyped?"EXIT CLEAR":"EXIT BACK",C_DIM,C_DIM}}; page_entry(&v);
    }else if(page==MENU){
        static const char *const n[TILES]={"ZONES","SCAN","RANGE","VFO","FOUND","LIST","RADIO","SCREEN","KEYS","INFO","SMS","CALLS","SCOPE","RX AGC","AUDIO","RECORD","SAT RX","LAB"};
        int p=sel_menu/9;
        h.tag="MENU"; h.info[1]="0 Zone"; h.info[0]=p?"# Back":"#9 Lab";
        h.ic[0]=C_CY; h.info[2]=p?"2/2":"1/2";
        page_menu(&h,n+9*p,sel_menu-9*p);
        page_scroll(p,1,TILES/9,110);
        if(p){
            static const u8 bars[]={2,4,8,5,3,6,2};
            for(int j=0;j<7;j++)rect(BOX(134+3*j,102-bars[j],2,bars[j]),sel_menu==17?C_BG:C_CY);
        }
    }else if(page==VALUE){
        int v=squelch==255?4:squelch; Pair f={"MENU OK","EXIT BACK",C_DIM,C_DIM};
        if(value_for==2){
            extern u8 lna_mode; int near_=lna_mode==2,lo=near_?-100:-125,step=near_?6:5,b=hunt_db==NO_LEVEL?-1:(hunt_db-lo)/step; if(b>15)b=15;
            char *t=room(); if(hunt_top==NO_LEVEL)add(t,"TOP --"); else dec(add(t,"TOP -"),(u32)-hunt_top,1); f.l=near_?"* AMP ON":"* AMP OFF"; f.r="# NEW TOP";
            h.tag="HUNT"; h.info[1]=hunt_audio?"1 BEEP ON":"1 BEEP OFF"; h.ic[1]=hunt_audio?C_YE:C_DIM; h.info[0]=near_?"-30 dB":"dBm"; page_value(&h,hunt_db==NO_LEVEL?"--":num("-",(u32)-hunt_db,""),b,16,mhz(rev?tx_hz():free_tune?vfo_hz:rec_hz(cur_ch()),3),t,&f);
        }else if(value_for){ h.tag="SCREEN"; h.info[0]="BRIGHTNESS"; page_value(&h,num("",bright,""),bright-1,6,"dark","bright",&f); }
        else{ h.tag="RADIO"; h.info[0]="SQUELCH"; page_value(&h,num("",(u32)v,""),v,10,"open","tight",&f); }
    }else if(page==SPECTRUM){
        sp_draw(h,dbm);
    }else if(page==PLAIN){
        u32 c=sms_count>8?8:sms_count; h.tag="SMS"; if(sms_at>=c)sms_at=0;
        if(!c){ Pair f={"MENU WRITE","EXIT BACK",C_DIM,C_DIM}; page_message(&h,"NO MESSAGES",0,"DMR text is kept until switched off","",&f); }
        else{
            char body[330]; u32 i=(sms_count-1-sms_at)&7,t=(now-sms_when[i])/1000; const SmsText *o=&sms_box[i]; sms_plain(o->text,o->length,body,(int)sizeof body);
            char *a=room(); add(dec(add(dec(a,sms_at+1u,0),"/"),c,0),""); h.info[0]=a; const char *g=group(o->group?0:3,o->to); char *q=room(); add(add(q,g),o->slot==2?"  TS2":"  TS1");
            Pair f={"MENU WRITE","EXIT BACK",C_DIM,C_DIM}; page_message(&h,person(o->from),t<60?num("",t," s"):t<3600?num("",t/60," min"):num("",t/3600," h"),q,body,&f);
            page_scroll(sms_at,1,c,98);
        }
    }else if(page==CALL && fm_log){
        const FmCall *a=&analog[sel];
        h.tag="FM"; h.info[0]=num("",sel+1,"");
        u32 age=(now-a->when)/1000;
        Row r[3]={blank,blank,blank};
        r[0].l=a->code?sub_text(a->code):"NO TONE"; r[0].lc=C_CY;
        r[1].l="Peak"; r[1].r=a->peak?num("-",a->peak," dBm"):"--";
        r[2].l=age<60?num("",age," s ago"):age<3600?num("",age/60," min ago"):num("",age/3600," h ago");
        InfoView v={h,mhz(a->hz,3),0,0,r,3,{"MENU VFO","EXIT BACK",C_DIM,C_DIM}};page_info(&v);
    }else if(page==CALL){
        const Call *q=&calls[sel]; u32 t=(now-q->when)/1000; char *a=room(); add(dec(add(dec(add(a,"TS"),q->slot,0),"  CC"),q->cc,0),"");
        const char *g=group(q->kind,q->to),*c=cipher(q->crypt,q->key); if(!both(g,a,144))g=num(q->kind==3?"P ":"TG ",q->to,"");
        Row r[3]={{g,0,a,C_CY,C_DIM,0,-1},{mhz(q->hz,3),0,c,C_FG,C_OR,0,-1},{num("ID ",q->from,""),0,t<60?num("",t," s ago"):t<3600?num("",t/60," min ago"):num("",t/3600," h ago"),C_FG,C_DIM,0,-1}};
        h.tag=q->kind==3?"PRIVATE":q->to==0xffffff?"ALL CALL":"GROUP"; h.info[0]=q->ch<SPARE?chname(q->ch):"VFO"; InfoView v={h,caps(person(q->from)),0,0,r,3,{"MENU GO THERE","EXIT BACK",C_DIM,C_DIM}}; page_info(&v);
    }else if(page==WRITE){
        static const char *const set[]={"ABC","abc","\200\201\202","\240\241\242","123"}; unsigned k; const char *g=write_group(&wr_t,&k); char *q=room(),*u=room(); (void)k;
        h.tag="WRITE"; h.info[0]=set[wr_t.set]; h.ic[0]=C_CY; add(dec(add(dec(q,wr_t.len,0),"/"),WRITE_MAX,0),""); add(add(add(u,"# "),set[(wr_t.set+1)%WR_SETS]),"   * number");
        if(wr_dial){ char *a=room(); add(dec(add(a,wr_one?"PRIVATE ":"TG "),wr_to,0),"_"); if(!wr_to)add(add(a,wr_one?"PRIVATE ":"TG "),"_"); Pair p={"MENU OK",wr_to?"EXIT DELETE":"EXIT BACK",C_DIM,C_DIM}; page_write(&h,a,q,"to whom: number, # group/person",wr_t.s,&p); }
        else{ Pair f={"MENU SEND",wr_t.len?"EXIT DELETE":"EXIT BACK",C_DIM,C_DIM}; page_write(&h,wr_one?person(wr_to):group(0,wr_to),q,*g?g:u,wr_t.s,&f); wr_contacts(0,1); }
    }else if(page==NAME){
        static const char *const set[]={"ABC","abc","123"},*const next[]={"# abc","# 123","# ABC"}; unsigned k; const char *g=text_group(&name_t,&k); char *q=room();
        h.tag=name_for==NAME_ZONE?"ZONE":"NAME"; h.info[0]=set[name_t.set]; h.ic[0]=C_CY; add(dec(add(dec(q,name_t.len,0),"/"),name_t.max,0),""); h.info[1]=q; h.ic[1]=C_DIM;
        TextView v={h,name_t.s,name_t.cur,(uint8_t)k,g,{"* -     0 SPACE",next[name_t.set],C_CY,C_CY},{"MENU OK",name_t.len?"EXIT DELETE":"EXIT BACK",C_DIM,C_DIM}}; page_text(&v);
    }else if(page==RADIO_LAB){
#ifdef RL_LAST
        if(rl.tab==RL_LOG && rl.count){
            RLCall *a=rl_event(&rl,rl.offset);
            if(a->audio && !last_matches(a->audio-1u,a->event,a->hz))a->audio=0;
        }
#endif
        if(rl.tab==RL_MAP && duo.state && duo.count>1 && !inspector){
            int live=duo.state==SCAN_HOLD && !duo.quiet;
            /* Highlight the confirmed call, never the channel currently probed. */
            unsigned side=visits[0].side;
            unsigned k=pair_row[side];
            extern u8 rf_wide;unsigned ch=rl.member[k],digital=live && s.dmr;
            h.tag=solo?(solo==1?"HOLD A":"HOLD B"):"A+B";
            h.c=live?C_GR:C_OR;
            h.info[0]=duo.mixed==2?"FAST":duo.mixed?"SMART":"FIXED";
            h.ic[0]=C_CY;
            h.info[1]=live?(digital?"DMR":rf_wide?"FM":"NFM"):0;
            HomeView v={.h=h,.open=live,.trace=trace,.trace_head=trace_head,
                .dbm=live?dbm:NO_LEVEL,.af=live?(digital?dmr_meter():fm_meter()):0,
                .foot={visit_count?(visits[0].side?(live?"# GO B":"# LAST B"):(live?"# GO A":"# LAST A")):solo?watch_hint():"2/8 HOLD  0 INFO",dual_rows?"* INFO":"* GRAPH",C_DIM,C_CY}};
            if(visit_count && pair_sub){v.foot.r=sub_text(pair_sub);v.foot.rc=h.c;}
            if(!dual_rows)v.trace=0;
            DualLabel labels[2];
            for(unsigned i=0;i<2;i++){
                const PairCall *c=&last_pair[i];
                const char *dest=!c->to?0:c->kind==3?"PRIVATE":c->to==0xffffff?"ALL CALL":num("TG",c->to,"");
                labels[i].dest=dest;
                labels[i].mode=c->mode==3?"DMR":c->mode==2?"FM":c->mode?"NFM":duo.count==4?"AUTO":"FIX";
            }
            if(visit_count && !dual_rows){
                const PairCall *c=&last_pair[side];
                v.name=c->mode==3?(labels[side].dest?labels[side].dest:"DMR"):chname(ch);
                v.right=live?clock((now-duo.held_since)/1000):c->from?person(c->from):0;
            }
            page_dual(&v,rl_freq(&rl,pair_row[0]),rl_freq(&rl,pair_row[1]),pair_row,visit_count?side+1:0,labels);
        }else rl_draw(&rl);
    }else if(page==INFO){
        Row r[3]={{"Aleonic",0,release_number,C_FG,C_DIM,0,-1},{"Channels",0,0,C_FG,C_DIM,0,-1},{"Runs from",0,FROM_CABLE?"cable":"flash",C_FG,C_DIM,0,-1}}; r[1].r=num("",MEM16(CPS+0x7348)," / 1024");
        u32 me=MEM32(0x82023fc8u)&0xffffffu;
        /* Last bounded sample, not a claim about IRQ delivery or RF. */
        extern volatile u32 clock_diag[8];
        u32 status=clock_diag[4];
        const char *check=status==1?"TCU OFF":status==2?"NO PERIOD":status==3?"TCU STILL":clock_diag[2]!=clock_diag[3]?"TCU TICK":"TCU --";
        h.tag="INFO"; InfoView v={h,me?num("DMR ",me,""):"NO DMR ID",num("",h.battery," %"),h.battery,r,3,{"0 Zone  1 Lab",check,C_DIM,status?C_RD:C_DIM}}; page_info(&v);
    }else if(own_dial){
        own_draw();
    }else if(page==CLIP && !clip_current()){
        Pair f={0,"EXIT BACK",C_DIM,C_DIM};
        editing=0; /* Do not leave an invisible Delete prompt behind. */
        h.tag="CLIP";
        page_message(&h,"CHANGED",0,"SELECT AGAIN","",&f);
    }else{
        static const char *const n[]={"ZONES","LIST","SCAN","","RANGE","","FOUND","RADIO","","SCREEN","","KEYS","QUICK","","CALLS","","","EDIT","","ZONES","RX AGC","","AUDIO","RECORD","RECORDINGS","CLIP"}; Row r[6]; u32 t=list_total(),k=0;
        if(first+6u>t)first=t>6?t-6:0;
        for(;k<6 && first+k<t;k++)r[k]=row(first+k);
        h.tag=page==CALLS && fm_log?"FM LOG":n[page-ZONES]; h.info[0]=page==LIST?scope_name(scope):page==SCANSET?scan_mix():page==RANGESET?"SETUP":page==RADIO||page==SCREEN||page==KEYS||page==FMAGC||page==TXAUDIO?0:page==QUICK?free_tune?mhz(vfo_hz,3):chname(cur_ch()):page==EDIT||page==MEMBERS?num(e_new?"NEW ":"CH ",e_ch+1u,""):num("",t,"");
        if(page==CLIP)h.info[0]=clip_name(clip_slot,1);
        if(page==CLIPS)h.info[0]=0;
        if(!t && (page==CALLS || page==FOUND)){ Pair f={0,"EXIT BACK",C_DIM,C_DIM}; page_message(&h,page==CALLS?"NO CALLS":"NOTHING FOUND",0,page==FOUND?"filled by RANGE":fm_log?"FM signals heard are listed here":"DMR calls heard are listed here","",&f); }
        else page_list(&h,r,(int)k,sel-first,first,(int)t);
        if(editing==DELETE_WINDOW)window("DELETE?","MENU YES     EXIT NO",0);
        else if(editing==TX_WINDOW){
            const char *value=tx_choice==REC_SLOTS?"OFF":tx_revision==rec_revision(tx_choice)?clip_name(tx_choice,1):"CHANGED";
            char *b=room();add(add(add(b,"<  "),value),"  >");window("TX REPLAY",b,0);
        }
        else if(editing && comp_panel()){
            extern void curve_draw(const Row*,int,int,int);
            int m=sel>=8;Row controls[5];
            for(int i=0;i<5;i++)controls[i]=row(i+8*m);
            curve_draw(controls,m,m?dmr_level:fm_level,sel-8*m);
        }
        else if(editing){ Row q=row(sel); if(editing==MODE_WINDOW)q.r=draft_seconds?"CHAIN":"LAST";else if(page==KEYS && sel==6)q.r=num("",draft_seconds*100," ms");else if(editing>=DEPTH_WINDOW)q.r=num("",draft_seconds," s"); char *b=room(); add(add(add(b,"<  "),q.r),"  >"); window(caps(q.l),b,0); }
        if(page==EDIT && e_ask)window(e_ask==ASK_DELETE?"DELETE?":"KEEP IT?","MENU YES     EXIT NO",0);
    }
    if(page==CALL)page_scroll(sel,1,log_count(),98);
    if(replay_left){
        ReplayTime t=replay_time();
        if(t.total)page_replay(t.current,t.more,t.total,t.chain);
    }
    if(note_visible())window(note.title,note.line,note.alarm);
    /* the same for a computer on the cable */
    const Heard *q=last_call(); u32 *w=app_live,st=scan.state,ch=st!=SCAN_OFF && !ranging?item_ch[scan.item]:free_tune?0xffff:cur_ch(),d=ch<SPARE?rec_type(ch)==3:st==SCAN_OFF && type_now()==3,on=d && s.open && (q->known&6)==2; const char *n=on?who(q->from):0;
    w[1]=hz; w[2]=ch|(u32)scope<<16; w[4]=(u16)dbm|(u32)h.battery<<16; w[8]=scan.item|(u32)scan.count<<16; w[9]=scan.passes;
    w[3]=page|(st==SCAN_OFF?0u:hold?2u:ranging?3u:1u)<<8|(d?3u:1u)<<16|(u32)((s.open!=0)|free_tune<<1|(monitoring()!=0)<<2|locked<<3|dark<<4|(on && q->crypt>1?16<<q->crypt>>1:0))<<24;
    w[5]=on?q->from:0; w[6]=on?q->to|(q->kind==3?0:1u<<31):0; w[7]=on?dmr.slot|(u32)q->cc<<8|(q->crypt?(u32)q->alg<<16|(u32)q->key<<24:0):0; for(int i=0;i<16;i++)((char*)(w+11))[i]=n && *n?*n++:0;
}
void app_link(int what){
    if(what==LINK_WRITE){ lines("PC","NEW CHANNELS","Night has to store them.","It starts now, then","send once more.",(Pair){"RESTARTING","",C_OR,C_DIM}); return; }
    static const char *const big[]={0,"READING","DONE","STOPPED"}; u32 p=what==LINK_DONE?100:link_percent(); nbuf=0;
    Row r[3]={blank,blank,blank}; r[0].l="Channels"; r[0].r=num("",MEM16(CPS+0x7348),""); r[1].l="Zones"; r[1].r=num("",nzones(),""); r[2].l=what==LINK_BROKEN?"The computer is silent":0;
    InfoView v={head("PC",C_CY),big[what],num("",p," %"),(u8)p,r,3,{"PROGRAMMING CABLE","",C_DIM,C_DIM}}; page_info(&v);
}
