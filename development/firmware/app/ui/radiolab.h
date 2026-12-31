#ifndef ALEONIC_LAB_UI_H
#define ALEONIC_LAB_UI_H
#include "pages.h"
#include "../../shift_capacity.h"
#include "../mod/activity.h"
enum { RL_MENU,RL_MAP,RL_LOG,RL_INSPECT,RL_FIND,RL_HISTORY,RL_SCOPE,RL_HUNT,RL_TABS };
static const char *const rl_titles[]={"RADIO LAB","ZONE MONITOR","AIR LOG","SIGNAL INSPECTOR","CHANNEL FINDER","ARTS HISTORY","SPECTRUM","SIGNAL HUNTER"};

/* Persistent selection is separate from row, which indexes the open tool. */
static uint8_t lab_choice;
static const uint8_t lab_tools[9]={RL_MAP,RL_MENU,RL_INSPECT,RL_LOG,RL_FIND,RL_HISTORY,RL_LOG,RL_SCOPE,RL_HUNT};
static int rl_move(int i,int delta,int n){return (i+delta+n)%n;}
static int rl_key(RadioLab *r,int step,int enter,int back,int cycle){
    if(r->pending){
        if(step && r->tab==RL_LOG){r->row=RL_CAP+rl_move(r->row-RL_CAP,step,4);return 0;}
        if(enter){
            int i=r->row;
            r->pin[i-RL_CAP]=r->pending;
            for(int j=0;j<60;j++)r->bin[i][j]=(RLBucket){0};
        }
        r->pending=0;
        return 0;
    }
    if(back){
        if(!r->tab)return 1;
        r->row=r->tab-1;r->tab=0;
    }else if(!r->tab){
        lab_choice=rl_move(lab_choice,step,9);
        if(enter){r->tab=lab_tools[lab_choice];r->row=0;r->history.offset=r->offset=r->rank=0;}
    }else if(r->tab==RL_MAP || r->tab==RL_FIND){
        r->window=rl_move(r->window,cycle,4);
        if(r->tab==RL_MAP){
            r->row=rl_move(r->row,step,RL_ROWS);
            if(enter && r->row>=RL_CAP && r->valid){
                for(int i=0;i<RL_ROWS;i++)if(rl_freq(r,i)==r->live.hz){r->row=i;return 0;}
                r->pending=r->live.hz;
            }
        }
        else{
            int n=0;
            for(int i=0;i<RL_ROWS;i++)n+=rl_sum(r,i).total>=RL_MIN;
            r->rank=n?rl_move(r->rank%n,step,n):0;
        }
    }else if(r->tab==RL_HISTORY && r->history.count){
        r->history.offset=rl_move(r->history.offset,step,r->history.count);
    }else if(r->tab==RL_LOG && r->count){
        r->offset=rl_move(r->offset,step,r->count);
        if(enter){
            uint32_t hz=rl_event(r,r->offset)->hz;
            for(int i=0;i<RL_ROWS;i++)if(rl_freq(r,i)==hz){
                r->tab=RL_MAP;r->row=i;return 0;
            }
            r->pending=hz;r->row=RL_CAP;
            while(r->row<RL_ROWS-1 && rl_freq(r,r->row))r->row++;
        }
    }

    return 0;
}
static void rl_text(int y,const char *s,int c){
    text(AT(T_,LEFT,4,y,152),s,c);
}
static char *rl_str(char *p,const char *s){while(*s)*p++=*s++;*p=0;return p;}
static void rl_frequency(uint32_t hz,int y){
    char b[24];rl_str(decimal(b,hz,7,1000000)," MHz");
    text(AT(N_,LEFT,4,y,152),b,C_FG);
}
/* 2^32 ms = 4294967 s + 296 ms. Keep raw timestamps for audio and spans. */
static uint32_t rl_seconds(uint32_t ms,uint8_t wraps){
    return wraps*4294967u+ms/1000+(ms%1000+wraps*296u)/1000;
}
/* Only interpolate a uniform grid. One measured anchor per channel.
   The trace is an RSSI sweep, not a simultaneous IQ acquisition. */
/* Ink is constant across measurements. Geometry carries the data. */
#define RL_TRACE RGB(0x87FFEB)
#define RL_MARK RGB(0xFFDA60)
#define RL_FILL RGB(0x19AEE0)
/* One independent trace per measured channel. Fixed 2 dB per pixel. */
static int trace_y(int v,int floor){
    int h=(v-floor+10)/2;
    return h>37?49:h<2?84:86-h;
}
/* Half-open cells leave a one-pixel gap even at 32 channels. */
static int cell_edge(int j,int n){return 4+152*j/n;}
static int bar_width(int j,int n){
    int w=cell_edge(j+1,n)-cell_edge(j,n)-1;
    return w>25?25:w;
}
static int bar_x(int j,int n){
    return (cell_edge(j,n)+cell_edge(j+1,n)-bar_width(j,n))/2;
}
static int window_first(const RadioLab *r,int n){
    int start=r->row-n/2,end=rl_width(r)-n;
    return start<0?0:start>end?end:start;
}
static void draw_focus(const RadioLab *r,int first,int n){
    if(r->peak_row==-3)return;
    for(int j=first;j<first+n;j++)if(r->fresh>>j&1){
        int w=bar_width(j-first,n),x=bar_x(j-first,n),y=trace_y(r->pass_dbm[j],zone_water()->held_floor);
        rect(BOX(x,y,w,88-y),RL_FILL);
        rect(BOX(x+1,y,w-2,88-y),RL_TRACE);
        if(r->pass_crest[j]>r->pass_dbm[j]+3)
            rect(BOX(x,trace_y(r->pass_crest[j],zone_water()->held_floor)-4,w,2),RL_MARK);
        if(j+1==r->last_peak)
            for(int t=0;t<3;t++)rect(BOX(x+w/2-2+t,42+t,5-2*t,1),RL_MARK);
    }
}
const uint16_t sdr_colors[64]={
        RGB(0x01041c),RGB(0x010626),RGB(0x020930),RGB(0x020b3a),RGB(0x030d44),RGB(0x03104e),RGB(0x041258),RGB(0x041462),
        RGB(0x05176c),RGB(0x051976),RGB(0x042085),RGB(0x042894),RGB(0x032fa2),RGB(0x0336b1),RGB(0x023ec0),RGB(0x0245cf),
        RGB(0x014cdd),RGB(0x0154ec),RGB(0x005bfb),RGB(0x006afc),RGB(0x0079fc),RGB(0x0088fc),RGB(0x0098fd),RGB(0x00a7fe),
        RGB(0x00b6fe),RGB(0x00c5fe),RGB(0x00d4ff),RGB(0x03d7f0),RGB(0x06dae2),RGB(0x09ddd3),RGB(0x0ce0c5),RGB(0x10e3b6),
        RGB(0x13e6a8),RGB(0x16e999),RGB(0x19ec8b),RGB(0x1cef7c),RGB(0x35ef71),RGB(0x4eef65),RGB(0x68ef5a),RGB(0x81ef4f),
        RGB(0x9aef43),RGB(0xb3ef38),RGB(0xcdef2d),RGB(0xe6ef21),RGB(0xffef16),RGB(0xffe214),RGB(0xffd611),RGB(0xffc90f),
        RGB(0xffbd0c),RGB(0xffb00a),RGB(0xffa407),RGB(0xff9705),RGB(0xff8b02),RGB(0xff7e00),RGB(0xff7402),RGB(0xff6b05),
        RGB(0xff6108),RGB(0xff570a),RGB(0xff4e0c),RGB(0xff440f),RGB(0xff3a12),RGB(0xff3014),RGB(0xff2716),RGB(0xff1d19),
    };
static void draw_water(const RadioLab *r,int first,int n){
    /* SDR palette, indexed after noise compensation. One measured bin per channel. */
    ZoneWater *w=zone_water();
    for(int j=0;j<n;j++){
        int x=cell_edge(j,n),width=cell_edge(j+1,n)-x;
        for(int t=0;t<w->count;){
            int k=w->row[(w->next+31-t)&31][j+first];
            int end=t+1;
            while(end<w->count && w->row[(w->next+31-end)&31][j+first]==k)end++;
            rect(BOX(x,46+t*2,width,(end-t)*2),sdr_colors[k]);
            t=end;
        }
        if(j+first==r->row)rect(BOX(x,42,width,3),RL_MARK);
    }
}
/* Only confirmed receptions drive this chart. Two staggered rows leave
   room for two digits per channel even at 32 channels on 160 pixels. */
static void call_digits(int x,int y,unsigned v,unsigned color){
    static const unsigned short glyph[]={0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf,0x05d0};
    int digits=v>999?1:v>=100?3:v>=10?2:1;
    x-=digits*2-1;
    for(int k=digits-1;k>=0;k--,x+=4){
        int bits=glyph[v>999?10:k==2?v/100:k?v/10%10:v%10];
        for(int t=0;t<15;t++)if(bits&(1<<(14-t)))rect(BOX(x+t%3,y+t/3,1,1),color);
    }
}
static void draw_calls(const RadioLab *r){
    char b[48],*p;
    int i=r->row, width=rl_width(r),n=zoom?zoom:width,first=window_first(r,n);
    unsigned peak=1,total=0;
    for(int k=0;k<width;k++){
        unsigned v=r->stats[k].calls;
        total+=v;if(v>peak)peak=v;
    }
    int rx=r->mode==2 && r->active;
    text(AT(T_,LEFT,4,11,82),r->mode?rx?"CALLS  RX":"CALLS":"CALLS  STOP",rx?C_GR:C_CY);
    dec(rl_str(b,"ALL "),total,1);text(AT(T_,RIGHT,156,11,77),b,C_FG);
    int base=r->bank && r->bank<RL_ZONE?(r->bank-1)*RL_CAP:0;
    dec(rl_str(b,!r->bank?"PMR ":r->bank<RL_ZONE?"LPD ":"CH "),base+i+1,2);
    text(AT(N_,LEFT,4,29,60),b,C_YE);
    const struct ZoneStat *z=&r->stats[i];
    rl_str(dec(b,z->calls,1),z->calls==1?" call":" calls");
    text(AT(N_,RIGHT,156,29,92),b,C_FG);
    p=decimal(b,rl_freq(r,i)/100,4,10000);
    if(z->calls){
        unsigned age=(now-z->last)/1000;
        p=rl_str(dec(rl_str(p," "),age<60?age:age<3600?age/60:age/3600,1),age<60?"s ":age<3600?"m ":"h ");
        if(z->tone&32768)rl_str(dec(rl_str(p,"D"),z->tone&32767,3),"N");
        else if(z->tone)rl_str(decimal(p,z->tone,2,10),"Hz");
    }
    text(AT(T_,LEFT,4,42,150),b,C_DIM);
    int lanes=peak>=100?(n>24?3:n>12?2:1):(n>16?2:1);
    int top=48+7*lanes;
    for(int j=0;j<n;j++){
        int k=first+j,w=bar_width(j,n),x=bar_x(j,n),mid=x+w/2;
        unsigned v=r->stats[k].calls;
        unsigned color=k==i?C_YE:RL_TRACE;
        rect(BOX(x,top,w,94-top),C_LINE);
        if(v){
            int h=2+(92-top)*v/peak;
            rect(BOX(x,94-h,w,h),k==i?C_YE:RL_FILL);
            call_digits(mid,48+7*(j%lanes),v,color);
        }
        if(k==i)for(int a=0;a<4;a++)rect(BOX(mid-a,95+a,2*a+1,1),C_YE);
        if(n<=16 || (!(j%4) && j+2<n) || j==n-1)call_digits(mid,102,base+k+1,k==i?C_YE:C_DIM);
    }
    rect(BOX(0,113,160,15),C_PAN);
    if(r->bank>=RL_ZONE){
        text(AT(T_,LEFT,4,124,81),zname(r->bank-RL_ZONE),C_CY);
        text(AT(T_,RIGHT,156,124,70),!r->mode?"MENU Run":r->mode==2?"1 Back":"2 Signal",C_FG);
    }else rl_text(124,!r->mode?"MENU Run   3/9 Zone":r->mode==2?"1 Back    MENU Stop":"2 Signal   5 Water",C_CY);
}

static void rl_draw(const RadioLab *r){
    int water=r->tab==RL_MAP && r->mode==1 && zone_water()->show;
    char b[48],*p;
    rect(BOX(0,0,160,128),C_BG);
    rect(BOX(0,0,160,15),C_PAN);
    int dual=duo.state && duo.count>=2;
    if(dual && inspector && r->tab==RL_MAP){
        if(inspector==2){
            rl_text(11,"A/B CALLS",C_CY);
            if(!visit_count)rl_text(55,"No calls yet",C_FG);
            else{
                const struct Visit *v=&visits[visit_index];
                p=dec(rl_str(dec(b,visit_index+1,1),"/"),visit_count,1);
                rl_str(rl_str(p,v->side?"   B  ":"   A  "),v->digital?"DMR":"FM");
                rl_text(33,b,C_FG);
                rl_str(dec(b,v->hz,1)," Hz");rl_text(53,b,C_FG);
                rl_str(dec(b,v->ms,1)," ms");rl_text(73,b,C_YE);
                rl_text(99,"MENU Listen",C_CY);
            }
            page_scroll(visit_index,1,visit_count,98);
            static const char browse[]="UP/DN Browse   0 Back";
            rl_text(124,browse+(visit_count>1?0:sizeof browse-sizeof "0 Back"),C_CY);
            return;
        }
        rl_text(11,"RX INSPECTOR",C_CY);
        for(int j=0;j<2;j++){
            const struct Probe *q=&probe[j];
            p=rl_str(b,j?"B ":"A ");
            if(q->hz)rl_str(dec(rl_str(p,tuned_side==j+1?"Now ":"Last "),q->hz,1)," Hz");
            else rl_str(p,"--");
            rl_text(32+j*46,b,C_FG);
            if(q->hz){
                p=rl_str(b,q->sync?"Sync+ ":"Sync- ");
                rl_str(rl_str(p,q->voice?"Voice+ ":"Voice- "),q->why?q->why:"Tune");
                rl_text(51+j*46,b,C_YE);
            }
        }
        rl_str(rl_str(b,"0 Back  "),watch_hint());rl_text(124,b,C_CY);
        return;
    }

    if(r->tab==RL_MAP && !r->pending && !water && !pair_set && !dual &&
       r->row<rl_width(r) && (!r->mode || r->history_bars==3) && (r->mode!=2 || duo.state)){
        draw_calls(r);return;
    }
    const char *title=rl_titles[r->tab];
    if(r->tab==RL_MAP){
        title=pair_set?"SET B":
            r->mode==2?(duo.state?(pair_last?"AUTO RX":"CHECK"):"LISTEN"):
            !r->mode?"ZONE":water?"WATER":r->history_bars==1?"BUSY %":r->history_bars==2?"FOCUS":"SIGNAL";
    }
    if(r->tab==RL_LOG && r->mode)title=r->bank>=RL_ZONE?"ZONE LOG":"PMR LOG";
    int disc=r->tab==RL_LOG && disc_view;
    if(disc)title=disc_full?"DISC FULL":r->mode?(r->bank>=RL_ZONE?"DISC ZONE":"DISC PMR"):"DISCOVERY";
    rl_text(11,title,C_CY);
    int ranked=0;
    const char *hint="EXIT Back";
    if(r->pending){
        rl_str(dec(rl_str(b,"Reset PIN "),r->row-RL_CAP+1,1),"?");
        rl_text(35,b,C_YE);
        if(r->tab==RL_LOG)rl_text(91,"UP/DN Choose pin",C_DIM);
        rl_frequency(r->pending,65);
        hint="MENU Yes    EXIT Cancel";
    }else if(!r->tab){
        rect(BOX(0,15,17,98),C_PAN);
        char digit[2]="1";
        for(int i=0;i<9;i++,digit[0]++){
            int y=15+i*11,on=i==lab_choice;
            const char *label=i==1?"TIME SHIFT":i==6?"DISCOVERY":rl_titles[lab_tools[i]];
            if(on)rect(BOX(0,y,160,11),C_OR);
            text(AT(T_,MID,9,y+9,14),digit,on?C_BG:C_CY);
            text(AT(T_,LEFT,20,y+9,138),label,on?C_BG:C_FG);
        }
        text(AT(T_,RIGHT,156,24+lab_choice*11,10),">",C_BG);
        hint="1-9 Open    EXIT Back";
    }else if(r->tab==RL_MAP || r->tab==RL_FIND){
        int map=r->tab==RL_MAP;
        int i=map?r->row:rl_rank(r,r->rank,&ranked);
        p=b;
        if(map){
            RLCount history=rl_sum(r,i);
            if(history.total){
                unsigned pct=100*history.busy/history.total;
                p=!pct && history.busy?rl_str(b,"<1"):dec(b,pct,1);
            }else p=rl_str(b,"--");
            p=rl_str(p,"% / ");
        }
        rl_str(dec(p,rl_minutes[r->window],1)," min");
        if(pair_set){
            p=dec(rl_str(b,"A "),pair_row[0]+1,2);

            text(AT(T_,RIGHT,156,11,101),b,RL_MARK);
        }else if(map && r->mode==1 && r->history_bars==2 && i<RL_CAP){
            int peak=r->peak_row;
            if(r->last_peak){
                int offset=r->bank && r->bank<RL_ZONE?(r->bank-1)*RL_CAP:0;
                p=dec(rl_str(b,peak<0?"LAST ":"PEAK "),r->last_peak+offset,2);
                int db=r->pass_dbm[r->last_peak-1];
                if(db<0)dec(rl_str(p," -"),-db,1);
            }
            else rl_str(b,peak==-2?"NO CLEAR PEAK":"--");
            text(AT(T_,RIGHT,156,11,101),b,RL_MARK);
        }else text(AT(T_,RIGHT,156,11,map?98:45),b,C_FG);
        hint="UP/DN Select    * # Time";
        if(i<0)rl_text(57,"Need 20 samples per row",C_DIM);
        else{
            RLCount c=rl_sum(r,i);
            int base=r->bank>=RL_ZONE?0:r->bank?(r->bank-1)*RL_CAP:0;
            p=dec(rl_str(b,i<RL_CAP?(!r->bank?"PMR ":r->bank<RL_ZONE?"LPD ":"CH "):"PIN "),i<RL_CAP?base+i+1:i-RL_CAP+1,2);
            if(r->bank>=RL_ZONE && i<RL_CAP){
                p=dec(rl_str(p,"/"),r->used,2);
                rl_str(rl_str(p,"  "),zname(r->bank-RL_ZONE));
            }
            if(!map && r->bank<RL_ZONE)rl_str(p,"   Ranked by busy %");
            if(map){
                /* Shape and luminance carry all information, including on a
                   monochrome display. Keep the four PINs on their own page. */
                int pin=i>=RL_CAP,n=pin?4:zoom?zoom:rl_width(r);
                int first=pin?RL_CAP:window_first(r,n);
                if(r->mode && !pin){
                    dec(rl_str(dec(b,base+i+1,2)," / "),base+rl_width(r),2);
                    text(AT(N_,LEFT,4,28,88),b,C_FG);
                }else text(AT(T_,LEFT,4,27,152),b,C_FG);
                if(r->mode==1){
                    int fresh=r->fresh>>i&1,active=r->signal>>i&1;
                    if(fresh && active)rect(BOX(94,16,65,14),RL_MARK);
                    text(AT(T_,MID,126,27,64),!fresh?"WAIT":active?"BUSY NOW":"CLEAR NOW",fresh && active?C_BG:C_FG);
                }
                if(rl_freq(r,i)){
                    rl_str(decimal(b,rl_freq(r,i),7,1000000)," MHz");
                    rl_text(40,b,C_FG);
                    if(r->mode==2){
                        if(r->listen_db)rl_str(dec(rl_str(b,"-"),-r->listen_db,1)," dBm");
                        else rl_str(b,"-- dBm");
                    }else if(r->mode==1 && !pin && (r->fresh>>i&1)){
                        int v=!water && r->history_bars==2 && r->last_peak?r->pass_dbm[i]:r->dbm[i];
                        rl_str(dec(rl_str(b,v<0?"-":""),v<0?-v:v,1)," dBm");
                    }else dec(rl_str(b,"N="),c.total,1);
                    text(AT(T_,RIGHT,156,40,60),b,RL_TRACE);
                }else rl_text(40,"Empty - MENU pin RX",C_DIM);
                if(water){
                    draw_water(r,first,n);
                    hint=water_shift==0?"2 Speed 1x    5 Back":water_shift==1?"2 Speed 1/2   5 Back":
                         water_shift==2?"2 Speed 1/4   5 Back":"2 Speed 1/8   5 Back";
                }else{
                int focus=r->mode==1 && r->history_bars==2 && !pin;
                if(focus)draw_focus(r,first,n);
                for(int j=0;j<n;j++){
                    int k=first+j,x=bar_x(j,n),w=bar_width(j,n);
                    if(!focus){
                        RLCount a=rl_sum(r,k);
                        if(!rl_freq(r,k))rect(BOX(x,71,w,2),C_DIM);
                        else{
                            /* No observations: empty track. Confirmed idle: baseline.
                               Even a single busy sample remains visible. */
                            rect(BOX(x,58,w,30),C_LINE);
                            if(r->mode==2 && k==i){
                                if(r->listen_db){
                                    int y=trace_y(r->listen_db,-105);
                                    rect(BOX(x,y,w,88-y),RL_TRACE);
                                }
                            }else if(r->mode==1 && !r->history_bars && !pin){
                                if(r->fresh>>k&1){
                                    int h=(r->dbm[k]-zone_water()->floor+12)/2;
                                    h=h<1?1:h>30?30:h;
                                    rect(BOX(x,88-h,w,h),RL_TRACE);
                                }
                            }else if(a.total){
                                int h=(30*a.busy+a.total/2)/a.total;
                                if(h<3)h=a.busy?3:1;
                                rect(BOX(x,88-h,w,h),r->mode==2?C_DIM:RL_TRACE);
                            }
                            if(r->mode==1 && (r->fresh>>k&1)){
                                if(r->signal>>k&1)rect(BOX(x,45,w,10),RL_MARK);
                                else rect(BOX(x,50,w,1),C_DIM);
                            }
                        }
                    }
                    if(k==i)for(int y=0;y<4;y++)rect(BOX(x+w/2-y,90+y,1+2*y,1),C_YE);
                }
                if(auto_rx && i<RL_CAP && !pair_set){
                    const struct ZoneStat *z=&r->stats[i];
                    p=rl_str(dec(b,z->calls,1),"x ");
                    if(z->calls){
                        p=rl_str(dec(p,(now-z->last)/1000,1),"s ");
                        if(z->tone&32768)rl_str(dec(rl_str(p,"D"),z->tone&32767,3),"N");
                        else if(z->tone)rl_str(decimal(p,z->tone,2,10),"Hz");
                    }else rl_str(p,"No calls");
                    rl_text(108,b,z->calls?C_YE:C_DIM);
                }else if(r->mode==1){
                    rl_text(108,"RX",RL_TRACE);
                    for(int j=0;j<32;j++){
                        int high=j<r->points && (r->recent>>j&1);
                        rect(BOX(152-4*j,high?99:108,3,high?10:1),j<r->points?RL_TRACE:C_LINE);
                    }
                }else rl_text(108,r->mode==2?"Live RX   Map paused":"3/9 Zone    * # Time",C_FG);
                hint=duo.state?"1 Back    7 Auto off":pair_set?"4 Set B / cancel":r->mode==2?(pin?"1 Stop   MENU Stop":"1 Scan   MENU Stop"):r->mode && r->bank>=RL_ZONE?"4 A/B   6 Pri   7 Auto":r->mode?"0 RX  5 Water  7 Auto":i<RL_CAP?"MENU Run   1 Listen":"MENU Pin   1 Listen";
                }
                if(!water && r->mode==1 && !pair_set && (pass_ms || priority || zoom)){
                    p=b;
                    if(priority)p=rl_str(dec(rl_str(p,"P"),base+priority,2),"  ");
                    if(zoom)p=rl_str(dec(rl_str(dec(p,base+first+1,2),"-"),base+first+n,2),"  ");
                    if(pass_ms){
                        p=rl_str(dec(p,pass_ms,1)," ms  ");
                        rl_str(dec(p,(1000u*rl_width(r)+pass_ms/2)/pass_ms,1)," ch/s");
                    }else rl_str(p,"Measuring");
                    hint=b;
                }
            }else{
                rl_text(29,b,C_FG);
                if(rl_freq(r,i))rl_frequency(rl_freq(r,i),49);
                else rl_text(48,"Empty - MENU pin RX",C_DIM);
                p=dec(rl_str(b,"Samples  "),c.total,1);
                if(c.total){
                    unsigned pct=100*c.busy/c.total;
                    p=rl_str(p,"    ");
                    rl_str(!pct && c.busy?rl_str(p,"<1"):dec(p,pct,1),"% busy");
                }
                rl_text(64,b,c.total?C_GR:C_DIM);
                rl_text(92,"RX statistics only",C_DIM);
            }
        }
    }else if(r->tab==RL_LOG && !disc && !air_detail){
        unsigned first=r->offset/6*6;
        rl_str(dec(b,r->count,1),air_record?"  REC":r->mode?"  RX":"");text(AT(T_,RIGHT,156,11,71),b,air_record?C_OR:C_YE);
        for(unsigned j=first;j<first+6 && j<r->count;j++){
            const RLCall *a=&r->calls[(r->head+RL_CALLS-1-j)%RL_CALLS];
            int y=28+(j-first)*16;
            if(j==r->offset){
                rect(BOX(0,y-12,160,16),C_LINE);
                rect(BOX(0,y-12,3,16),C_YE);
            }
            if(air_writing(a->event,a->hz))rect(BOX(61,y-8,7,7),C_OR);
            else if(air_has(a->event,a->hz)){
                for(int k=0;k<5;k++)rect(BOX(61+k,y-9+k,1,9-2*k),C_GR);
            }else rect(BOX(61,y-5,6,1),C_DIM);
            unsigned f=a->hz-446006250u;
            if(f<=187500 && !(f%12500))dec(rl_str(b,"PMR "),1+f/12500,2);
            else decimal(b,a->hz/100,4,10000);
            text(AT(T_,LEFT,6,y,54),b,C_FG);
            if(a->mode==3)rl_str(b,"DMR");
            else if(a->sub&32768)rl_str(dec(rl_str(b,"D"),a->sub&32767,3),"N");
            else if(a->sub)decimal(b,a->sub,2,10);
            else rl_str(b,"FM");
            text(AT(T_,LEFT,73,y,43),b,C_CY);
            unsigned t=a->span/1000;
            if(a->span<100)rl_str(b,"<0.1s");
            else if(t<100)rl_str(dec(rl_str(dec(b,t,1),"."),a->span/100%10,1),"s");
            else rl_str(dec(b,t<3600?t/60:t/3600,1),t<3600?"m":"h");
            text(AT(T_,RIGHT,156,y,38),b,C_YE);
        }
        if(!r->count)rl_text(60,r->mode?(r->bank>=RL_ZONE?"Scanning zone":"Scanning PMR 01-16"):"No calls yet",C_DIM);
        const RLCall *sel=&r->calls[(r->head+RL_CALLS-1-r->offset)%RL_CALLS];
        int playable=r->count && air_has(sel->event,sel->hz);
        hint=r->mode?(air_record?"0 Stop  5 Off  7 Disc":"0 Stop  5 Rec  7 Disc"):
            playable?"0 Scan  2 Play  5 Rec  7 Disc":"0 Scan  5 Rec  7 Disc";
    }else if(r->tab==RL_HISTORY){
        const RLHistory *h=&r->history;
        if(!h->count)rl_text(60,"No ARTS contact yet",C_DIM);
        else{
            const RLLink *a=rl_link(h,h->offset);
            dec(rl_str(dec(b,h->offset+1,1),"/"),h->count,1);
            text(AT(T_,RIGHT,156,11,45),b,C_YE);
            p=dec(rl_str(b,a->lost?"OUT   CH ":"IN   CH "),a->channel+1,1);
            if(!h->offset && h->tracking)rl_str(p,"   LIVE");
            rl_text(29,b,a->lost?C_OR:C_GR);
            rl_frequency(a->hz,49);
            rl_str(dec(rl_str(b,"Start +"),rl_seconds(a->start,a->wraps),1)," s");
            rl_text(64,b,C_FG);
            rl_str(decimal(rl_str(b,a->lost?"Gap ":"In range "),a->span/100,2,10),
                   a->span==UINT32_MAX?" s+":" s");
            rl_text(79,b,C_YE);
            int pct=rl_percent(h,a);
            if(pct>=0)rl_str(dec(rl_str(b,"In range "),pct,1),"% of history");
            rl_text(97,pct>=0?b:"In range --",C_CY);
        }
        hint="UP/DN Browse   EXIT Back";
    }else{
        int log=r->tab==RL_LOG;
        const Discovery *q=&discovered[disc_pos];
        const RLCall *a=disc?&q->last:log?&r->calls[(r->head+RL_CALLS-1-r->offset)%RL_CALLS]:&r->live;
        if(disc){
            dec(rl_str(dec(b,disc_pos+!!disc_count,1),"/"),disc_count,1);
            text(AT(T_,RIGHT,156,11,45),b,C_YE);
            hint=r->mode?(air_record?"0 Stop  5 Off  7 Log":"0 Stop  5 Rec  7 Log"):"0 PMR  1 Zone  5 Rec  7 Log";
        }else if(log){
            dec(rl_str(dec(b,r->offset+!!r->count,1),"/"),r->count,1);
            text(AT(T_,RIGHT,156,11,40),b,C_YE);
            hint=r->mode?"0 Stop  EXIT List":"MENU Pin  EXIT List";
        }
        if(!(disc?disc_count:log?r->count:r->valid))rl_text(60,log?"No calls yet":"Awaiting valid RX",C_DIM);
        else{
            rl_frequency(a->hz,34);
            p=rl_str(b,a->mode==3?"DMR   ":disc && !q->wide?"NFM   ":"FM   ");
            rl_str(dec(rl_str(p,log?"Peak -":"RSSI -"),a->peak,1)," dBm");
            rl_text(49,b,C_GR);
            if(disc){
                p=rl_str(dec(b,q->calls,1),q->calls==1?" call  ":" calls  ");
                if(q->total<100)*p++='<';
                p=dec(p,q->total/1000,1);
                if(q->total<100000){*p++='.';p=dec(p,q->total<100?1:q->total/100%10,1);}
                rl_str(p,"s");
                rl_text(63,b,C_YE);
            }else if(log){
                unsigned t=rl_seconds(a->start,a->wraps);
                p=dec(rl_str(b,"+"),t/3600,2);*p++=':';p=dec(p,t/60%60,2);*p++=':';
                rl_str(dec(rl_str(dec(p,t%60,2),"   "),a->span,1),
                       a->span==UINT32_MAX?" ms+":" ms");
                rl_text(63,b,C_YE);
            }else rl_text(63,r->busy?"Busy   Noise/SNR --":"Idle   Noise/SNR --",C_YE);
            if(a->slot){
                dec(rl_str(dec(rl_str(b,"ID "),a->from,1),a->kind==3?"  To ":"  TG "),a->to,1);
                rl_text(79,b,C_FG);
                dec(rl_str(dec(rl_str(b,"CC "),a->cc,1),"    TS "),a->slot,1);
                rl_text(93,b,C_CY);
            }else{
                unsigned sub=a->sub;
                p=b;
                if(disc && !sub && q->previous_sub){
                    sub=q->previous_sub;
                    p=rl_str(b,"LAST ");
                }
                if(sub&0x8000){
                    p=rl_str(dec(rl_str(p,"DCS "),sub&32767,3),"N");
                    if(sub>>16)rl_str(dec(rl_str(p," / "),sub>>16,3),"I");
                }else if(sub)rl_str(decimal(rl_str(p,"CTCSS "),sub,2,10)," Hz");
                else rl_str(p,a->mode==3?"ID / TG / CC / TS --":"CTCSS / DCS --");
                rl_text(79,b,a->sub?C_FG:sub?C_YE:C_DIM);
            }
            if(disc){
                if(!a->slot){
                    unsigned w=q->calls>30?30:q->calls;
                    for(unsigned j=0;j<w;j++)rect(BOX(4+5*j,87,4,5),C_CY);
                }
                p=rl_str(b,q->known?"KNOWN":"NEW");
                rl_str(p,!r->mode && air_has(a->event,a->hz)?"  2 Play  * Add":r->mode?"  UP/DN Browse":"  * Add");
                rl_text(108,b,q->known?C_DIM:C_GR);
            }else if(!log)rl_text(108,"Offset --    Deviation --",C_DIM);
#ifdef RL_LAST
            else if(r->mode)rl_text(108,r->bank>=RL_ZONE?"ZONE":"PMR 01-16",C_CY);else if(r->saving){
                rl_str(dec(rl_str(b,"Saving call "),r->saving-1,1),"%");
                rl_text(108,b,C_YE);
            }
            else if(air_has(a->event,a->hz))rl_text(108,"2 Play audio",C_GR);
            else rl_text(108,a->audio?"1 Saved   2 Play / stop":"1 Save last call",C_YE);
#endif
        }
    }
    if(r->pending){
        if(r->tab==RL_LOG)page_scroll(r->row-RL_CAP,1,4,98);
    }else if(r->tab==RL_LOG){
        if(disc)page_scroll(disc_pos,1,disc_count,98);
        else if(air_detail)page_scroll(r->offset,1,r->count,98);
        else page_scroll(r->offset/6,1,(r->count+5)/6,98);
    }else if(r->tab==RL_HISTORY)page_scroll(r->history.offset,1,r->history.count,98);
    else if(ranked)page_scroll(r->rank%ranked,1,ranked,98);
    rect(BOX(0,113,160,15),C_PAN);
    rl_text(124,hint,C_CY);
}
#endif
