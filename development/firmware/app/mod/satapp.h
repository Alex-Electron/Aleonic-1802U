/* Main loop only. Source must remain stable during validation and copy. */
static u8 sat_data[APP_SAT_CAPACITY];
static u32 sat_len,sat_epoch,sat_anchor;
/* UTC only for the current RAM plan. A new plan invalidates the old clock. */
int sat_clock(u32 utc,u32 fraction){
    if(page!=HOME || !sat_len || fraction>=1000 ||
       utc<sat_word(sat_data+4) || utc>=sat_word(sat_data+8))return 0;
    extern void wall_sync(u32,u32);wall_sync(utc,fraction);
    sat_epoch=utc;sat_anchor=millis()-fraction;
    return 1;
}
void sat_expire(void){
    if(sat_epoch && millis()-sat_anchor>=259200000u)sat_epoch=0;
}
static SatUI sat_ui;
static SatRx sat_rx;
static u8 sat_return, sat_wait_free;
int sat_tracking(void){return page==SAT_RX && sat_rx.tuned;}
extern int rf_sat_trim(u32);
int app_sat_plan(const u8 *p,u32 n){
    if(page==SAT_RX || n>sizeof sat_data)return 0;
    if(p ? sat_validate(p,n)<=0 : n!=0)return 0;
    for(u32 i=0;i<n;i++)sat_data[i]=p[i];
    for(u32 i=n;i<sat_len;i++)sat_data[i]=0;
    sat_epoch=0;sat_len=n;return 1;
}
static void sat_enter(void){
    if(due || rev || mon || (!nchan && !free_tune) || !radio_idle() ||
       rl.mode || survey_inhibit || sp || scan.state!=SCAN_OFF || bench)return;
    rec_parrot_abort();rl.active=0;
    su_open(&sat_ui,sat_data,sat_len);
    if(sat_epoch && sat_ui.mode==SU_DATE){
        u32 dt=(millis()-sat_anchor)/1000;
        if(dt<sat_ui.end-sat_epoch){
            sat_ui.utc=sat_epoch+dt;sat_ui.anchor=sat_anchor+dt*1000;
            sat_ui.mode=SU_SITE;
        }
    }
    sat_rx.tuned=sat_return=sat_wait_free=0;
    sat_rx.quiet_since=millis();
    page=SAT_RX;dirty=1;
}
static void sat_tick(void){
    static u32 draw;
    u32 hz=su_target(&sat_ui,now);
    if(sat_ui.armed && sat_ui.alert && !sat_ui.notified && !hz){
        unsigned aos=sat_word(sat_record(sat_data,sat_ui.index)+4);
        if(aos>sat_ui.utc && aos-sat_ui.utc<=sat_ui.alert*60u){
            sat_ui.notified=1;wake();sound_beep();dirty=1;
        }
    }
    if(now-draw>=500){draw=now;dirty=1;}
    if(due){sat_return=1;sat_ui.armed=0;}
    if(!radio_idle()){sat_wait_free=1;return;}
    Sense sense;radio_sense(&sense);
    int busy=sense.open || sense.voice || sense.sync;
    static u32 issued;
    if(sat_ui.record && hz && sat_rx.tuned && rf_hz==issued && sense.ready &&
       !sense.dmr && squelch && !sat_return){
        if(rl.active!=!!sense.open || (rl.active && now-rl.last>=150)){
            u32 before=rl.serial;
            if(rl.active || sense.open)
                rl_sample(&rl,now,issued,0xffff,&sense,0,0,0,1);
            if(!rl.active || rl.serial!=before)air_bind(rl.active?rl.serial:0,issued);
        }
    }else if(rl.active){air_bind(0,0);rl.active=0;}
    if(sat_return){
        if(busy)return;
        tune_due();
        if(due)return;
        sat_return=0;sat_rx.tuned=0;sat_rx.quiet_since=now;
    }else{
        /* Start the guard on observed release, even after a gap in polling.
           Restore at LOS or exit still uses the normal busy interlock. */
        int blocked=busy || (hz && !sense.ready);
        if(sat_wait_free)sat_rx.quiet_since=now;
        sat_wait_free=blocked;
        /* During an open analog pass avoid restarting the DSP and squelch.
           Never switch passes or change PLL coarse settings under speech. */

        if(busy && hz && sat_rx.tuned && sense.ready && !sense.sync &&
           rf_hz==issued && now-sat_rx.last>=1200 &&
           hz-issued+20000u<=40000u && hz-(issued+rf_shifted)+179u>358u){
            if(rf_sat_trim(hz)){sat_rx.last=now;sat_rx.tuned=hz;}
        }
        int action=sat_action(&sat_rx,now,hz,blocked);
        if(action==SAT_TUNE){
            /* tuned tracks the nominal grid. issued is valid only when tuned. */

            SatView v;
            u32 f=hz;
            if(sat_view(sat_record(sat_ui.plan,sat_ui.index),sat_ui.utc+1,&v)==1){
                u32 y=v.hz+v.delta;
                if(y-hz+160u<=320u && sat_band(y))f=y;
            }
            u32 actual=issued+rf_shifted;
            if(sat_rx.tuned && f-actual+179u<=358u){
                f=hz>actual?actual+180:actual-180;
                if(f-hz+160u>320u || !sat_band(f)){
                    sat_rx.tuned=hz;sat_rx.last=now;return;
                }
            }
            if(radio_tune(f,0,"SAT RX")){
                issued=f;sat_rx.tuned=hz;sat_rx.last=millis();
            }else{
                /* Even a failed listen may already have silenced RX. */
                sat_ui.armed=0;sat_return=due=1;
            }
            dirty=1;
        }else if(action==SAT_RESTORE){
            sat_return=due=dirty=1;return;
        }
    }
    if(sat_ui.mode==SU_LEAVE && !sat_rx.tuned && !sat_return){
        page=MENU;dirty=1;
    }
}
