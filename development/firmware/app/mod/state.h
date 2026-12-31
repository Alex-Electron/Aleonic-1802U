/* The last state of the radio, kept in the flash chip by keep.c: everything the owner has chosen but the scan itself, the monitor and the key lock.
   While something is scanned the place stays the one from before it. Transmitting is never started by it: PTT is asked for anew. */
#include "keep.h"
typedef struct { u8 *p; u8 n,low,high; } Var;
static const Var vars[]={
    /* the place */ {&scope,1,0,ZONE0+31},{&vfo_used,1,0,1},{VFO+2,1,1,3},{VFO+0x19,1,1,2},{VFO+0x10,1,0,15},{VFO+0x11,1,1,2},{&fixed_tx,1,0,1},{&planned,1,0,1},
    /* choices */ {&step_i,1,0,6},{&light,1,0,3},{&bright,1,1,6},{&hang_i,1,0,4},{&longest_i,1,0,7},{&stop_i,1,0,1},{&level_i,1,0,12},{&loud_i,1,0,11},{&range_wide,1,0,1},{&hold_i,1,0,2},
    {key_fn,6,0,F_COUNT-1},{&power,1,0,175},{&ptt_all,1,0,1},{&sp_span,1,0,VIEW_SPANS-1},{&sp_thr,1,0,VIEW_THRESHOLDS-1},{&sp_view,1,0,SPEC_VIEWS-1},
    {&fm_level,1,0,1},{&fm_nr,1,0,1},{(u8*)fm_agc,4,0,2},{(u8*)fm_agc+4,1,0,3},{&dmr_level,1,0,1},{rx_set,1,0,2}};
#define PLACES 8                                       /* so many of them belong to the place */
#define SMALL  38                                      /* bytes of all of them */
#define OWNS   25                                      /* channels with a power of their own */
typedef struct {
    u32 form,plan;
    struct { u32 hz,split,ch_hz; u16 ch; u8 free,rx_free,rx,width,slot,spare; u8 v[PLACES]; } at;      /* rx, width, slot: as * has left them on this channel */
    u8 v[SMALL-PLACES]; u8 sq,spare; u16 contact,preferences;
    u32 marked,from,to,step;
    u8 blocked[72];                                    /* channels 1..576 */
    u8 own[OWNS][3],prio[3];                           /* prio: number of the priority channel, then fe; it was the 26th of own[], where an older build finds no power it knows */
    u8 amp,level;                                      /* loudspeaker, each one higher than it is; 0 = as at first. They fill what was only padding: size and form stay */
} State;
_Static_assert(sizeof(State)==((sizeof(struct { u32 w; u8 own[OWNS+1][3]; })-4)+__builtin_offsetof(State,own)),"the kept form has changed");
_Static_assert(sizeof(State)<=KEEP_MAX,"the state does not fit into one page of the chip");
#define FORM (0x36000000u|sizeof(State))
static u32 plan_sum;                                   /* of the channels as they were at the start: blocked, marked and powers belong to this list only */
static State st_new,st_kept;                           /* being watched; in the chip */
/* key beep, microphone, compressor and equaliser in two bytes that were free: the form stays, and 0.36A in the flash goes on reading it. Nought everywhere is what an older build left: the defaults */
static void sound_keep(State *s){
    u32 q=(tx_comp+4u-TX_COMP)&3; for(int i=0;i<3;i++)q=q*7+(tx_eq[i]+4u)%7;      /* below 1372: 11 bits */
    s->spare=(u8)(beeps|(mic_step-7)<<1|(q>>8)<<5); s->at.spare=(u8)q;
}
static void sound_back(const State *s){
    u32 q=s->at.spare|(u32)(s->spare>>5)<<8,m=s->spare>>1&15; beeps=s->spare&1; if(m && m<=8)mic_step=(u8)(7+m);
    if(q>=1372)return; for(int i=2;i>=0;i--){ tx_eq[i]=(u8)((q%7+3)%7); q/=7; } tx_comp=(u8)((q+TX_COMP)&3);
}
/* Former zero padding. Upper nibble A, depth, time, beep, DCS table
   index + 1 and polarity. Zero code = ARTS RX off. No transmitter state. */
_Static_assert(__builtin_offsetof(State,preferences)==70 && __builtin_offsetof(State,marked)==72 && sizeof(State)==240,"state ABI");
_Static_assert(COUNT(dcs)<128,"DCS index");
static u16 __attribute__((noinline)) preference_word(void){
    unsigned depth=replay_depth();
    u16 v=(u16)(0xa000|(depth==60?2048:depth==30?1024:0)|(arts_fast?512:0)|(arts_beep?256:0));
    if(arts_on && !free_tune && type_now()==1 && arts_available() && arts_channel==cur_ch() && arts_freq==rec_hz(cur_ch()) &&
       arts_code==tone_at(rec_now()+0x1c) && arts_valid(arts_code)){
        for(unsigned i=0;i<COUNT(dcs);i++)if(dcs[i]==(arts_code&0x3fff))
            return (u16)(v|(i+1)|((arts_code>>14)==3?128:0));
    }
    return v;
}
static void __attribute__((noinline)) preferences_load(u16 v,int same_channel){
    for(u32 i=0;i<=SPARE;i++)arts_profiles[i]=0;
    arts_reset();arts_channel=SPARE+1;arts_select();arts_on=arts_send=0;
    unsigned depth=(v>>10)&3,index=v&127;
    if((v>>12)!=10 || depth==3 || index>COUNT(dcs) || (!index && (v&128)))v=depth=index=0;
    replay_restore_depth(depth);
    arts_fast=(v>>9)&1;arts_beep=(v>>8)&1;
    arts_store();
    if(!index || !same_channel || free_tune || type_now()!=1 || !arts_available())return;
    u32 r=rec_now()+0x1c,code=dcs[index-1]|(v&128?0xc000:0x8000);
    /* A newly configured RX squelch has priority over the saved session. */
    if(MEM8(r+2) && tone_at(r)!=code)return;
    MEM16(r)=(u16)(code&0x3fff);MEM8(r+2)=(u8)(code>>14);
    arts_channel=cur_ch();arts_freq=rec_hz(cur_ch());arts_code=code;
    arts_txcode=app_send_tone();arts_on=1;arts_store();
}
/* 16 independent bytes fit without touching places, powers or keys.
   Lanes 0..22 use high nibbles, 23..26 replace the four legacy FM
   ALC bytes, 27..31 use two spare bits each from ten 2-bit options.
   Bit 1 of the former boolean ptt_all marks this format. */
static void audio_store(u8 *v,int load){
    static const u8 pair[]={1,5,8,9,17,21,22,27,28,29};
    for(int j=0;j<32;j++){
        volatile u8 *p=&dynamics[j/8][j/2%4];
        int shift=(j&1)*4,bits=*p>>shift;
        if(j<27){
            u8 *q=v+(j<10?j:j<23?j+7:j);
            int k=j<23?4:0;
            if(load){bits=*q>>k;*q&=~(15<<k);}
            else *q=(*q&~(15<<k))|((bits&15)<<k);
        }else{
            int i=2*(j-27);u8 *a=v+pair[i],*b=v+pair[i+1];
            if(load){bits=((*a>>2)&3)|(*b&12);*a&=3;*b&=3;}
            else {*a|=(bits&3)<<2;*b|=bits&12;}
        }
        if(load)*p=(shift?*p:0)|((bits&15)<<shift);
    }
    if(load){
        v[17]&=1;
        for(int i=0;i<4;i++)for(int k=0;k<4;k++)
            if(dynamics[i][k]>rx_max(i>=2,k))dynamics[i][k]=0;
    }else v[17]|=2;
}
static void state_make(State *s){
    u8 *b=(u8*)s; int on_place=scan.state==SCAN_OFF && !sp && !due && nchan; State was=*s; for(u32 i=0;i<sizeof*s;i++)b[i]=0;
    s->form=FORM; s->plan=plan_sum;
    s->preferences=on_place?preference_word():(was.form==FORM?was.preferences:0);
    u8 *q=s->at.v; for(u32 i=0;i<COUNT(vars);i++){ if(i==PLACES)q=s->v; for(u32 k=0;k<vars[i].n;k++)*q++=vars[i].p[k]; }
    audio_store(s->v,0);
    u32 r=CH_REC(cur_ch());
    s->at.hz=vfo_hz; s->at.split=split; s->at.ch=(u16)cur_ch(); s->at.ch_hz=rec_hz(cur_ch()); s->at.free=free_tune; s->at.rx_free=rx_free?dmr_rx:rx_kept;
    s->at.rx=free_tune?rx_set[0]:dmr_rx; s->at.width=MEM8(r+0x19); s->at.slot=MEM8(r+0x11);
    if(!on_place && was.form==FORM)s->at=was.at;
    s->sq=mon?mon_sq:squelch; sound_keep(s); u32 fine=(mic_step2+16u-MIC_FINE)&15; s->amp=(u8)((spk_amp+1)|(fine&7)<<5); s->level=(u8)((spk_level+1)|(fine>>3)<<6|dims<<7);      /* 0 = 0 dB, as in what was kept before there was this line */ s->contact=tx_contact; s->marked=marked; s->from=from_hz; s->to=to_hz; /* bit 31 is the split view; legacy Hz fields have it clear */ /* bits 24..27: hold time, zero preserves legacy defaults */ /* Low cut in bits 17..18. */ s->step=range_step|((u32)low_cut<<17)|((u32)(long_press==10?0:long_press)<<24)|((u32)dual_rows<<31);
    for(u32 i=0;i<sizeof s->blocked;i++)s->blocked[i]=blocked[i];
    for(u32 c=0,n=0;c<SPARE && n<OWNS;c++){ u8 v=rec_type(c)?own_power(CH_REC(c)):0; if(v){ s->own[n][0]=(u8)c; s->own[n][1]=(u8)(c>>8); s->own[n++][2]=v; } }
    if(prio_ch<SPARE){ s->prio[0]=(u8)prio_ch; s->prio[1]=(u8)(prio_ch>>8); s->prio[2]=0xfe; }
}
static int same(const State *a,const State *b){ for(u32 i=0;i<sizeof*a;i++)if(((const u8*)a)[i]!=((const u8*)b)[i])return 0; return 1; }
static int state_put(int last){ if(same(&st_new,&st_kept) || !keep_put(&st_new,sizeof st_new,last))return 0; st_kept=st_new; return 1; }
static u8 first_set[SMALL-PLACES];                     /* the choices as the program brings them along */
/* back to them: the choices only. Channels, zones, their powers, what is marked or blocked, and the place stay */
static void state_defaults(void){ static const u8 init[4][4]=RX_INITIAL;for(int i=0;i<4;i++)for(int k=0;k<4;k++)dynamics[i][k]=init[i][k];low_cut=0; long_press=10; dual_rows=0; preferences_load(0,0); const u8 *q=first_set; for(u32 i=PLACES;i<COUNT(vars);i++)for(u32 k=0;k<vars[i].n;k++)vars[i].p[k]=*q++; squelch=255; beeps=0; dims=0; mic_step=MIC_STEP; mic_step2=MIC_FINE; spk_amp=SPK_AMP; spk_level=SPK_LEVEL; sound_gain(); tx_comp=TX_COMP; for(int i=0;i<3;i++)tx_eq[i]=3; }
static void state_load(void){
    u8 *f=first_set; for(u32 i=PLACES;i<COUNT(vars);i++)for(u32 k=0;k<vars[i].n;k++)*f++=vars[i].p[k];
    u32 n; const State *k=keep_get(&n); if(!k || n!=sizeof*k || k->form!=FORM)return;
    /* keep_get returns a separate sheet. Avoid a compiler-generated
       memmove for the chained assignment in this freestanding image. */
    __builtin_memcpy(&st_new,k,sizeof st_new);
    __builtin_memcpy(&st_kept,k,sizeof st_kept);
    State tmp=st_new;int fine=tmp.v[17]&2;
    if(fine){audio_store(tmp.v,1);low_cut=(tmp.step>>17)&3;}
    const State *s=&tmp; int own=s->plan==plan_sum,ok=1;
    for(int put=0;put<2;put++){
        const u8 *q=s->at.v; for(u32 i=0;i<COUNT(vars);i++){
            if(i==PLACES)q=s->v;
            for(u32 k_=0;k_<vars[i].n;k_++,q++){ int good=*q>=vars[i].low && *q<=vars[i].high; if(!put){ if(i<PLACES && !good)ok=0; }else if(good && (i>=PLACES || (ok && i)))vars[i].p[k_]=*q; }
        }
        if(s->at.v[2]==2 || !in_band(s->at.hz,s->at.v[2]))ok=0;
    }
    if(s->sq<=9 || s->sq==255)squelch=s->sq;
    dims=s->level>>7; sound_back(s); { u32 a=s->amp&31,l=s->level&63,f=((s->amp>>5|(s->level>>6&1)<<3)+MIC_FINE)&15; if(a && a<=16)spk_amp=(u8)(a-1); if(l && l<=32)spk_level=(u8)(l-1); if(f)mic_step2=(u8)f; } sound_gain();
    if(s->contact<=ED_CONTACTS && s->contact && MEM16(K_REC(s->contact)) && (MEM8(K_REC(s->contact)+7)==0x80 || MEM8(K_REC(s->contact)+7)==0x40))tx_contact=s->contact;
    if(in_band(s->from,1) && in_band(s->to,1) && s->from<s->to){ from_hz=s->from; to_hz=s->to; }
    for(int i=0;i<2;i++){
        unsigned v=s->v[21+7*i];
        *(i?&dmr_level:&fm_level)=(v&3)==3?1:v&3;
        if(!fine){
            unsigned c=(v>>2)^COMP_DEFAULT,a=((s->step>>17)&127)^DMR_DEFAULT;
            volatile u8 *z=dynamics[i],*t=dynamics[2+i];
            z[0]=32+6*(i?a&3:fm_agc[0]);
            z[1]=12+(i?12*((a>>2)&3):6*fm_agc[1]);
            z[2]=i?12*((a>>4)&3):12u+6*fm_agc[2];
            z[3]=t[3]=(i?(32<<(a>>6)):(30<<fm_agc[3]))-4;
            t[0]=48+12*(c&3);t[1]=(20<<((c>>2)&3))-10;t[2]=24+12*(c>>4);
        }
    }
    u32 hold=(s->step>>24)&15; long_press=hold>=3?hold:10;
    for(u32 i=0;i<COUNT(steps);i++)if(steps[i]==(s->step&0x7001ffffu)){range_step=steps[i];dual_rows=s->step>>31;}
    if(own){
        marked=s->marked&(nzones()>31?~0u:(1u<<nzones())-1u);
        for(u32 i=0;i<sizeof s->blocked;i++)blocked[i]=s->blocked[i];
        for(u32 i=0;i<OWNS;i++){ u32 c=s->own[i][0]|(u32)s->own[i][1]<<8,v=s->own[i][2]; if(v && v<=176 && c<SPARE && rec_type(c))own_set(CH_REC(c),v); }
        if(s->prio[2]==0xfe){ u32 c=s->prio[0]|(u32)s->prio[1]<<8; if(c<SPARE && rec_type(c))prio_ch=(u16)c; }
    }
    dmr_rx=rx_set[0]; rx_kept=ok && s->at.rx_free<2?s->at.rx_free:0; rx_set[1]=rx_kept;
    if(ok){ vfo_hz=s->at.hz; split=s->at.split; if(VFO[2]==3)cc_hz=vfo_hz; }
    int there=own && s->at.ch<SPARE && rec_type(s->at.ch) && rec_hz(s->at.ch)==s->at.ch_hz;
    if(there){
        set_scope(s->at.v[0]<ZONE0+nzones()?s->at.v[0]:ALL); find(s->at.ch); if(!nchan || cur_ch()!=s->at.ch){ set_scope(ALL); find(s->at.ch); }
    }
    want(ok && s->at.free);
    if(there && !free_tune){ u32 r=CH_REC(cur_ch()); star_keep(); if(s->at.width-1u<2)MEM8(r+0x19)=s->at.width; if(s->at.slot-1u<2)MEM8(r+0x11)=s->at.slot; if(s->at.rx<3)dmr_rx=s->at.rx; }
    preferences_load(s->preferences,ok && there && !free_tune && nchan && cur_ch()==s->at.ch);
}
static void state_begin(void){                         /* before anything is changed in the list */
    u32 v=nzones(); for(u32 c=0;c<SPARE;c++)v=((v<<5)|(v>>27))+(rec_type(c)?rec_hz(c)+(u32)rec_type(c):0); for(u32 z=0;z<nzones();z++)v=v*33+ZONE_COUNT(z);
    plan_sum=v;
}
/* The changes made in the editor, done again at every start on the channels as the computer has left them */
static void book_open(void){
    ed_forget(&book); u32 n=book_start(&book.len,10+sizeof book.d); if(n<10 || n!=10u+book.len)ed_forget(&book);
    ed_note(BLOCK,0,0); int r=ed_replay(BLOCK,&book);
    if(r==ED_OTHER){ r=ed_apply(BLOCK,&book); book_new=1; say_note("CHANNELS NEW",book.missed?"some own changes do not fit":"own changes done again",0,5000); }      /* the computer has written another list: what still fits is done, nothing is removed for it */
    if(r==ED_BAD)ed_forget(&book);
}
/* Called in every pass of the main loop, whatever is on the screen. With the knob at off the power goes away soon: written at once. Otherwise when nothing has changed for
   5 s and nothing is heard; with few free pages left (a start makes new ones) only after a minute, the last ones only when it is switched off */
static u8 st_ready;
void state_poll(u32 t){
    static u32 looked_at,changed,off; static u8 done; static State s;
    if(!st_ready || bench || (editing && comp_panel()))return;
    if(book_new && !radio_transmitting()){ book_new=0; ed_seal(BLOCK,&book); if(!book_put(&book.len,10u+book.len))say_note("NOT SAVED","until it is switched off",1,3000); }
    if(!(MEM32(0xa1a05008)>>31)){
        /* at once and without going round the loop first: the supply goes, and main.c leaves after 100 ms. 5 ms still at off: no bounce of the contact */
        if(!done){ off=millis(); while(!(MEM32(0xa1a05008)>>31) && millis()-off<5); if(MEM32(0xa1a05008)>>31)return; done=1; state_make(&st_new); state_put(1); }
        return;
    }
    done=0;
    if(t-looked_at<500)return;
    looked_at=t; s=st_new; state_make(&s); if(!same(&s,&st_new)){ st_new=s; changed=t; return; }
    u32 room=keep_left();
    extern u8 rf_am; extern volatile u8 am_open;
    int rx_open=rf_am?am_open:(MEM8(MB+0x1f)!=0);
    if(room>8 && t-changed>=(room>80?2000u:60000u) && scan.state==SCAN_OFF && !sp && (!rx_open || t-changed>=10000) && !radio_transmitting() && tx_state==TX_BLOCKED)state_put(0);
}
