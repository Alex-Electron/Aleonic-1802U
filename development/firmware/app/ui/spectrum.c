#include "spectrum.h"
#include "parts.h"
#define C_PEAK RGB(0x9AA8B0)
/* the graph from y0 up to y1 excluded ... 0 height at y1: colours by height, the peaks as dots above */
static void graph(const View *v,int y0,int y1){
    int n=y1-y0; uint8_t h[W_];
    for(int x=0;x<W_;x++){ int k=view_height(v,v->level[x],n); h[x]=(uint8_t)(k?k:v->level[x]>VIEW_NONE); }
    if(v->step>=10000){                                /* a signal is one column wide here, too thin to see: its sides are filled up to half of it */
        int before=0;
        for(int x=0;x<W_;x++){ int own=h[x],side=x<W_-1?h[x+1]:0; if(before>side)side=before; before=own; if(side/2>own)h[x]=(uint8_t)(side/2); }
    }
    for(int k=0;k<n;k++){
        uint16_t c=ramp(warm,k,n),*q=fb+(y1-1-k)*W_;
        for(int x=0;x<W_;x++)if(h[x]>k)q[x]=c;
    }
    for(int x=0;x<W_;x++){ int k=view_height(v,v->peak[x],n); if(k>h[x]+1)fb[(y1-k)*W_+x]=C_PEAK; }
}
/* a dotted line at a level, if the scale shows it */
static void level_line(const View *v,int level,int y0,int y1,uint16_t c,int gap){
    int k=view_height(v,level,y1-y0); if(!k || k>=y1-y0)return;
    for(int x=0;x<W_;x+=gap)rect(BOX(x,y1-k,2,1),c);
}
/* a small triangle that points down at column x, clipped at the sides */
static void pointer(int x,int y,uint16_t c){
    for(int k=0;k<4;k++){ int a=x-3+k,b=x+4-k; if(a<0)a=0; rect(BOX(a,y+k,b-a,1),c); }
}
void page_spectrum(const SpecView *s){
    enum { TOP=43,BASE=114 };
    char b[16];
    if(!s)return;
    page_head(&s->h,C_OR);
    page_mhz(b,s->hz);
    int x=3+text(AT(L_,LEFT,3,38,120),b,C_FG);
    uint32_t at=AT(N_,RIGHT,157,27,153)-(uint32_t)x;
    char *e=page_level(b,s->dbm); e[0]=' '; e[1]='d'; e[2]='B'; e[3]='m'; e[4]=0;
    text(at,b,s->dbm>NO_LEVEL?C_GR:C_DIM); text(at+AT(T_-N_,0,0,12,0),s->note,C_RD);

    int view=s->view,y1=view==SPEC_GRAPH?BASE:view==SPEC_FALL?48:88,y0=TOP+4,fy=y1+3;
    const View *v=s->v;
    if(view==SPEC_GRAPH)for(int d=-1200;d<=-800;d+=200)level_line(v,d,y0,y1,C_LINE,3);
    if(view!=SPEC_FALL){graph(v,y0,y1); level_line(v,s->threshold,y0,y1,C_RD,4);}
    if(view==SPEC_GRAPH)for(int d=-1200;d<=-800;d+=200){        /* the numbers last, on their own ground, so that nothing crosses them */
        int k=view_height(v,d,y1-y0),y=y1-k; if(!k || k>=y1-y0)continue;
        page_level(b,d/10); rect(BOX(0,y-10,width(T_,b)+3,11),C_BG); text(AT(T_,LEFT,1,0,40)+DOWN(y),b,C_DIM);
    }
    if(view!=SPEC_GRAPH){
        rect(BOX(0,y1+1,W_,1),C_LINE);
        extern const uint16_t sdr_colors[64];
        if(s->fall)for(int i=0;i<s->fall_rows && fy+i<=BASE;i++){
            const uint8_t *r=s->fall+((s->fall_top+i)&63)*W_;
            for(int c=0;c<W_;c++)fb[(fy+i)*W_+c]=sdr_colors[r[c]&63];
        }
    }
    if(!pmr_axis(s)){
    if(s->mark>=0){                                    /* dotted, so that the signal there stays visible */
        for(int y=y0;y<y1;y+=4)rect(BOX(s->mark,y,1,2),C_OR);
        pointer(s->mark,TOP,C_OR);
    }
    if(s->cursor>=0 && s->cursor!=s->mark){
        rect(BOX(s->cursor,y0,1,y1-y0),C_FG);
        pointer(s->cursor,TOP,C_FG);
    }
    }
    page_foot(&s->foot);
    text(AT(T_,MID,80,125,70),s->name,C_CY);
}
