/* The channel editor on the radio, a part of app.c: the pages EDIT (one channel), NAME (typing) and MEMBERS (the zones it is in).
   It works on a copy, e_c and e_in; the settings block in RAM changes only with SAVE and DELETE, through mod/edit.c, which knows the rules of the block.
   Nothing here writes to the flash chip: what is changed lasts until the radio is switched off, or for good when a computer reads the channels and writes them back. */
#ifndef APP_EDIT_H
#define APP_EDIT_H
#include "edit.h"
#include "text.h"
static void list(int p,u32 at_line); static void retune(void);
#define BLOCK ((u8*)CPS)
enum { E_NAME,E_RX,E_TX,E_MODE,E_WIDTH,E_TONE_RX,E_TONE_TX,E_POWER,E_ZONES,E_SAVE,E_DELETE };       /* the lines of EDIT; on DMR the three after Mode are colour code, time slot, contact */
enum { ASK_NONE,ASK_KEEP,ASK_DELETE }; enum { NAME_CHANNEL,NAME_ZONE,NAME_TA,NAME_CLIP };
static Chan e_c,e_first,e_was;                         /* the values, those at the start, those before the value window */
static u32 e_in,e_had,e_in_first; static u16 e_ch,e_sel; static u8 e_new,e_ask,e_from,e_made,name_for;     /* bit n: in zone n, now and at the start; e_made: zones made meanwhile */
static Text name_t;
static Journal book; static u8 book_new;                 /* what has been changed here, for the next start; still to be written */
static void state_begin(void);

static const u16 dcs[]={23,25,26,31,32,36,43,47,51,53,54,65,71,72,73,74,114,115,116,122,125,131,132,134,143,145,152,155,156,162,165,172,174,205,212,223,225,226,243,244,245,246,251,252,255,261,263,265,266,271,274,306,311,315,325,331,332,343,346,351,356,364,365,371,411,412,413,423,431,432,445,446,452,454,455,462,464,465,466,503,506,516,523,526,532,546,565,606,612,624,627,631,632,654,662,664,703,712,723,731,732,734,743,754};
/* a tone: kind<<14 | value, as ED_TONE of edit.h. Off, the CTCSS tones, the DCS codes, the same inverted, round and round */
static u32 tone_step(u32 t,int d){
    u32 k=t>>14,v=t&0x3fff,i=0,n=COUNT(tones)+2*COUNT(dcs);
    if(k==1)i=tone_index(v);
    if(k>1){ while(i<COUNT(dcs)-1 && dcs[i]!=v)i++; i+=COUNT(tones)+(k>2)*COUNT(dcs); }
    i=(i+n+(u32)d)%n;
    if(i<COUNT(tones))return i?ED_TONE(1,tones[i]):0;
    i-=COUNT(tones); return i<COUNT(dcs)?ED_TONE(2,dcs[i]):ED_TONE(3,dcs[i-COUNT(dcs)]);
}
static u32 tone_at(u32 a){ return (MEM8(a+2)&3u)<<14|(MEM16(a)&0x3fff); }                             /* as it stands in a channel record */
static const char *tone_name(u32 t){ if(t>>14<2)return tone_text(t>>14?t&0x3fff:0); char *b=room(); add(dec(add(b,"DCS "),t&0x3fff,3),t>>14==2?" N":" I"); return b; }
static inline __attribute__((always_inline)) u8 editor_mode(void){ return (u8)(e_c.mode==ED_DMR?2:e_c.wide); }
static const char *full(u32 hz){ char *s=room(),*p=decimal(s,hz/10,8,100000); if(p[-1]=='0' && p[-2]=='0')p[-2]=0; return s; }      /* the two digits of 10 Hz only where there are some */
static const char *shift_text(void){
    u32 r=e_c.rx,t=e_c.tx,d=t>r?t-r:r-t; if(!d)return e_c.mode==ED_DMR?"DIRECT":"SAME"; if(d>=100000000 || d%1000)return full(t);
    char *s=room(); *s=t>r?'+':'-'; decimal(s+1,d/1000,4,1000)[0]=0; return s;
}
#define K_REC(c) (CPS+0x1024+((c)-1u)*0x18)
static inline __attribute__((always_inline)) u32 contact_no(u32 id){ for(u32 c=1;c<=ED_CONTACTS;c++)if(MEM16(K_REC(c)) && MEM32(K_REC(c)+4)==id)return c; return 0; }      /* id with the kind in the top byte */
static u32 contact_step(u32 c,int d){ do c=(c+ED_CONTACTS+1+(u32)d)%(ED_CONTACTS+1); while(c && !(MEM16(K_REC(c)) && MEM8(K_REC(c)+7))); return c; }
static inline __attribute__((always_inline)) u32 bits(u32 m){ u32 n=0; for(;m;m&=m-1)n++; return n; }
static int e_dmr(void){ return e_c.mode==ED_DMR; }

static Row edit_row(u32 i){
    static const char *const l[]={"Name","Receive","Transmit","Mode","Width","Tone receive","Tone transmit","Power","Zones","SAVE","DELETE"},*const digital[]={"Colour code","Time slot","Contact"};
    Row r={l[i],0,0,C_FG,C_CY,0,-1}; u32 z=0; if(e_dmr() && i>E_MODE && i<E_POWER)r.l=digital[i-E_WIDTH];
    switch(i){
    case E_NAME: r.r=e_c.name; break;
    case E_RX: r.r=full(e_c.rx); break;
    case E_TX: r.r=shift_text(); break;
    case E_MODE: r.r=e_dmr()?"DMR":"FM"; break;
    case E_WIDTH: r.r=e_dmr()?num("",e_c.cc,""):e_c.wide?"25 kHz":"12.5 kHz"; break;
    case E_TONE_RX: r.r=e_dmr()?num("",e_c.slot,""):tone_name(e_c.tone_rx); break;
    case E_TONE_TX: r.r=!e_dmr()?tone_name(e_c.tone_tx):e_c.contact?label(K_REC(e_c.contact)+8):"none"; break;
    case E_POWER: r.r=own_text(e_c.power); break;
    case E_ZONES: while(z<31 && !(e_in>>z&1))z++; r.r=!e_in?"none":e_in&(e_in-1)?num("",bits(e_in)," zones"):zname(z); if(!e_in)r.rc=C_OR; break;
    case E_SAVE: r.lc=r.rc=C_GR; r.r=num(e_new?"NEW ":"CH ",e_ch+1u,""); break;
    case E_DELETE: r.lc=C_RD; break;
    }
    return r;
}
static Row tick_row(u32 z){
    if(z>=nzones())return (Row){"+ NEW ZONE",0,0,C_GR,C_DIM,0,-1};
    int in=(int)(e_in>>z&1); return (Row){zname(z),0,in?"IN":ZONE_COUNT(z)>=ZONE_MAX && !(e_had>>z&1)?"FULL":"--",in?C_GR:C_FG,in?C_GR:C_DIM,0,-1};
}
/* the value in line i one step on or back; 0: this line has none */
static int edit_change(u32 i,int d){
    static const int shifts[]={0,-7600000,-9400000,-5000000,-1600000,1600000,5000000,7600000};
    if(i<E_TX || i>E_POWER)return 0;
    if(d)switch(i){
    case E_TX:{ u32 k=0,n=0; for(;k<COUNT(shifts) && e_c.tx-e_c.rx!=(u32)shifts[k];k++); if(k==COUNT(shifts))k=d>0?COUNT(shifts)-1:0;
        do k=TURN(k,COUNT(shifts)); while(!in_band(e_c.rx+(u32)shifts[k],1) && ++n<COUNT(shifts)); e_c.tx=e_c.rx+(u32)shifts[k]; break; }
    case E_MODE: if(d&1 && may_be(e_c.rx,4-e_c.mode))e_c.mode=(u8)(4-e_c.mode); break;
    case E_WIDTH: if(e_dmr())e_c.cc=TURN(e_c.cc,16); else e_c.wide^=d&1; break;
    case E_TONE_RX: if(!e_dmr())e_c.tone_rx=(u16)tone_step(e_c.tone_rx,d); else if(d&1)e_c.slot=(u8)(3-e_c.slot); break;
    case E_TONE_TX: if(!e_dmr())e_c.tone_tx=(u16)tone_step(e_c.tone_tx,d); else e_c.contact=(u16)contact_step(e_c.contact,d); break;
    case E_POWER: e_c.power=own_step(e_c.power,d); e_c.high=own_high(e_c.power,e_c.high); break;
    }
    return 1;
}
static void auto_name(char *to){ for(u32 i=0;i<sizeof e_c.name;i++)to[i]=0; add(add(to,full(e_c.rx)),e_dmr()?" DMR":""); }
static int same_text(const char *a,const char *b){ while(*a && *a==*b){ a++; b++; } return *a==*b; }
static inline __attribute__((always_inline)) int e_changed(void){ const u8 *a=(const u8*)&e_c,*b=(const u8*)&e_first; for(u32 i=0;i<sizeof e_c;i++)if(a[i]!=b[i])return 1; return e_in!=e_in_first; }
static void edit_start(void){ e_first=e_c; e_in_first=e_in; e_ask=e_made=0; e_from=(u8)(page==LIST || page==FOUND?page:HOME); e_sel=sel; list(EDIT,0); }
/* a new channel with these values. rep: it is a repeater that has been heard, so it listens 7.6 MHz lower (Germany; to be changed in the line Transmit). On DMR that also tells the receiver which kind of frames to expect */
static void edit_new(u32 hz,int t,int wide,u32 cc,u32 slot,int rep,u32 group){
    int n=ed_free(BLOCK); if(n<0 || hz<RX_LOW || hz>RX_HIGH || (t!=ED_FM && t!=ED_DMR)){ say_note(n<0?"MEMORY FULL":"NOT POSSIBLE",n<0?"delete a channel first":0,1,2500); return; }
    e_c=(Chan){hz,hz,0,0,0,(u8)t,(u8)(wide!=0),0,(u8)(cc&15),(u8)(slot==2?2:1),0,{0},0}; if(rep && in_band(hz-7600000,1))e_c.tx=hz-7600000;
    /* Suggest RX only for a new FM record. The transmit tone stays off.
       The existing channel editor never changes its own tones on entry. */
    if(t==ED_FM && ((page==FOUND && sel<nfound && found[sel].hz==hz) ||
            (page==RADIO_LAB && disc_view && disc_count && discovered[disc_pos].last.hz==hz))){
        u32 v=page==FOUND?found[sel].sub:discovered[disc_pos].last.sub;
        if(v)e_c.tone_rx=v&0x8000?ED_TONE(2,v&0x7fff):ED_TONE(1,v);
    }
    if(group)e_c.contact=(u16)contact_no(group|0x80000000u);
    e_new=1; e_ch=(u16)n; e_had=0; e_in=scope>=ZONE0 && ZONE_COUNT(scope-ZONE0)<ZONE_MAX?1u<<(scope-ZONE0):0; auto_name(e_c.name); edit_start();
}
static void edit_open(u32 c){                          /* a stored channel */
    if(star_rec){ star_back(0); if(!free_tune)retune(); }     /* what * has changed is no change of the channel */
    if(ed_get(BLOCK,c,&e_c)){ say_note("NOT POSSIBLE","neither FM nor DMR",0,1500); return; }
    e_new=0; e_ch=(u16)c; e_had=0; for(u32 z=0;z<nzones();z++)if(ed_zone_has(BLOCK,z,c))e_had|=1u<<z;
    e_in=e_had; edit_start();
}
static int fm_repeater(u32 hz){ return hz>=438500000 && hz<=440000000; }
/* what is heard now: the channel itself, or free tuning as a new one */
static void edit_here(void){
    if(!free_tune){ if(nchan)edit_open(cur_ch()); return; }
    int t=VFO[2]; u32 g=ncalls && calls[0].ch==0xffff && calls[0].hz==vfo_hz && calls[0].kind!=3?calls[0].to:0;
    edit_new(vfo_hz,t,VFO[0x19]==2,cc_hz==vfo_hz?VFO[0x10]:1,VFO[0x11],t==ED_FM?fm_repeater(vfo_hz):!(origin_hz==vfo_hz && (origin.known?origin.first:origin.direct)),g);
    if(page==EDIT && planned && valid_tx())e_c.tx=proposed();
}
static void edit_close(void){                          /* back to where it was opened; zones that were made for nothing go again */
    while(e_made && !ZONE_COUNT(nzones()-1) && ed_zone_delete(BLOCK,&book,nzones()-1)==0)e_made--;
    e_made=e_ask=0; if(e_from==HOME){ home(); return; }
    list(e_from,0); u32 n=e_from==LIST?nchan:nfound; if(n){ sel=(u16)(e_sel<n?e_sel:n-1); see(); }
}
/* the channels have changed: our lists of them again. c: where we want to be */
static void edit_lists(u32 c){
    u32 s=scope; set_scope(s); if(!nchan)set_scope(ALL);
    for(at=0;at+1u<nchan && chan[at]!=c;at++);
    if(chan[at]!=c)at=0;
}
static void edit_save(void){
    int r,full_zone=0; u32 here=cur_ch(); star_back(0);
    r=ed_channel(BLOCK,&book,e_ch,&e_c);
    if(r<0){
        if(r==ED_EXISTS){ u32 c=0; while(c<SPARE && !(c!=e_ch && rec_type(c)==e_c.mode && rec_hz(c)==e_c.rx && MEM32(CH_REC(c)+8)==e_c.tx && same_text(chname(c),e_c.name)))c++; say_note("EXISTS",c<SPARE?num("the same as CH ",c+1,""):"choose another name",0,2500); }
        else say_note(r==ED_FULL || r==ED_JFULL?"MEMORY FULL":"NOT POSSIBLE",r==ED_BAD?"a value is wrong":r==ED_JFULL?"too many changes":0,1,2500);
        return;
    }
    for(u32 z=0;z<nzones();z++)if((e_in^e_had)>>z&1){ if(e_in>>z&1){ if(ed_zone_put(BLOCK,&book,z,e_ch)<0)full_zone=1; }else ed_zone_out(BLOCK,&book,z,e_ch); }
    book_new=1; state_begin(); e_made=0; if(e_new)blocked[e_ch>>3]&=(u8)~(1u<<(e_ch&7));
    int back_to=e_from; if(e_new && back_to==HOME)here=e_ch;
    edit_lists(here); edit_close();
    if((e_new && back_to==HOME) || (!free_tune && cur_ch()!=here))open_ch(here); else if(!free_tune && here==e_ch)show();      /* also when it is no longer in the zone that is shown */
    say_note(num(e_new?"SAVED CH ":"CHANGED CH ",e_ch+1u,""),full_zone?"but a zone was full":0,0,2500);
}
static void edit_delete(void){
    u32 n=e_ch,here=cur_ch(); star_back(0);
    int last=ed_delete(BLOCK,&book,n);
    if(last<0){ say_note("NOT POSSIBLE",last==ED_LAST?"the last channel stays":0,1,2500); return; }
    arts_move(n,(u32)last);
    book_new=1; state_begin();
    /* the last channel has taken the number: everything that names a channel follows */
#define FOLLOW(v) do if((v)==n)(v)=0xffff; else if((v)==last)(v)=(u16)n; while(0)
    for(u32 i=0;i<nfound;i++)FOLLOW(found[i].ch);
    for(u32 i=0;i<ncalls;i++)FOLLOW(calls[i].ch);
    FOLLOW(on_ch); FOLLOW(left); FOLLOW(prio_ch);
    int b=blocked[last>>3]>>(last&7)&1; blocked[last>>3]&=(u8)~(1<<(last&7)); if((u32)last!=n)blocked[n>>3]=(u8)((blocked[n>>3]&~(1u<<(n&7)))|(u32)b<<(n&7));
    u32 place=at; int gone=here==n; edit_lists(here==(u32)last?n:here); if(gone && nchan)at=(u16)(place<nchan?place:nchan-1u);
    edit_close(); if(!free_tune && cur_ch()!=on_ch)show();
    say_note("DELETED",e_first.name,0,2500);
}
static void name_open(int what,const char *s){ name_for=(u8)what; text_start(&name_t,s,what==NAME_CLIP?9:ED_NAME); page=NAME; dirty=1; }
static void name_done(void){
    if(!name_t.len){ say_note("NO NAME","type one, or hold EXIT",0,1500); return; }
    if(name_for==NAME_CLIP){
        if(!rec_rename(clip_slot,clip_revision,name_t.s))say_note("NOT SAVED","CHECK SLOT / BUSY",0,1200);
        page=CLIP;return;
    }
    if(name_for==NAME_TA){ for(u32 i=0;i<16;i++)ta_text[i]=i<name_t.len?name_t.s[i]:0; ta_text[16]=0; page=TXAUDIO; return; }
    if(name_for==NAME_CHANNEL){ for(u32 i=0;i<sizeof e_c.name;i++)e_c.name[i]=i<name_t.len?name_t.s[i]:0; page=EDIT; return; }
    int z=ed_zone_new(BLOCK,&book,name_t.s); if(z<0){ say_note(z==ED_EXISTS?"EXISTS":"NOT POSSIBLE",z==ED_EXISTS?"choose another name":z==ED_FULL?"32 zones are the most":0,0,2000); return; }
    e_made++; e_in|=1u<<z; list(MEMBERS,(u32)z);
}
static void name_key(u32 k,int how,int d,int n){
    dirty=1;
    if(k==K_EXIT && (how==KEY_HELD || !name_t.len)){ page=name_for==NAME_CLIP?CLIP:name_for==NAME_ZONE?MEMBERS:name_for==NAME_TA?TXAUDIO:EDIT; return; }
    int r=text_key(&name_t,n>=0?(u32)n:k==K_STAR?TK_STAR:k==K_HASH?TK_HASH:k==K_MENU?TK_MENU:k==K_EXIT?TK_EXIT:d>0?TK_UP:TK_DOWN,now);
    if(r==TEXT_DONE)name_done();
}
static void edit_typed(int what,u32 hz){               /* a frequency from page ENTRY: receive (the shift stays) or transmit */
    if(what==4)e_c.tx=hz;
    else{
        char old[17]; auto_name(old); int own=same_text(old,e_c.name); u32 t=hz+(e_c.tx-e_c.rx); if(!in_band(t,1))t=hz;
        if(e_dmr() && !may_be(hz,ED_DMR))e_c.mode=ED_FM;
        e_c.rx=hz; e_c.tx=t; if(own)auto_name(e_c.name);
    }
    page=EDIT; dirty=1;
}
static void tick(u32 z){
    if(z>=nzones()){ name_open(NAME_ZONE,""); return; }
    if(!(e_in>>z&1) && !(e_had>>z&1) && ZONE_COUNT(z)>=ZONE_MAX){ say_note("ZONE FULL","32 channels are the most",0,1500); return; }
    e_in^=1u<<z; dirty=1;
}
/* MENU in line i; 0: it has a value to be changed */
static int edit_ok(u32 i){
    dirty=1;
    switch(i){
    case E_NAME: name_open(NAME_CHANNEL,e_c.name); return 1;
    case E_RX: entry(3); return 1;
    case E_ZONES:{ u32 z=0; while(z<nzones() && !(e_in>>z&1))z++; list(MEMBERS,z<nzones()?z:0); return 1; }
    case E_SAVE: edit_save(); return 1;
    case E_DELETE: e_ask=ASK_DELETE; return 1;
    }
    e_was=e_c; return 0;
}
/* EXIT, and the answer to a question; 1: the key has been used up */
static int edit_key(u32 k){
    if(e_ask){ int a=e_ask; dirty=1; if(k==K_MENU){ e_ask=0; if(a==ASK_DELETE)edit_delete(); else edit_save(); }else if(k==K_EXIT){ e_ask=0; if(a==ASK_KEEP)edit_close(); } return 1; }
    if(k==K_EXIT){ dirty=1; if(e_changed())e_ask=ASK_KEEP; else edit_close(); return 1; }
    return 0;
}
static inline __attribute__((always_inline)) void edit_drop(void){ if(page==EDIT || page==MEMBERS || page==NAME || (page==ENTRY && entry_for>2)){ edit_close(); home(); } }       /* another screen comes: nothing half done stays */
#endif
