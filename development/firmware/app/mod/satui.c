#include "satui.h"
#include "../ui/pages.h"
static void edit_date(SatUI *s){
    s->day=s->start/86400;
    s->digits=s->input=s->armed=s->error=0;
    s->mode=SU_DATE;
}
void su_open(SatUI *s,const uint8_t *p,uint32_t len){
    s->record=s->notified=0;s->alert=2;s->radio_view=0;s->mode=SU_EMPTY;s->notified=s->armed=0;
    int n=p?sat_validate(p,len):-1;
    if(n<=0)return;
    s->plan=p;s->count=n;s->index=0;
    s->start=sat_word(p+4);s->end=sat_word(p+8);
    for(int i=0;i<3;i++)s->site[i]=(int32_t)sat_word(p+12+i*4);
    edit_date(s);
}
static int current(const SatUI *s,SatView *v){
    int phase=sat_view(sat_record(s->plan,s->index),s->utc,v);
    /* 3 keeps active geometry but blocks tuning and MENU until in band. */
    return phase==1 && !sat_band(v->hz+v->delta)?3:phase;
}
/* Update at least once per millis wrap. Never re-arm on selection or rollover. */
uint32_t su_target(SatUI *s,uint32_t ms){
    if(s->mode!=SU_SITE && s->mode!=SU_PASS)return 0;
    unsigned dt=(ms-s->anchor)/1000;
    if(dt>=s->end-s->utc){
        s->notified=s->armed=0;s->mode=SU_EXPIRED;return 0;
    }
    s->anchor+=dt*1000;s->utc+=dt;
    if(s->mode!=SU_PASS || !s->armed)return 0;
    SatView v;
    int phase=current(s,&v);
    /* Keep preview intact. An invalid target follows the LOS restore path. */
    if(!phase)return 0;
    uint32_t hz=v.hz+v.delta;
    if(phase==1)return hz;
    s->notified=s->armed=0;
    return 0;
}
void su_key(SatUI *s,unsigned key,uint32_t ms){
    su_target(s,ms);
    if(s->mode==SU_PASS && (key==1 || key==2 || key==5)){
        s->alert=s->alert==key?0:key;s->notified=0;return;
    }
    if(s->mode==SU_PASS && key==8){s->record^=1;return;}
    if(s->mode==SU_PASS && key==0){s->radio_view^=1;return;}
    if(key==SU_EXIT){s->mode=SU_LEAVE;s->notified=s->armed=0;return;}
    int next=key==SU_NEXT,turn=next||key==SU_PREV;
    if(s->mode==SU_DATE){
        unsigned a=s->start/86400,b=(s->end-1)/86400;
        s->error=0;
        if(turn)s->day=next?(s->day==b?a:s->day+1):(s->day==a?b:s->day-1);
        if(key<10 && s->digits<6){s->input=s->input*10+key;s->digits++;}
        if(key==SU_STAR && s->digits){s->digits--;s->input/=10;}
        if(key==SU_OK){
            unsigned h=s->input/10000,m=s->input/100%100,r=s->input%100;
            unsigned t=s->day*86400+h*3600+m*60+r;
            if(s->digits!=6||h>=24||m>=60||r>=60||t<s->start||t>=s->end){
                s->error=1;return;
            }
            s->utc=t;s->anchor=ms;s->mode=SU_SITE;
        }
    }else if((s->mode==SU_SITE && key==SU_OK) || (s->mode==SU_PASS && key==SU_STAR)){
        s->mode=SU_PASS;s->notified=s->armed=0;s->index=0;
        /* Validated SAT1. AOS is sorted, LOS need not be. Keep the last
           record if all have ended. Skip samples without interpolation. */
        const uint8_t *r=s->plan+28;
        while(s->index+1<s->count){
            if(sat_word(r+4)+(r[8]+256u*r[9])>s->utc)break;
            r+=20+7*(r[18]+256u*r[19]);
            s->index++;
        }
    }else if(s->mode==SU_PASS && turn){
        s->notified=s->armed=0;
        s->index=next?(s->index+1)%s->count:(s->index?s->index:s->count)-1;
    }else if(s->mode==SU_PASS && key==SU_OK){
        SatView v;
        if(current(s,&v)<2 && !(v.flags&9))s->armed^=1;
    }else if(key==SU_HASH && (s->mode==SU_PASS||s->mode==SU_SITE||s->mode==SU_EXPIRED))
        edit_date(s);
}
static char *clock_str(char *b,unsigned t){
    char *p=dec(b,t/3600,2);*p++=':';p=dec(p,t/60%60,2);*p++=':';dec(p,t%60,2);
    return b;
}
static char *date_str(char *b,unsigned d){
    unsigned y=1970,m=1;
    for(;;y++){
        unsigned n=365+(!(y%4)&&(y!=2100));
        if(d<n)break;
        d-=n;
    }
    for(;;m++){
        unsigned n=m==2?28u+(!(y%4)&&(y!=2100)):30+((0xad5u>>(m-1))&1);
        if(d<n)break;
        d-=n;
    }
    char *p=dec(b,y,4);*p++='-';p=dec(p,m,2);*p++='-';dec(p,d+1,2);
    return b;
}
/* Integer sine, azimuth in tenths. Bhaskara approximation. */
static int axis(int az,int radius){
    az%=3600;
    int x=az%1800,k=x*(1800-x);
    return (az<1800?1:-1)*((4*k*radius+(4050000-k)/2)/(4050000-k));
}

#define GOLD RGB(0xffcd4c)
typedef struct {int x,y;} Pt;
static Pt sky(int az,int el,int cy){
    int r=((900-el)*(cy==54?32:23)+450)/900;
    return (Pt){37+axis(az,r),cy-axis(az+900,r)};
}
static void mark(Pt a,int r,unsigned color){
    rect(BOX(a.x-r,a.y-r,2*r+1,2*r+1),color);
}
/* Each octant shares a midpoint circle. No angular sampling gaps. */
static void ring(int cy,int radius,unsigned color){
    int x=radius,y=0,e=1-radius;
    while(y<=x){
        for(int i=0;i<8;i++){
            int u=i&1?x:y,v=i&1?y:x;
            fb[(cy+(i&2?-v:v))*W_+37+(i&4?-u:u)]=color;
        }
        y++;
        if(e<0)e+=2*y+1;
        else{x--;e+=2*(y-x)+1;}
    }
}
/* Carry dash phase across samples, including diagonal and vertical runs. */
static void segment(Pt a,Pt b,int past,unsigned *step){
    int dx=b.x-a.x,dy=b.y-a.y;
    int x=dx<0?-dx:dx,y=dy<0?-dy:dy,n=x>y?x:y;
    int err=n/2;
    for(int i=0;i<n;i++){
        if(x>=y)a.x+=dx<0?-1:1;
        else a.y+=dy<0?-1:1;
        err-=x>=y?y:x;
        if(err<0){
            if(x>=y)a.y+=dy<0?-1:1;
            else a.x+=dx<0?-1:1;
            err+=n;
        }
        uint16_t *q=fb+a.y*W_+a.x;
        if(past){
            if(((*step)++&3)<2)*q=RGB(0xbed0da);
        }else{
            int side=x>=y?W_:1;
            if(q[side]!=RGB(0x39fff0))q[side]=RGB(0x128990);
            *q=RGB(0x39fff0);
        }
    }
}
static unsigned le(const uint8_t *p){return p[0]+256u*p[1];}
static void charts(const SatUI *s,const SatView *v,int phase){
    int cy=s->radio_view?87:54;
    int r=s->radio_view?23:32;
    unsigned step[3]={0};
    rect(BOX(37-r,cy,r*2+1,1),RGB(0x30485e));
    rect(BOX(37,cy-r,1,r*2+1),RGB(0x30485e));
    ring(cy,r,RGB(0x7294b1));
    ring(cy,r/2,RGB(0x405e78));
    mark((Pt){37,cy},1,C_DIM);
    if(!s->radio_view)for(int y=34;y<=74;y+=40){
        rect(BOX(81,y,75,21),RGB(0x0b2134));
        for(int x=100;x<155;x+=18)rect(BOX(x,y,1,21),RGB(0x203e53));
        rect(BOX(81,y+10,75,1),RGB(0x4a697e));
    }
    const uint8_t *p=sat_record(s->plan,s->index);
    int n=le(p+18),span=le(p+8);
    Pt last[3]={{0,0}},here[3]={{0,0}};
    int count=s->radio_view?1:3;
    unsigned t=phase==0?0:phase==2?span-1u:s->utc-v->aos;
    p+=20;
    for(int i=0;i<=n;i++,p+=7){
        int cursor=i==n;
        unsigned off=cursor?t:le(p);
        int az=cursor?v->az:(int)le(p+2),el=cursor?v->el:p[4]*5;
        int rate=cursor?v->rate:(int16_t)le(p+5);
        int x=81+off*74/span;
        Pt pts[3]={sky(az,el,cy),{x,54-el/45},{x,84+rate/900}};
        for(int j=0;j<count;j++){
            if(cursor)here[j]=pts[j];
            else{
                if(i){
                    if(off>t && le(p-7)<t){
                        Pt split=j==0?sky(v->az,v->el,cy):(Pt){81+t*74/span,j==1?54-v->el/45:84+v->rate/900};
                        segment(last[j],split,1,&step[j]);
                        last[j]=split;
                    }
                    segment(last[j],pts[j],off<=t,&step[j]);
                }
                last[j]=pts[j];
            }
        }
        if(cursor)break;
    }
    for(int j=0;j<count;j++){
        Pt h=here[j];
        int size=j?1:2;
        mark(h,size+1,C_BG);
        unsigned color=phase&1?GOLD:C_OR;
        mark(h,size,color);
        if(!j){
            rect(BOX(h.x-1,h.y-3,3,7),color);
            rect(BOX(h.x-3,h.y-1,7,3),color);
            mark(h,0,C_BG);
        }
    }
}
#define L(x,y,w,s,c) text(AT(T_,LEFT,x,y,w),s,c)
#define CENTER(y,s,c) text(AT(T_,MID,80,y,158),s,c)
static char *signed_num(char *b,int v,unsigned scale){
    *b=v<0?'-':'+';
    decimal(b+1,v<0?-v:v,scale?7:1,scale);
    return b;
}
void su_draw(const SatUI *s){
    char b[20];
    rect(BOX(0,0,160,128),C_BG);
    rect(BOX(0,0,160,15),C_PAN);
    if(s->mode!=SU_PASS){
        CENTER(11,"SATELLITES",C_CY);
        if(s->mode==SU_DATE){
            unsigned start=s->start/86400;
            page_scroll(s->day-start,1,(s->end-1)/86400-start+1,98);
            CENTER(30,"Turn to select UTC date",C_DIM);
            text(AT(N_,MID,80,50,158),date_str(b,s->day),C_FG);
            dec(b,s->input,s->digits);
            for(unsigned i=s->digits;i<6;i++)b[i]='_';
            b[6]=0;
            text(AT(N_,MID,80,71,158),b,C_CY);
            CENTER(89,s->error?"Invalid or outside plan":"Enter UTC   HHMMSS",C_OR);
            CENTER(106,"* Delete    MENU Set",C_FG);
        }else if(s->mode==SU_SITE){
            CENTER(29,clock_str(b,s->utc%86400),C_CY);
            for(int i=0;i<3;i++){
                L(12,46+i*15,38,i==0?"Lat":i==1?"Lon":"Alt m",C_DIM);
                L(52,46+i*15,105,signed_num(b,s->site[i],i==2?0:1000000),C_FG);
            }
            CENTER(94,clock_str(b,s->utc%86400),C_CY);
            CENTER(108,"MENU Accept   # Set UTC",C_FG);
        }else CENTER(65,s->mode==SU_LEAVE?"Returning to RX":s->mode==SU_EXPIRED?"Plan ended   # UTC":"No valid passes",C_OR);
        CENTER(124,"EXIT Back",C_DIM);
        return;
    }
    SatView v;
    int phase=current(s,&v);

    b[0]='#';dec(b+1,v.norad,1);
    L(3,11,45,v.norad==25544?"ISS":b,C_CY);
    L(49,11,48,s->record?"8 REC":v.profile==0?"Voice":v.profile==1?"APRS":"Other",s->record?C_OR:C_FG);
    L(101,11,58,clock_str(b,s->utc%86400),C_CY);
    charts(s,&v,phase);
    int pro=s->radio_view;
    L(34,pro?62:20,10,"N",C_FG);
    decimal(b,v.hz+v.delta,9,1000000);
    text(AT(pro?M_:N_,pro?MID:LEFT,pro?80:3,pro?37:112,pro?158:103),b,C_FG);
    signed_num(b,v.delta,0);
    if(pro){
        L(23,51,55,"Doppler",C_FG);L(130,51,22,"Hz",C_CY);
        L(81,51,70,b,C_CY);
    }else{
        L(81,69,67,b,C_CY);L(139,69,17,"Hz",C_CY);
    }
    b[0]='A';b[1]='Z';b[2]=' ';dec(b+3,v.az/10,3);
    L(pro?74:2,pro?69:99,52,b,C_FG);
    b[0]='E';b[1]='L';dec(b+3,v.el/10,2);
    L(pro?118:81,pro?69:28,38,b,C_FG);
    char *p=dec(b,s->index+1,1);*p++='/';dec(p,s->count,1);
    text(AT(T_,RIGHT,156,pro?111:28,42),b,C_FG);
    b[0]=phase?'L':'A';b[1]='-';
    clock_str(b+2,(phase?v.los:v.aos)-s->utc);
    text(AT(pro?N_:T_,RIGHT,156,pro?91:111,pro?93:64),phase==2?"Ended":b,GOLD);
    page_scroll(s->index,1,s->count,98);
    rect(BOX(0,115,160,13),C_PAN);
    L(3,125,44,pro?"0 Lab":"0 Radio",C_CY);
    if(!phase && !(v.flags&9) && (s->utc&2)){
        char *q=dec(b,s->alert,1);*q++='m';*q=0;
        L(47,125,41,"1/2/5",C_DIM);
        L(85,125,30,s->alert?b:"Off",GOLD);
        L(120,125,40,"8 Rec",C_FG);return;
    }
    text(AT(T_,RIGHT,157,125,108),v.flags&1?"Old TLE - preview":v.flags&8?"Future TLE - preview":
           phase==3?"RX out of band":s->armed?"Auto RX  MENU Stop":phase==2?"Turn  * Now":"MENU Auto  # UTC",s->armed?C_GR:C_OR);
}
