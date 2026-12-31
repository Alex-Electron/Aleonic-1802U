/* One receiver. Never change the channel list or VFO to visit a map row. */
static u32 survey_at, survey_hz;
static u8 survey_next, survey_resume, extra, candidate, saved_row;
static u32 rejected, elapsed, sample_at, painted_at;
static void survey_back(void){
    air_bind(0,0);
    rl.active=rl.valid=0;
    if(duo.count==1)rl.row=saved_row;else rl.points=0;
    scan_stop(&duo);pair_set=pair_last=candidate=0;
    rl.mode=1;survey_at=now-100;sample_at=now;dirty=1;
}
/* Short probes only after a recent qualified tone on that leg.
   Plain squelch can also open on DMR before its first sync.
   No preference leaks across a new pair or the other channel. */
static u32 fm_recent[2];
/* FAST, adjacent direct channels only. One comparison per acquisition.
   Never interrupt a voice or bypass scan_step's acceptance checks. */
int radio_compare_ready(void);
static u32 compare_at;
static u8 compare_level,compare_plain;
/* slots_speech includes a fresh addressing header. A header may start
   the comparison. radio_compare_ready protects actual voice packets. */
static void compare_pair(const Sense *s){
    if(duo.count!=4 || duo.mixed!=2 || solo || duo.state!=SCAN_WAIT ||
       (duo.item&1) || !s->dmr || s->open){
        compare_level=0;return;
    }
    if(!scan_observable(&duo,s))return;
    if(compare_level && !radio_compare_ready()){compare_level=0;return;}
    u32 age=now-duo.t0;
    if(age<60 || age>1000)return;
    if(compare_level){
        /* Modem reports RSSI every 60 ms. Wait for fresh DMR evidence.
           Without a clear advantage, give the original channel priority. */
        /* For an unclassified carrier, leave the full DMR acquisition
           window on the stronger leg before allowing analogue audio. */
        if((s->sync || (compare_plain && s->carrier)) &&
           s->rssi>0 && s->rssi+12<=compare_level){
            compare_level=0;return;
        }
        if(age<90)return;
        compare_level=0;
    }else{
        if(s->rssi<48 || s->rssi>78 || now-compare_at<1100)return;
        if(s->sync){
            if(age>180)return;
        }else{
            /* Do not disturb early DMR headers, recently qualified CSS
               or an already identified digital signal in a sync gap. */
            if(age<210 || age>320 || smart_evidence!=1 || !s->carrier ||
               s->voice || fm_recent[duo.item>>1])return;
        }
        u32 a=rl_freq(&rl,pair_row[0]),b=rl_freq(&rl,pair_row[1]);
        u32 gap=a>b?a-b:b-a;
        if(gap<12500 || gap>50000 || !radio_compare_ready())return;
        compare_plain=!s->sync;compare_level=s->rssi;
        compare_at=now;
    }
    watch_mask();
    smart_evidence=0;
    scan_next(&duo,1);
}
static void survey_watch(int count){
    rl.active=rl.valid=0;
    last_pair[0]=last_pair[1]=(PairCall){0};
    fm_recent[0]=fm_recent[1]=0;
    for(int j=0;j<160;j++)trace[j]=NO_LEVEL;
    compare_at=now-1100;compare_level=0;
    solo=inspector=tuned_side=visit_count=visit_index=0;
    probe[0]=probe[1]=(struct Probe){0};
    duo=(Scan){.count=count,.stop=1,.hang_ms=count>1?240:1200};
    /* Four virtual visits, A digital / A analogue / B digital / B analogue.
       Skip the analogue pass until the digital probe sees a plain carrier. */
    smart_skip=10;smart_evidence=0;pair_last=0;
    if(count==4){duo.skip=&smart_skip;duo.mixed=1;}
    fast_end();survey_hz=0;survey_resume=1;rl.mode=2;
    scan_start(&duo,0,now);
}
static void survey_stop(void){
    air_record=0;air_bind(0,0);
    auto_rx=priority=zoom=0;pass_ms=0;
    pair_set=pair_last=0;scan_stop(&duo);
    if(!rl.mode)return;
    fast_end();
    rl.active=rl.valid=0;
    rl.mode=survey_resume=0;
    rl.fresh=rl.signal=0;
    survey_inhibit=1;
    survey_hz=0;
    want(free_tune);
}
static void survey_error(void){
    survey_stop();
    say_note("MAP STOPPED","RX unavailable",1,1500);
}
/* Keep position-to-record mapping even for duplicate frequencies. */
static int survey_load(unsigned bank){
    unsigned used=0;
    int changed=bank!=rl.bank;
    if(bank>=RL_ZONE){
        unsigned z=bank-RL_ZONE;
        if(z>=nzones())return 0;
        for(unsigned j=0;j<ZONE_COUNT(z) && j<ZONE_MAX;j++){
            unsigned c=ZONE_CH(z,j);
            if(c>=SPARE || !rec_type(c))continue;
            unsigned hz=rec_hz(c);
            if(!hz || hz>960000000u)continue;
            if(rl.member[used]!=c || rl.channels[used]!=hz)changed=1;
            rl.member[used]=c;rl.channels[used++]=hz;
        }
        if(!used)return 0;
    }
    if(!changed && rl.used==used)return 1;
    rl.used=used;rl.bank=bank;
    for(int i=0;i<RL_CAP;i++)rl.stats[i]=(struct ZoneStat){0};
    rl.row=rl.rank=rl.points=rl.probe=0;
    rl.fresh=rl.signal=rl.recent=0;
    rl.peak_row=-3;rl.last_peak=0;
    for(int i=0;i<RL_CAP;i++)for(int j=0;j<60;j++)rl.bin[i][j]=(RLBucket){0};
    return 1;
}
static inline __attribute__((always_inline)) void survey_zone(int dir){
    unsigned count=RL_ZONE+nzones(),bank=rl.bank;
    do{bank=(bank+count+dir)%count;}while(!survey_load(bank));
    rl.row=0;
}
static void survey_listen(void){
    unsigned i=rl.row,hz=rl_freq(&rl,i);
    int c=rl.bank>=RL_ZONE && i<rl.used?rl.member[i]:-1;
    rl.listen_db=0;
    fast_end();survey_hz=0;
    if(duo.state && duo.count==4){
        int digital=!(duo.item&1);
        if(c<0 || !hz || rec_hz(c)!=hz){survey_error();return;}
        /* Prefer the selected record, then a same-frequency companion in
           the same zone. Distinct slots and tones remain separate records. */
        if((rec_type(c)==3)!=digital){
            c=-1;
            for(int j=0;j<rl.used;j++)if(rl.channels[j]==hz &&
               (rec_type(rl.member[j])==3)==digital){c=rl.member[j];break;}
        }
        smart_mode=digital?3:c>=0 && MEM8(CH_REC(c)+25)==2?2:1;
        if(!(c>=0?radio_channel(c):digital?radio_direct_rx(hz):radio_tune(hz,0,0)))survey_error();
        return;
    }
    if(!hz || (rl.bank>=RL_ZONE && i<RL_CAP && (c<0 || rec_hz(c)!=hz)) ||
       !(c>=0?radio_channel(c):radio_tune(hz,rl.bank>0 && rl.bank<RL_ZONE && i<RL_CAP,0)))survey_error();
}
static void survey_key(u32 k,int n,int d){
    if(k==K_EXIT){survey_stop();rl_key(&rl,0,0,1,0);return;}
    if(n==3 || n==9){
        survey_stop();survey_zone(n==3?1:-1);return;
    }
    if(duo.state){
        if(duo.count>1 && !inspector && k==K_STAR){dual_rows^=1;dirty=1;return;}
        if(duo.count>1 && n==0){inspector=!inspector;dirty=1;return;}
        if(duo.count>1 && d){
            if(inspector!=2)visit_index=0;
            else if(d<0 && visit_index+1<visit_count)visit_index++;
            else if(d>0 && visit_index)visit_index--;
            inspector=2;dirty=1;return;
        }
        /* Only a confirmed call can select a channel, never the transient probe. */
        int go= !inspector && k==K_HASH;
        if((inspector==2 || go) && duo.count>1){
            if((go || k==K_MENU) && visit_count){
                const struct Visit *v=&visits[go?0:visit_index];
                rl.row=pair_row[v->side];
                if(rl_freq(&rl,rl.row)!=v->hz){survey_error();return;}
                if(go){
                    unsigned c=rl.member[rl.row];
                    if(rl.row>=rl.used || c>=SPARE || rec_hz(c)!=v->hz){survey_error();return;}
                    if((rec_type(c)==3)==v->digital && MEM32(CH_REC(c)+8)==v->hz){
                        survey_stop();page=HOME;open_ch(c);
                        return;
                    }
                    /* No matching simplex profile. Stay in the RX-only listener. */
                    say_note("LISTEN ONLY","Check mode / TX",0,1600);
                }
                /* Use the original fixed record or the exact AUTO leg. */
                duo.item=2*v->side+!v->digital;
                survey_listen();
                scan_stop(&duo);inspector=solo=0;dirty=1;
            }
            return;
        }
        if(duo.count>1 && (n==2 || n==8)){
            compare_level=0;
            u8 side=n==2?1:2;
            solo=solo==side?0:side;
            solo_at=now;dirty=1;
            watch_mask();
            if(solo && 1+(duo.count==4?duo.item/2:duo.item)!=solo){
                smart_evidence=0;scan_next(&duo,1);
            }
            return;
        }
        if(duo.count==4 && n==5){
            /* Do not interrupt a call or re-tune the current channel. */
            duo.mixed=duo.mixed==2?1:2;dirty=1;return;
        }
        if(duo.count>1 && n==7){
            survey_watch(duo.count==2?4:2);dirty=1;return;
        }
        if(duo.count>1 && n==6){
            compare_level=0;solo=0;watch_mask();smart_evidence=0;
            scan_next(&duo,1);dirty=1;return;
        }
        if(n==4 || n==1 || (duo.count==1 && n==7)){
            if(n==7){auto_rx=0;rl.history_bars=0;}
            survey_back();
        }else if(k==K_MENU)survey_stop();
        return;
    }
    if(n==4 && rl.mode==1 && rl.bank>=RL_ZONE && rl.row<rl.used){
        if(!pair_set){zone_water()->show=0;pair_set=1;pair_row[0]=rl.row;return;}
        pair_set=0;
        if(pair_row[0]==rl.row)return;
        pair_row[1]=rl.row;
        survey_watch(2);
        return;
    }
    if(rl.mode==1){
        if(n==7){auto_rx^=1;rl.history_bars=auto_rx?3:0;candidate=0;rejected=0;return;}
        if(n==6){priority=priority==rl.row+1?0:rl.row+1;extra=0;return;}
        if(k==K_HASH || k==K_STAR){
            int z=zoom?zoom:rl_width(&rl);
            z=k==K_HASH?(z+1)/2:z*2;
            zoom=z>=rl_width(&rl)?0:z;
            return;
        }
    }
    if(n==5 && rl.mode==1){zone_water()->show^=1;return;}
    if(n==2 && rl.mode==1 && zone_water()->show){
        water_shift=(water_shift+1)&3;
        return;
    }
    if(n==8 && rl.mode==1)zone_water()->show=0;
    if(n==2 && rl.mode==1){if(rl.history_bars==3)rl.history_bars=0;else{rl.history_bars=3;auto_rx=1;}return;}
    if(n==8 && rl.mode==1){
        rl.history_bars=rl.history_bars==2?1:rl.history_bars==1?0:2;
        return;
    }
    if(n==0 && rl.mode==1){
        /* Prefer strongest live busy row. Only use recency to break ties.
           The held LAST trace can outlive a call and must never retune RX. */
        unsigned i=rl.probe,nch=rl_width(&rl);
        int best=-1;
        for(unsigned j=0;j<nch;j++,i=(i+nch-1)%nch){
            if(((rl.signal & rl.fresh)>>i & 1u) &&
               (best<0 || rl.dbm[i]>rl.dbm[best]))best=(int)i;
        }
        if(best>=0){if(best!=rl.row)rl.points=0;rl.row=best;n=1;}
        if(!n){say_note("NO BUSY CHANNEL","Survey running",0,800);return;}
    }
    if(n==1 || k==K_MENU){
        if(!rl.mode && (scan.state!=SCAN_OFF || sp))return;
        if(rl.mode==2 && n==1 && rl.row<RL_CAP){
            if(!survey_resume){
                survey_next=0;rl.fresh=rl.signal=rl.recent=0;rl.points=0;rl.peak_row=-3;rl.last_peak=0;
            }
            survey_resume=1;rl.mode=1;survey_at=now-100;sample_at=now;candidate=0;return;
        }
        if(rl.mode && (k==K_MENU || rl.mode==2)){survey_stop();return;}
        if(rec_auto){say_note("MAP BUSY","Turn Auto rec OFF",0,1600);return;}
        if(survey_inhibit==1 || due || untuned || rev || mon || bench || rec_manual ||
           rec_play_spk || rec_tx_arm || replay_left || shift_status || (!free_tune && !nchan)
#ifdef RL_LAST
           || rl.saving
#endif
        ){say_note("MAP BUSY","Check RX / recorder",0,1600);return;}
        if(n==1 && !rl_freq(&rl,rl.row))return;
        survey_inhibit=pair_set=0;
        rl.active=rl.valid=0;
        rl_track(&rl.history,now,0,0,0,0,0);
        arts_reset();
#ifdef RL_LAST
        last_observe(0,on_hz,3);
#endif
        if(!rl.mode){
            ZoneWater *w=zone_water();
            w->show=w->count=w->next=w->sweeps=0;w->held_floor=w->floor=-106;
            for(int j=0;j<RL_CAP;j++)w->peak[j]=0;
            sample_at=painted_at=now;
            rejected=elapsed=candidate=extra=0;
        }
        survey_resume=rl.mode==1;
        rl.mode=n==1?2:1;
        if(n==1)survey_listen();
        else{rl.peak_row=-3;rl.last_peak=0;rl.history_bars=3;auto_rx=1;rl.points=0;rl.recent=0;survey_next=0;survey_at=now-100;rl.fresh=rl.signal=0;}
        return;
    }
    if(d){
        rl.points=0;
        do{rl.row=rl_move(rl.row,d>0?-1:1,RL_ROWS);}
        while(((rl.mode==1 || survey_resume) && rl.row>=RL_CAP) || (!rl_freq(&rl,rl.row) && (rl.mode || rl.row<RL_CAP)));
        if(rl.mode==2)survey_listen();
    }else if(k==K_STAR || k==K_HASH)rl_key(&rl,0,0,0,k==K_HASH?1:-1);
}
static int strongest(u32 skip,int quick){
    int best=-1000,second=-1000,row=-1;
    for(int j=0;j<rl_width(&rl);j++)if((rl.fresh&~skip)>>j&1){
        int d=rl.dbm[j];
        if(d>best){second=best;best=d;row=j;}
        else if(d>second)second=d;
    }
    if(row<0 || !(rl.signal>>row&1))return -1;
    if(quick && (best < -60 || best-second < 20))return -1;
    return best-second<6?-2:row;
}
/* Robust to one strong station. Short lists cannot estimate a common floor. */
static void survey_noise(ZoneWater *w){
    int n=rl_width(&rl);
    if(n<4)return;
    int16_t a[RL_CAP];
    for(int j=0;j<n;j++){
        int i=j,v=rl.dbm[j];
        while(i && a[i-1]>v){a[i]=a[i-1];i--;}
        a[i]=v;
    }
    int f=a[(n-1)/2];
    f=f<-106?-106:f>-75?-75:f;
    w->floor=w->count || w->sweeps?(3*w->floor+f-2)/4:f;
    if(!level_i){
        for(int j=0;j<n;j++)if(rl.dbm[j]<w->floor+11)rl.signal&=~(1u<<j);
    }
}
static void survey_tick(void){
    if(duo.state){
        Sense s={0};radio_sense(&s);
        if(solo && now-solo_at>=30000u){solo=0;watch_mask();dirty=1;}
        inspect_sample(&s,now);
        /* A short sync gap while joining a voice call must not advance
           the scanner before the decoder has had its acquisition time. */
        if(s.dmr && s.voice && !s.sync && now-duo.t0<900)s.carrier=1;
        if(duo.count==4 && !(duo.item&1) && s.ready && s.dmr){
            /* Latch digital evidence even when CC/slot/group filters reject
               it or sync drops. Never reinterpret that call as open FM. */
            if(s.sync || s.voice || s.open)smart_evidence=2;
            else if(smart_evidence!=2)smart_evidence=!!s.carrier;
            /* An expired carrier must not authorize an FM probe when the
               DMR dwell ends. Digital evidence stays latched across gaps. */
            if(smart_evidence==1)smart_skip&=~(2u<<duo.item);
            else smart_skip|=2u<<duo.item;
        }
        compare_pair(&s);
        u8 policy=duo.mixed;
        if(duo.count==4){
            u32 *stamp=&fm_recent[duo.item>>1];
            if(!(duo.item&1) && smart_evidence==2)*stamp=0;
            if(*stamp && now-*stamp>30000u)*stamp=0;
            if(!*stamp)duo.mixed=1;
        }
        int was_quiet=duo.quiet;
        int a=scan_step(&duo,&s,now);
        if(duo.count>1 && was_quiet!=duo.quiet)dirty=1;
        duo.mixed=policy;
        /* A sweep peak only nominates a frequency. Log actual receiver
           holds, never probe RSSI, A/B visits, pin previews or stale CSS. */
        if(duo.count==1 && duo.state==SCAN_HOLD && !duo.quiet &&
           rl.row<rl_width(&rl) && rf_hz==rl_freq(&rl,rl.row) &&
           (!rl.active || now-rl.last>=150 ||
            (!s.dmr && rx_sub[1]==rf_hz && rx_sub[0] && !rl_event(&rl,0)->sub)) && s.ready &&
           s.rssi && s.rssi!=127 && (!s.dmr || s.sync)){
            u32 before=rl.serial;
            u32 sub=!s.dmr && rx_sub[1]==rf_hz?rx_sub[0]:0;
            extern int radio_scan_id(PairCall *,u8,Heard *);
            Heard id;
            int ts=s.dmr?radio_scan_id(0,s.call_seq,&id):0;
            rl_sample(&rl,now,rf_hz,rl.bank<RL_ZONE?0xffff:rl.member[rl.row],
                      &s,sub,ts,ts?&id:0,!rl.active || now-rl.last>=150);
            if(rl.active){
                struct ZoneStat *z=&rl.stats[rl.row];
                if(before!=rl.serial){
                    if(z->calls<65535)z->calls++;
                    if(air_record && rl.tab==RL_LOG && !s.dmr)air_bind(rl.serial,rf_hz);
                }
                z->last=now;z->tone=rl_event(&rl,0)->sub;dirty=1;
            }
        }
        if(duo.count==1 && duo.quiet && rl.active){
            /* Account for the final partial period only once, before the hang timer. */
            RLCall *end=rl_event(&rl,0);
            rl_duration(end,now);
            discover(end,rf_wide);
            rl.active=0;air_bind(0,0);dirty=1;
        }
        if(duo.count==4 && (duo.item&1) && duo.state==SCAN_HOLD && s.open && !s.dmr && s.css_kind && s.css_match)
            fm_recent[duo.item>>1]=now;
        if(a==DO_ABORT){survey_error();return;}
        /* A one-item scan ends on the first miss or after the call tail.
           A failed candidate stays blocked until that row goes quiet. */
        if(duo.count==1 && (duo.passes || a==DO_LEFT)){
            survey_back();return;
        }
        if(a==DO_TUNE){
            smart_evidence=0;if(duo.count>1)watch_mask();
            rl.row=pair_row[duo.count==4?duo.item/2:duo.item];
            if(rl.row>=rl_width(&rl)){survey_error();return;}
            u32 before=millis();
            survey_listen();
            if(duo.state){
                scan_tuned(&duo,now+(millis()-before),1);
                if(duo.count>1){
                    tuned_side=1+(rl.row==pair_row[1]);
                    probe[tuned_side-1]=(struct Probe){.hz=rf_hz};
                }
            }
        }else if(a==DO_FOUND)pair_last=rl.row+1;
        if(duo.count>1 && duo.state==SCAN_HOLD && !duo.quiet){
            /* A second qualified call can start inside the same hold.
               Keep scanner timing independent of history. */
            static u8 visit_seq;static u32 visit_at;
            if(a==DO_FOUND || (s.dmr && s.call_seq!=visit_seq)){
                extern u8 rf_wide;
                last_pair[tuned_side-1]=(PairCall){.mode=s.dmr?3:rf_wide?2:1};
                pair_sub=0;
                visit_seq=s.call_seq;
                visit_at=now;
                if(visit_count<8)visit_count++;
                if(inspector==2 && visit_count>1 && ++visit_index>=8)
                    inspector=0; /* Selected event retired. Never redirect MENU. */
                for(int j=visit_count-1;j;j--)visits[j]=visits[j-1];
                visits[0]=(struct Visit){rf_hz,0,tuned_side-1,!!s.dmr};
            }
            /* Bind only measured subaudio to the confirmed FM call.
               Never use the home channel, programmed CSS or the next probe. */
            if(!s.dmr && rx_sub[1]==visits[0].hz && rx_sub[0])pair_sub=rx_sub[0];
            if(s.dmr)radio_pair_id(&last_pair[tuned_side-1],s.call_seq);
            visits[0].ms=now-visit_at;
        }
        if(a==DO_FOUND || a==DO_LEFT || ((inspector || duo.state==SCAN_HOLD) && now-survey_at>=150) ||
           (duo.count==1 && a==DO_TUNE)){
            if(a!=DO_TUNE)rl.listen_db=s.ready && s.rssi>0 && s.rssi!=0x7f?-s.rssi:0;
            if(duo.count>1){
                trace[trace_head]=duo.state==SCAN_HOLD && !duo.quiet && rl.listen_db?rl.listen_db:NO_LEVEL;
                trace_head=(trace_head+1)%160;
            }
            survey_at=now;dirty=1;
        }
        return;
    }
    if(rl.mode==2){
        if(now-survey_at<100)return;
        survey_at=now;
        Sense s={0};radio_sense(&s);
        rl.listen_db=s.ready && s.rssi>0 && s.rssi!=0x7f?-s.rssi:0;
        dirty=1;return;
    }
    if(rl.mode!=1 || now-survey_at<(rl.tab==RL_LOG?16u:32u))return;
    survey_at=now;
    elapsed+=now-sample_at;sample_at=now;
    unsigned i=extra?priority-1:survey_next,hz=rl_freq(&rl,i);
    if(!hz){survey_error();return;}
    if(!survey_hz || part_of_band(hz)!=part_of_band(survey_hz)){
        fast_end();
        if(!fast_begin(hz,0)){survey_error();return;}
        fast_wait(TICKS,sweep_wait0);
    }else{
        u32 t=TICKS;
        if(!fast_tune(hz)){survey_error();return;}
        fast_next(t);
    }
    if(!fast_ok()){survey_error();return;}
    survey_hz=hz;
    int value=fast_level();
    /* Reject one transient within the channel dwell. */
    fast_wait(TICKS,82);
    int mid=fast_level();
    fast_wait(TICKS,82);
    int last=fast_level();
    if(!fast_ok()){survey_error();return;}
    if(value>mid){int tmp=mid;mid=value;value=tmp;}
    value=last<value?value:last>mid?mid:last;
    rl.dbm[i]=(value-5)/10;
    if(!(rl.fresh>>i&1) || rl.dbm[i]>=rl.crest[i]){
        rl.crest[i]=rl.dbm[i];rl.age[i]=0;
    }else if(rl.age[i]<6)rl.age[i]++;
    else{
        rl.crest[i]-=4;
        if(rl.crest[i]<rl.dbm[i])rl.crest[i]=rl.dbm[i];
    }
    ZoneWater *w=zone_water();
    int busy=value>=(level_i?(int)level_i*50-1200:(w->floor+11)*10);
    if(i==rl.row){
        rl.recent=(rl.recent<<1)|busy;
        if(rl.points<32)rl.points++;
    }
    RLBucket *b=&rl.bin[i][rl.minute];
    rl_add(b,busy);
    rl.fresh|=1u<<i;
    rl.signal=(rl.signal&~(1u<<i))|((unsigned)busy<<i);
    rl.probe=i;
    if(!busy)rejected&=~(1u<<i);
    if(now-painted_at>=100){dirty=1;painted_at=now;}
    /* Preserve brief activity, including extra priority visits, without slowing RX. */
    int shade=rl.dbm[i]+116;
    if(shade>w->peak[i])w->peak[i]=shade>255?255:shade;
    /* Insert a visit between ordinary items, never replace one. */
    if(extra){extra=0;return;}
    survey_next=survey_next+1>=rl_width(&rl)?0:survey_next+1;
    if(priority && survey_next){
        int n=rl_width(&rl);
        if(n<=6){
            /* Prefer the distant half of short zones. */
            extra=survey_next==(priority<=n/2?n-1:1);
        }else if(survey_next%3==0 && priority!=i+1 && priority!=survey_next+1)extra=1;
    }
    if(!survey_next){
        pass_ms=elapsed;elapsed=0;survey_noise(w);
        /* A speed change keeps pending peaks. Commit only at a sweep boundary. */
        if(++w->sweeps>=(1u<<water_shift)){
            for(int j=0;j<rl_width(&rl);j++){
                int v=w->peak[j];
                if(w->floor>-106){
                    int d=v-116-w->floor;
                    v=d<=10?4+d/3:10+2*(d-10);
                }
                w->row[w->next][j]=v<0?0:v>63?63:v;
                w->peak[j]=0;
            }
            w->sweeps=0;
            if(w->count<32)w->count++;
            w->next=(w->next+1)&31;
        }
        /* Compare only complete passes. A broad response is ambiguous. */
        rl.peak_row=strongest(0,0);
        /* A rejected persistent carrier must not mask another call.
           LAST and key 0 still use the full, unfiltered zone. */
        int pick=auto_rx && !pair_set?strongest(rejected,0):-1;
        /* Only Discovery may probe an isolated strong peak on the first
           complete pass. Include blocked carriers in the margin check.
           Still require a fresh receiver hold and two full DCS words. */
        if(pick>=0 && (candidate==pick+1 ||
           (disc_view && rl.tab==RL_LOG && strongest(0,1)==pick))){
            rejected|=1u<<pick;saved_row=rl.row;pair_row[0]=pick;
            survey_watch(1);
        }
        candidate=pick>=0?pick+1:0;
        if(rl.peak_row>=0)rl.last_peak=rl.peak_row+1;
        else if(rl.last_peak)return;
        w->held_floor=w->floor;
        for(int j=0;j<rl_width(&rl);j++){
            rl.pass_dbm[j]=rl.dbm[j];
            rl.pass_crest[j]=rl.crest[j];
        }
    }
}
