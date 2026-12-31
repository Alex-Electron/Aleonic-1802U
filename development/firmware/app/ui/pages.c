/* Drawing of all pages; positions, sizes and colours are those of Design-A/pages.py */
#include "parts.h"
#define END (W_*64)
static __attribute__((noinline)) char *cat(char *p,const char *s){ while((*p=*s++))p++; return p; }
/* the largest of XL (if allowed), M and N that has all characters of s and keeps it within max */
static int fit(int i,const char *s,int max){
    for(;i<N_;i+=i?1:M_){
        const char *q=s;
        const Font *f=fonts+i;
        if(!s)break;
        for(;*q;q++){ unsigned k=(uint8_t)*q-f->first; if(k>=f->count || !f->g[k].adv)break; }
        if(!*q && width(i,s)<=max)break;
    }
    return i;
}
/* two texts on one line, the last field of AT is the right end; the left one is cut where the right one begins. Returns the end of the space left of the right one */
static __attribute__((section(".ui_pair"))) int pair(uint32_t p,const char *l,uint16_t lc,const char *r,uint16_t rc){
    int x=p&255,w=text((p&0xff00ff00)|(uint32_t)RIGHT<<24|(uint32_t)x<<16|120,r,rc);
    if(w)x-=w+2;
    text((p&0xffffff00)|(uint32_t)(x-(int)(p>>16&255)),l,lc);
    return x;
}
/* the same with the colours of the design where the caller gives none */
static void line(uint32_t at,const Pair *p,uint16_t lc,uint16_t rc){ if(p)pair(at,p->l,p->lc?p->lc:lc,p->r,p->rc?p->rc:rc); }
void page_foot(const Pair *p){ line(AT(T_,LEFT,3,125,157),p,C_DIM,C_DIM); }
/* CTCSS or DCS in the free row under the bars. It may cover the top of the levels: drawn after them, with a dark edge */
static void tone_row(uint32_t at,const char *tone,int active){
    if(!tone)return;
    text(at-AT(0,0,1,0,0),tone,C_BG); text(at+AT(0,0,1,0,0),tone,C_BG); text(at+DOWN(1),tone,C_BG);
    text(at,tone,active?C_GR:C_DIM);
}
/* Narrow 3x7 figures for a full scan header plus charge mark. */
static void compact_pct(int right,const char *s,uint16_t color){
    static const uint8_t columns[][3]={
        {127,65,127},{66,127,64},{121,73,79},{73,73,127},{15,8,127},
        {79,73,121},{127,73,121},{1,1,127},{127,73,127},{79,73,127},{49,8,70}
    };
    int x=right;
    const char *end=s;while(*end)end++;
    while(end!=s){
        char ch=*--end;
        const uint8_t *g=columns[ch=='%'?10:ch-'0'];
        x-=3;
        for(int j=0;j<3;j++)for(int i=0;i<7;i++)
            if(g[j]&(1<<i))fb[(3+i)*W_+x+j]=color;
        x--;
    }
}
/* clears the page and draws the top line; c: tag colour if the caller left it out, or in any case with ALWAYS */
void page_head(const Head *h,int c){
    rect(BOX(0,0,W_,H_),C_BG);
    if(!h)return;
    int x=3*64,b=h->battery,mark=h->charge==1 || h->charge==2;
    if(h->tag){
        x=put(T_,0,NOWHERE,h->tag,0,90*64);
        rect(BOX(0,0,((x+32)>>6)+7,13),c<ALWAYS && h->c?h->c:c);
        text(AT(T_,LEFT,3,10,91)|HALF,h->tag,C_BG);
        x+=13*64;
    }
    int gap=7;
    if(h->volume && h->volume<=101 && b!=255){
        /* Reserve the full 100% width to keep other labels stationary. */
        int right=130, vx=99, used=(x+32)/64, count=0;
        for(int i=0;i<3;i++)if(h->info[i]){used+=width(T_,h->info[i]);count++;}
        if(!mark && used+gap*count>vx){right=139;vx=108;}
        while(gap>3 && used+gap*count>vx)gap--;
        if(used+gap*count>vx && h->tag){ x-=3*64;used-=3; }
        int small=used+gap*count>vx;
        if(small)vx=right-24;
        if(used+gap*count<=vx){
            char pct[5],*end=dec(pct,h->volume-1,1);
            *end++='%';*end=0;
            uint16_t color=h->volume==1?C_OR:C_CY;
            static const uint8_t icon[]={8,24,58,121,121,121,58,24,8};
            for(int y=0;y<9;y++)for(int j=0;j<7;j++)
                if(icon[y]&(64>>j))fb[(y+2)*W_+vx+j]=color;
            if(small)compact_pct(right,pct,color);
            else text(AT(T_,RIGHT,right,10,23),pct,color);
        }else{if(h->tag)x+=3*64;gap=7;}
    }
    for(int i=0;i<3;i++)if(h->info[i]){
        uint16_t f=h->ic[i]?h->ic[i]:C_FG; int e=b==255?END:(mark?130:139)*64;
        if(h->inv>>i&1){ int w=((put(T_,x,NOWHERE,h->info[i],0,e)+63)>>6)-(x>>6); rect(BOX((x>>6)-2,1,w+3,11),f); f=C_BG; }
        x=put(T_,x,10,h->info[i],f,e)+gap*64;
    }
    if(b<255){
        if(b>100)b=100;
        text(AT(T_,LEFT,141,10,W_),"\x7f",C_DIM);
        /* 11 x 4 pixels: keep the mark outside the gauge. */
        int columns=(b*11+50)/100;
        if(b>0 && !columns)columns=1;
        if(b<100 && columns==11)columns=10;
        uint16_t fill=b<=25?C_RD:mark?C_GR:C_DIM;
        if(columns)rect(BOX(143,5,columns,4),fill);
        if(mark){
            static const uint8_t bolt[]={6,12,24,48,126,12,24,48,96};
            for(int y=0;y<9;y++)for(int x=0;x<8;x++)if(bolt[y]&(128>>x))
                fb[(2+y)*W_+132+x]=C_YE;
        }
    }
}
/* "MMM.kkk"; returns the two digits of 10 Hz, which are left two places behind it */
char *page_mhz(char *p,uint32_t hz){
    p=decimal(p,hz/10,8,100000);
    p[1]=0; p[0]=p[-1]; p[-1]=p[-2]; p[-2]=0;
    return p-1;
}
/* frequency and the line under it; a green one has the line in black on a cyan strip */
static void tuned(uint32_t hz,uint16_t c,const char *name,const char *right,unsigned status){
    char b[14];
    int nc=C_CY,rc=c==C_RD?C_FG:C_DIM,x1=157;
    const char *rest=page_mhz(b,hz);
    int x=5+text(AT(XL_,LEFT,3,50,150),b,c);
    text(AT(M_,LEFT,x,50,W_-x),rest,c==C_FG?C_OR:c);
    if(c==C_GR){ rect(BOX(0,56,W_,17),C_CY); nc=rc=C_BG; x1=156; }
    if(status){
        /* Status = 1 + decoder percentage. Flash only the critical background. */
        int pct=(status&127)-1;
        uint16_t col=pct<=2?C_GR:pct<=10?C_YE:pct<=25?C_OR:C_RD;
        int end=x1-text(AT(N_,RIGHT,x1,69,60),right,rc)-3;
        cat(dec(cat(b,"DEC "),pct,0),"%");
        int w=width(T_,b)+6;
        rect(BOX(end-w,57,w,15),status&128?C_BG:col);
        text(AT(T_,LEFT,end-w+3,68,w),b,status&128?C_RD:C_BG);
        /* Keep the caller readable when the timer and DEC share this row. */
        int available=end-w-6;
        if(name && width(N_,name)>available)
            text(AT(T_,LEFT,4,68,available),name,nc);
        else text(AT(N_,LEFT,4,69,available),name,nc);
    }else pair(AT(N_,LEFT,4,69,x1),name,nc,right,rc);
}
static void bars(uint32_t at,int n,int on,int green,int mid,uint16_t mc){
    for(int i=0;i<n;i++,at+=BOX(4,0,0,0))rect(at,i>=on?C_OFF:i<green?C_GR:i<mid?mc:C_RD);
}
char *page_level(char *p,int dbm){
    if(dbm<=NO_LEVEL)return cat(p,"--");
    if(dbm<0){ *p++='-'; dbm=-dbm; }
    return dec(p,(unsigned)dbm,0);
}
/* Identical positions on HOME, SCAN and HOLD. page_head clears the
   reserved field before every frame, including frames without a tone. */
static void meter(int dbm,unsigned af){
    char b[8];
    page_level(b,dbm);
    int n=dbm<=-127?0:((dbm+127)*3+8)>>4;
    bars(BOX(4,78,3,8),15,n,9,13,C_OR);
    text(AT(T_,LEFT,65,86,21),b,C_FG);
    if(af){
        text(AT(T_,LEFT,88,86,12),"AF",C_CY);
        bars(BOX(101,78,3,8),8,af&15,5,7,C_YE);
        unsigned pk=(af>>4)&15;
        if(pk>(af&15))rect(BOX(97+4*pk,78,3,2),C_FG);
        int db=(af>>8)&31;
        if(db){
            db-=16;
            /* Above the AF bars. Midpoint = unity, +/-12 dB spans 15 pixels. */
            int mag=db<0?-db:db;
            int span=mag+((mag+2)>>2);
            rect(BOX(101,74,31,2),C_LINE);
            rect(BOX(116,74,1,3),C_FG);
            if(span)rect(BOX(db<0?116-span:117,74,span,2),db<0?C_OR:C_CY);
            char *p=b;if(db)*p++=db<0?'-':'+';
            cat(dec(p,mag,0),"dB");
            text(AT(T_,RIGHT,159,86,26),b,C_FG);
        }
    }
}
/* 160 levels, -120 dBm at y1, -56 at y0; from: the first one, as the array may be a ring */
static void graph(const int16_t *v,int from,int y0,int y1){
    int n=y1-y0;
    if(v)for(int k=0;k<=n;k++){
        uint16_t c=ramp(warm,k,n),*q=fb+(y1-k)*W_;
        int least=k?(k-1)*64/n-120:NO_LEVEL;           /* a level above this reaches the row */
        for(int x=from;q<fb+(y1-k+1)*W_;q++,x++){
            if(x>=W_)x-=W_;
            if(v[x]>least)*q=c;
        }
    }
}
/* large text at the left, small at the right */
static void big_small(int down,const char *l,uint16_t lc,const char *r,uint16_t rc){
    int w=150-text(AT(N_,RIGHT,156,106,100)+DOWN(down),r,rc);
    text(AT(M_,LEFT,4,106,w)+DOWN(down),l,lc);
}
/* rows of 18 px (selected and with a bar) or 17; at: the first baseline, DOWN */
static void list(const Row *r,int n,unsigned sel,uint32_t at,uint32_t step){
    if(r)for(;n>0;n--,r++,at+=step,sel--){
        int c=r->rc?r->rc:C_DIM,mc=C_CY,lc=r->lc?r->lc:C_FG,bc=r->bc,off=C_OFF,e,w;
        if(!sel){ c=mc=lc=bc=C_BG; off=RGB(0xA35E0C); rect(BOX(0,0,W_,18)-BOX(0,13,0,0)+(at<<8),C_OR); }
        e=pair(AT(N_,LEFT,6,0,154)+at,0,0,r->r,c);
        if(r->bar>=0 && (w=e-106)>0){                  /* shorter beside a wide text */
            uint32_t bar=BOX(106,0,0,6)-BOX(0,7,0,0)+(at<<8);
            if(w>28)w=28;
            rect(bar+DOWN(w),off); rect(bar+DOWN(r->bar<w?r->bar:w),bc);
            e=104;
        }
        if(r->m){ text(AT(N_,LEFT,53,0,0)+at+(uint32_t)(e-53),r->m,mc); e=53; }
        text(AT(N_,LEFT,6,0,0)+at+(uint32_t)(e-6),r->l,lc);
    }
}
void page_boot(const char *version){
    static const uint8_t level[W_]={6,5,4,4,8,13,11,7,6,8,6,7,9,16,20,16,9,4,7,8,12,8,5,6,4,5,12,17,22,32,42,30,25,14,22,15,6,5,5,7,9,10,6,5,5,4,8,5,6,4,7,8,15,18,12,8,4,8,10,13,21,28,22,16,11,7,4,5,3,6,5,7,8,11,9,4,4,5,6,6,9,12,22,32,20,26,36,46,37,24,16,12,20,14,6,4,4,4,7,5,5,7,6,7,11,14,7,7,7,5,8,6,12,16,24,18,9,5,6,5,8,5,6,3,7,8,4,10,13,11,5,4,6,8,12,17,27,39,30,20,15,19,11,11,7,3,4,4,6,7,7,9,11,6,6,5,4,4,5,5};
    page_head(0,0);
    for(int k=0;k<46;k++){
        uint16_t color=ramp(warm,k,46);
        for(int x=0;x<W_;x++)if(k<level[x])fb[(112-k)*W_+x]=color;
    }
    text(AT(BIG_,MID,80,52,W_),"Aleonic",C_FG);
    pair(AT(T_,LEFT,8,125,152),"DR-1802U",C_DIM,version,C_DIM);
}
void page_home(const HomeView *v){
    if(!v)return;
    int o=v->open?2:0;
    page_head(&v->h,o?C_GR|ALWAYS:C_OR);
    tuned(v->hz,o?C_GR:C_FG,v->name,v->right,v->dec_status);
    meter(v->dbm,v->af);
    if(v->panel.l){
        Pair p=v->panel; rect(BOX(0,91,W_,19),C_PAN);
        if(v->inv){ int w=width(N_,p.l)+5; rect(BOX(1,93,w>W_-1?W_-1:w,15),p.lc?p.lc:C_OR); p.lc=1; }      /* nearly black: 0 would mean that none is given */
        line(AT(N_,LEFT,4,105,156),&p,C_OR,C_FG);
    }
    else if(v->trace)graph(v->trace,v->trace_head,92+o,112);
    tone_row(AT(T_,LEFT,4,97,152),v->tone,v->open);
    page_foot(&v->foot);
}
void page_dual(const HomeView *v,uint32_t a,uint32_t b,const uint8_t *rows,unsigned marked,const DualLabel *labels){
    page_head(&v->h,C_OR);
    for(unsigned i=0;i<2;i++){
        unsigned selected=marked==i+1,on=selected && v->open;
        unsigned y=17+i*31;
        char buf[14]; decimal(buf,(i?b:a)/10,8,100000);
        rect(BOX(2,y,156,29),on?RGB(0x075150):C_PAN);
        rect(BOX(2,y,20,29),selected?v->h.c:C_LINE);
        text(AT(M_,MID,12,y+22,20),i?"B":"A",selected?C_BG:C_FG);
        text(AT(M_,LEFT,26,y+22,99),buf,C_FG);
        dec(cat(buf,"CH "),rows[i]+1,2);
        const char *dest=labels[i].dest;
        if(dest && width(T_,dest)>52)dest="GROUP";
        text(AT(T_,MID,131,y+12,52),on?"RX":dest?dest:buf,on?C_GR:dest?C_FG:C_DIM);
        text(AT(T_,MID,131,y+24,52),labels[i].mode,on?C_FG:C_CY);
    }
    meter(v->dbm,v->af);
    if(v->trace)graph(v->trace,v->trace_head,91,112);
    else{
        rect(BOX(2,92,156,19),C_PAN);
        const char *name=v->name?v->name:"DUAL WATCH";
        int font=width(N_,name)>74?T_:N_;
        text(AT(font,LEFT,6,106,74),name,C_CY);
        if(v->right)text(AT(width(N_,v->right)>72?T_:N_,RIGHT,154,106,72),v->right,C_FG);
    }
    page_foot(&v->foot);
}
/* Replace only the trace, never the meter, channel or power warnings. */
static void mast(unsigned x,uint16_t c){
    rect(BOX(x-2,93,5,3),c); rect(BOX(x-1,92,3,5),c);
    rect(BOX(x,97,1,7),c);
    for(unsigned i=0;i<5;i++){
        rect(BOX(x-i,98+i*2,1,2),c);rect(BOX(x+i,98+i*2,1,2),c);
    }
    rect(BOX(x-2,103,5,1),c);rect(BOX(x-5,107,11,1),c);
}
void page_arts_status(const char *pause,unsigned pixels){
    if(pause){
        rect(BOX(102,89,58,21),C_PAN);
        text(AT(T_,MID,131,103,56),pause,C_YE);
    }else if(pixels && pixels<=160)rect(BOX(0,112,pixels,1),C_RD);
}
void page_arts(unsigned mode,unsigned period,unsigned state,unsigned ms){
    const char *names[]={"HOLD","WAIT","IN","OUT","AUTO"};
    uint16_t colors[]={C_DIM,C_YE,C_GR,C_RD,C_OR};
    uint16_t c=colors[state];
    int live=state==2,flash=live && ms<1700;
    rect(BOX(0,89,160,24),C_PAN);
    text(AT(T_,LEFT,3,98,45),"ARTS",C_FG);
    text(AT(T_,LEFT,3,108,46),mode==1?"RX":mode==2?(period==25?"TX 25s":"TX 55s"):(period==25?"TRX 25s":"TRX 55s"),mode==1?C_CY:C_OR);
    /* Receive pulse travels from the remote (right) to the local mast.
     * Use existing display refreshes only, never wake the LCD here. */
    unsigned phase=flash?ms/300:6;
    mast(53,phase==4?C_FG:c);
    mast(95,state==1 || state==4?C_DIM:phase==0?C_FG:c);
    for(unsigned k=0;k<2;k++){
        unsigned x=k?95:53;
        for(unsigned j=0;j<2;j++)for(int dy=-4;dy<=4;dy++){
            int d=5+3*j-(dy*dy+3)/8;
            uint16_t wave=state==3 || state==0?C_LINE:state==1 && k?C_OFF:phase==(k?1u:3u)?C_FG:c;
            rect(BOX(k?x-d:x+d,96+dy,1,1),wave);
        }
    }
    if(state==3){
        for(int i=0;i<9;i++){rect(BOX(69+i,93+i,2,1),c);rect(BOX(77-i,93+i,2,1),c);}
    }else if(live || state==4){
        for(int i=-3;i<=3;i++){
            int a=i<0?-i:i;
            rect(BOX(state==4?79-a:68+a,96+i,2,1),flash?C_FG:c);
        }
        rect(BOX(68,96,13,1),flash?C_FG:c);
        if(flash)rect(BOX(81-3*phase,95,3,3),C_FG);
    }else for(int i=0;i<3;i++)rect(BOX(68+i*5,96,2,2),c);
    if(state==3){
        /* Time since the single loss event, excluding the initial RX timeout. */
        unsigned sec=ms/1000;
        char elapsed[9];
        char *p=dec(elapsed,(sec/3600)%100,2);*p++=':';
        p=dec(p,(sec/60)%60,2);*p++=':';dec(p,sec%60,2);
        rect(BOX(105,89,54,10),c);
        text(AT(T_,MID,132,98,52),"OUT",C_BG);
        text(AT(T_,MID,132,108,52),sec>=360000?"100h+":elapsed,C_FG);
        for(unsigned i=0;i<20;i++)rect(BOX(i*8,110,7,2),C_LINE);
        return;
    }
    rect(BOX(104,92,30,15),flash?C_FG:c);
    text(AT(T_,MID,119,103,29),names[state],C_BG);
    unsigned left=live && ms<120000?120-ms/1000:0;
    char time[8];char *q=dec(time,left/60,1);*q++=':';dec(q,left%60,2);
    text(AT(T_,RIGHT,159,103,24),live?time:"--",c);
    for(unsigned i=0;i<20;i++)rect(BOX(i*8,110,7,2),i*6<left?(left<=20?C_YE:c):C_LINE);
}
void page_entry(const EntryView *v){
    if(!v)return;
    page_head(&v->h,C_OR);
    char b[8];
    const char *s=v->digits;
    int n=0,x;
    b[3]='.';
    if(s)for(;n<6 && s[n];n++)b[n+(n>2)]=s[n];
    n+=n>2; b[n]=0;
    x=3+text(AT(XL_,LEFT,3,52,150),b,C_FG);            /* in one piece, for the kerning */
    s=&"<<<.<<<"[n];
    if(n<7){ text(AT(XL_,LEFT,x,52,19),s,C_OR); text(AT(XL_,LEFT,x+19,52,W_),s+1,C_LINE); }
    line(AT(N_,LEFT,4,72,157),&v->hint,C_CY,C_DIM);
    if(v->panel.l || v->panel.r){ rect(BOX(0,79,W_,30),C_PAN); line(AT(N_,LEFT,6,99,154),&v->panel,C_FG,C_FG); }
    page_foot(&v->foot);
}
void page_text(const TextView *v){
    if(!v)return;
    char b[20]; int x=6*64,n=0,over;
    page_head(&v->h,C_OR);
    for(;n<v->cur && n<19 && v->s[n];n++)b[n]=v->s[n];
    b[n]=0; over=put(N_,x,NOWHERE,b,0,END*2)-150*64;   /* the text moves to the left when the cursor would leave the screen */
    if(over>0)x-=over;
    rect(BOX(0,20,W_,26),C_PAN); rect(BOX(4,42,152,1),C_LINE);
    put(N_,x,38,v->s,C_FG,END);
    rect(BOX((unsigned)(put(N_,x,NOWHERE,b,0,END*2)+32)>>6,24,2,17),C_OR);
    if(v->group && v->group[0]){
        for(n=0;v->group[n];)n++;
        b[1]=0;
        for(int i=0;i<n;i++){
            int at=80-n*12+i*24; b[0]=v->group[i];
            if(i==v->taken)rect(BOX((unsigned)at+1,57,22,27),C_OR);
            text(AT(M_,MID,(unsigned)at+12,78,22),b,i==v->taken?C_BG:C_DIM);
        }
    }
    line(AT(T_,LEFT,4,104,156),&v->hint,C_CY,C_CY);
    page_foot(&v->foot);
}
/* Keep the header and softkeys clear. Reserve both end positions for
   the actual ends, including in lists longer than the pixel travel. */
void page_scroll(unsigned first,unsigned visible,unsigned total,unsigned height){
    if(!visible || total<=visible || height<12 || height>113)return;
    unsigned span=total-visible,grip=(height*visible+total/2)/total;
    if(grip<9)grip=9;
    if(grip>height-3)grip=height-3;
    unsigned travel=height-grip,off=travel;
    if(first<span){
        off=(first*travel+span/2)/span;
        if(first && !off)off=1;
        if(off>=travel)off=travel-1;
    }
    rect(BOX(156,15,4,height),C_BG);
    rect(BOX(157,15,3,height),RGB(0x364750));
    rect(BOX(157,15+off,3,grip),RGB(0x81EEFF));
}
void page_list(const Head *h,const Row *r,int rows,int selected,int first,int total){
    page_head(h,C_OR);
    if(rows>6)rows=6;
    list(r,rows,(unsigned)selected,DOWN(28),DOWN(18));
    if(total>6 && rows>0)page_scroll(first,6,total,108);
}
void page_scan(const ScanView *v){
    char b[20];
    if(!v)return;
    page_head(&v->h,C_OR);
    tuned(v->hz,C_FG,v->name,v->right,0);
    meter(v->dbm,0);
    dec(cat(b,"FOUND "),v->found<0?0:(unsigned)v->found,0);
    big_small(0,b,C_GR,v->last,C_DIM);
    page_foot(&v->foot);
}
void page_hit(const HitView *v){
    if(!v)return;
    page_head(&v->h,C_GR);
    tuned(v->hz,C_GR,v->name,v->right,v->dec_status);
    meter(v->dbm,v->af);
    big_small(4,v->time,C_FG,v->next,C_OR);
    tone_row(AT(T_,RIGHT,156,97,110),v->tone,v->open);          /* the time stands at the left */
    page_foot(&v->foot);
}
void page_range(const RangeView *v){
    enum { Y0=48,Y1=82,FALL=85,ROWS=29 };
    char b[16];
    if(!v)return;
    page_head(&v->h,C_OR);
    page_mhz(b,v->hz);
    int x=3+text(AT(L_,LEFT,3,38,120),b,C_FG),y;
    uint32_t at=AT(N_,RIGHT,157,28,153)-(uint32_t)x;
    cat(page_level(b,v->dbm)," dBm");
    text(at,b,v->dbm>NO_LEVEL?C_GR:C_DIM); text(at+AT(T_-N_,0,0,12,0),v->name,C_CY);
    graph(v->level,0,Y0,Y1);
    if(v->cursor>=0)put(XL_,(v->cursor-3)*64,Y1+1,">",C_FG,END+999);
    y=Y1-(((v->threshold+120)*(Y1-Y0)+32)>>6);
    if(y>=Y0 && y<=Y1)for(x=0;x<W_;x+=4)rect(BOX(x,y,2,1),C_RD);
    if(v->fall)for(int i=0,n=v->fall_rows*W_;i<ROWS*W_ && i<n;i++){
        int d=v->fall[(v->fall_top*W_+i)%n];
        if(d)fb[FALL*W_+i]=fall(d-200);
    }
    page_foot(&v->foot);
}
void page_menu(const Head *h,const char *const names[9],int selected){
    char b[2]="1";
    uint32_t at=0;                                     /* offset of the tile in an AT */
    page_head(h,C_OR);
    for(int i=0;i<9;i++,b[0]++){
        int on=i==selected;
        rect(BOX(2,17,50,34)+(at<<8),on?C_OR:C_PAN);
        rect(BOX(2,17,14,13)+(at<<8),on?C_BG:C_LINE);
        text(AT(T_,MID,9,27,13)+at,b,on?C_OR:C_CY);
        text(AT(N_,MID,27,44,48)+at,names[i],on?C_BG:C_FG);
        at+=AT(0,0,52,0,0);
        if(i%3==2)at+=DOWN(37)-AT(0,0,156,0,0);
    }
}
void page_value(const Head *h,const char *value,int position,int count,const char *low,const char *high,const Pair *p){
    page_head(h,C_OR);
    page_foot(p); pair(AT(T_,LEFT,8,109,152),low,C_DIM,high,C_DIM);
    int f=fit(XL_,value,100);
    text(AT(f,MID,80,f==XL_?63:53,100),value,C_FG);
    rect(BOX(18,47,8,3),C_DIM); rect(BOX(132,47,11,3),C_DIM); rect(BOX(136,42,3,12),C_DIM);
    if(count>16)count=16;
    if(count>1)for(int i=0,x=8,step=150/count;i<count;i++,x+=step)
        rect(BOX(x,82-i,step-4,12+i),i<=position?C_OR:C_OFF);
}
void page_info(const InfoView *v){
    if(!v)return;
    page_head(&v->h,C_OR);
    int p=v->percent>100?100:v->percent;
    pair(AT(fit(M_,v->big,152),LEFT,4,42,156),v->big,C_FG,v->pct,C_GR);
    if(v->pct){ rect(BOX(4,49,152,6),C_OFF); rect(BOX(4,49,(p*389+128)>>8,6),C_GR); }
    list(v->rows,v->n>3?3:v->n,~0u,DOWN(71),DOWN(17));
    page_foot(&v->foot);
}
void page_tx(const TxView *v){
    if(!v)return;
    page_head(&v->h,C_RD);
    tuned(v->hz,C_RD,v->name,v->right,0);
    bars(BOX(4,80,3,12),38,v->level,26,33,C_YE);      /* 1.6 dB each: yellow from -17 dB, red from -6 dB under full strength */
    big_small(4,v->time,C_FG,v->limit,C_DIM);
    page_foot(&v->foot);
}
void page_battery(const Head *h,const char *line){
    page_head(h,C_RD);
    rect(BOX(44,24,69,33),C_RD); rect(BOX(47,27,63,27),C_BG); rect(BOX(113,33,5,14),C_RD); rect(BOX(50,30,8,21),C_RD);
    text(AT(M_,MID,80,82,W_),"BATTERY LOW",C_FG); text(AT(N_,MID,80,99,156),line,C_DIM);
}
void overlay(const char *title,const char *line,int alarm){
    uint16_t c=C_OR,lc=C_FG;
    if(alarm){                                         /* the frequency behind goes grey, the rest between the first and the last line away */
        for(int i=14*W_;i<56*W_;i++){ unsigned r=fb[i]>>11,g=fb[i]>>6&31; fb[i]=mix(C_BG,C_DIM,r>g?r:g); }
        rect(BOX(0,56,W_,58),C_BG); rect(BOX(0,60,W_,42),C_RD); c=lc=C_BG;
    }else{ rect(BOX(0,54,W_,48),C_OR); rect(BOX(0,55,W_,46),C_PAN); }
    text(AT(fit(M_,title,156),MID,80,80,156),title,c); text(AT(N_,MID,80,95,156),line,lc);
}

/* the text in lines of whole words; draws nothing when y is 0. Returns the number of lines */
static int words(int font,const char *s,int y,int step,int most){
    int n=0; char b[48];
    while(*s && n<most){
        int k=0,cut=0; while(*s==' ')s++; if(!*s)break;
        while(s[k] && k<46){ b[k]=s[k]; b[k+1]=0; if(width(font,b)>152)break; if(!s[k+1] || s[k+1]==' ')cut=k+1; k++; }
        if(!cut)cut=k?k:1;
        b[cut]=0; if(y)text(((uint32_t)(font<<2|LEFT)<<24)|(uint32_t)4<<16|(uint32_t)(y+n*step)<<8|154,b,C_FG);
        s+=cut; n++;
    }
    while(*s==' ')s++;
    return *s?most+1:n;
}
void page_write(const Head *h,const char *to,const char *count,const char *hint,const char *t,const Pair *foot){
    static char b[128]; page_head(h,C_CY); pair(AT(N_,LEFT,4,34,156),to,C_CY,count,C_DIM); text(AT(T_,LEFT,4,48,152),hint,C_OR);
    int n=0; for(;t[n] && n<120;n++)b[n]=t[n]; b[n++]='_'; b[n]=0;
    const char *q=b; int big=words(N_,b,0,0,4)<=4,f=big?N_:T_,most=big?4:5; while(words(f,q,0,0,most)>most){ int k=0; while(q[k] && q[k]!=' ' && k<12)k++; while(q[k]==' ')k++; q+=k; }
    words(f,q,big?66:62,big?16:13,most); page_foot(foot);
}
void page_message(const Head *h,const char *who,const char *when,const char *sub,const char *t,const Pair *foot){
    page_head(h,C_CY); pair(AT(N_,LEFT,4,34,156),who,C_CY,when,C_DIM); text(AT(T_,LEFT,4,48,152),sub,C_DIM);
    if(words(N_,t,0,0,4)<=4)words(N_,t,66,16,4); else words(T_,t,62,13,5);
    page_foot(foot);
}

static void replay_stamp(char *buf,unsigned blocks){
    unsigned s=(blocks*15+999)/1000;
    char *p=dec(buf,s/60,2);
    *p++=':';
    *dec(p,s%60,2)=0;
}
void page_replay(unsigned current,unsigned more,unsigned total,unsigned chain){
    char stamp[8],queue[8];
    /* Centre over four rows, keeping the journal and footer visible. */
    rect(BOX(0,32,160,64),C_BG);
    rect(BOX(8,32,144,64),C_CY);
    rect(BOX(9,33,142,62),C_BG);
    text(AT(T_,MID,80,46,136),chain?"REPLAY  CHAIN":"REPLAY  LAST",C_CY);
    replay_stamp(stamp,current);
    text(AT(M_,MID,80,(chain?70:77),136),stamp,C_FG);
    if(chain){
        *dec(queue,more,1)=0;
        text(AT(T_,LEFT,13,89,23),queue,C_CY);
        text(AT(T_,LEFT,37,89,31),"MORE",C_DIM);
        text(AT(T_,RIGHT,105,89,36),"TOTAL",C_DIM);
        replay_stamp(stamp,total);
        text(AT(T_,RIGHT,147,89,41),stamp,C_CY);
    }
}

/* Nominal speech envelope in dBFS. The peak guard can override boost. */
#include "../../dynamics.h"
/* Negative dBFS, left to right. Attenuation increases right to left.
   White markers hold peaks independently of the decaying bars. */
static void live_levels(int reset,int *db){
    extern uint32_t millis(void);
    static int value[3],top[3];static uint32_t last,held[3];
    uint32_t t=millis(),dt=t-last;last=t;
    reset|=dt>500;
    for(int i=0;i<3;i++){
        int gr=i==2,y=16+i*14;
        int target=gr?db[i]*2:6000+db[i];
        if(target<0)target=0;
        int v=reset?0:value[i]-(int)dt*4;
        if(v<target)v=target;
        value[i]=v;
        if(reset || v>=top[i] || t-held[i]>=500){top[i]=v;held[i]=t;}
        int ink=gr?C_OR:i?C_GR:C_CY;
        text(AT(T_,LEFT,2,y+9,26),gr?"GR":i?"OUT":"IN",ink);
        for(int j=0;j<25;j++){
            int c=j*240>=v?C_LINE:gr?C_OR:j>=24?C_RD:j>=20?C_YE:ink;
            rect(BOX(30+4*(gr?24-j:j),y+1,3,8),c);
        }
        if(top[i]){int k=top[i]/60;if(k>99)k=99;
            rect(BOX(30+(gr?99-k:k),y,1,10),C_FG);}
        char buf[10],*q=buf;
        if(!gr && v && v<5950)*q++='-';
        dec(q,((gr?v/2:6000-v)+50)/100,1);
        text(AT(T_,RIGHT,158,y+9,26),!v&&!gr?"--":buf,ink);
    }
}
void curve_draw(const Row *r,int digital,int on,int sel){
    int comp=on==2;
    volatile uint8_t *pos=dynamics[digital+2*comp];
    int a=pos[0],b=pos[1],c=pos[2];
    static const char *const label[]={"LEVEL","TARGET","BOOST","CUT","REL","THR","RATIO","GAIN"};
    static const signed char dial[13][2]={{-10,10},{-13,5},{-14,0},{-13,-5},{-10,-10},{-5,-13},{0,-14},{5,-13},{10,-10},{13,-5},{14,0},{13,5},{10,10}};
    int target=50*a-3600,boost=50*b,cut=50*c;
    int color=digital?C_CY:C_GR;
    rect(BOX(0,0,160,128),C_BG);
    rect(BOX(0,0,160,14),C_OFF);
    text(AT(T_,LEFT,4,11,90),digital?"DMR RX":"FM RX",color);
    text(AT(T_,RIGHT,156,11,52),r[0].r,on?C_GR:C_OR);
    static const char *const hp[]={"6 HP OFF","6 HP 150","6 HP 220","6 HP 300"};
    if(!digital)text(AT(T_,MID,79,11,64),hp[low_cut],C_DIM);
    int db[3],source=digital+1,reset=source!=meter_pick;
    meter_read(source,db);
    if(!meter_curve)live_levels(reset,db);
    else{
    rect(BOX(4,18,73,37),C_PAN);
    for(int k=0;k<=4;k++){
        rect(BOX(4+18*k,18,1,37),C_LINE);
        rect(BOX(4,18+9*k,73,1),C_LINE);
    }
    for(int i=0;i<=72;i++){
        int x=(i-72)*100,y=x;
        if(comp)y+=50*c-1200-reduction(x+6000-50*a,10+b);
        else if(on){
            y=target;
            if(y>x+boost)y=x+boost;
            if(y<x-cut)y=x-cut;
        }
        y=y>=0?72:y<=-7200?0:(y+7250)/100;
        if(!(i&2))fb[(54-i/2)*160+4+i]=C_DIM;
        rect(BOX(4+i,53-y/2,1,2),color);
    }
    if(db[0]>-7200 && db[1]>-7200){
        int x=76+db[0]/100,y=18-db[1]/200;
        rect(BOX(x-2,y-2,5,5),C_BG);
        rect(BOX(x-1,y-1,3,3),C_YE);
    }
    text(AT(T_,MID,119,29,76),r[sel].l,C_DIM);
    text(AT(width(N_,r[sel].r)>76?T_:N_,MID,119,49,78),r[sel].r,C_OR);
    }
    text(AT(T_,MID,80,64,158),"0 THEN DIAL   OFF / ALC / COMP",sel?C_FG:C_OR);
    for(int k=1;k<=4;k++){
        int x=20+40*(k-1),active=k==sel,ink=active?C_OR:color;
        int top=rx_max(comp,k-1),step=pos[k-1];
        if(!comp && k==3)step=top-step;
        int idx=(12*step+top/2)/top;
        rect(BOX(x-19,66,38,49),active?C_LINE:C_PAN);
        text(AT(T_,MID,x,74,38),label[on==2 && k<4?k+4:k],active?C_OR:C_FG);
        for(int j=-11;j<=11;j++)for(int i=-11;i<=11;i++){
            int rr=i*i+j*j;
            if(rr<=121)fb[(89+j)*160+x+i]=rr>99?C_BG:rr>81?C_DIM:j<0?RGB(0x48515C):C_OFF;
        }
        for(int i=0;i<=12;i++)rect(BOX(x+dial[i][0]-1,88+dial[i][1],2,2),i<=idx?ink:C_DIM);
        for(int i=2;i<=10;i++)rect(BOX(x-1+dial[idx][0]*i/14,88+dial[idx][1]*i/14,2,2),C_FG);
        char value[8];int n=0;
        while(r[k].r[n] && r[k].r[n]!=' ' && n<7){value[n]=r[k].r[n];n++;}
        value[n]=0;
        if(comp && k==2 && n>=2)value[n-2]=0;
        text(AT(T_,MID,x,112,38),value,ink);
        rect(BOX(x-18,113,1+35*step/top,1),ink);
    }
    Pair f={"EXIT","MENU OK",C_DIM,color};page_foot(&f);
    text(AT(T_,MID,73,125,76),digital?(meter_curve?"5 FM 7 VU":"5 FM 7 XY"):(meter_curve?"5 DMR 7 VU":"5 DMR 7 XY"),C_FG);
}
