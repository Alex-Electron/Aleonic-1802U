#include "view.h"
#define DB 10
static const uint16_t step_hz[VIEW_SPANS]={2500,5000,10000,25000,50000,1250};
static void clear(View *v,int from,int to){ for(int x=from;x<to;x++){ v->level[x]=v->peak[x]=VIEW_NONE; v->best[x]=0; } }
static uint32_t inside(const View *v,int32_t left){
    int32_t high=(int32_t)(VIEW_HIGH-(VIEW_COLS*v->parts-1)*(v->step/v->parts));      /* the last tuning, not the last column */
    return left<(int32_t)VIEW_LOW?VIEW_LOW:left>high?(uint32_t)high:(uint32_t)left;
}
void view_window(View *v,uint32_t centre,unsigned span){
    if(span>=VIEW_SPANS)span=VIEW_SPANS-1;
    v->span=(uint8_t)span; v->step=step_hz[span]; v->parts=(uint8_t)(v->step>25000?2:1);      /* the wide filter passes 25 kHz */
    v->left=inside(v,(int32_t)(centre-VIEW_COLS/2*v->step));
    clear(v,0,VIEW_COLS); v->floor=-103*DB; v->top=-73*DB; v->age=0;
}
int view_move(View *v,int dir){
    uint32_t to=inside(v,(int32_t)v->left+dir*(int32_t)(VIEW_COLS/2*v->step));
    int32_t by=(int32_t)(to-v->left),n=by/(int32_t)v->step;
    if(!by)return 0;
    v->left=to;
    if(n*(int32_t)v->step!=by || n>=VIEW_COLS || n<=-VIEW_COLS){ clear(v,0,VIEW_COLS); return 1; }
    for(int k=0;k<VIEW_COLS;k++){
        int x=n>0?k:VIEW_COLS-1-k,s=x+(int)n; if(s<0 || s>=VIEW_COLS){ clear(v,x,x+1); continue; }
        v->level[x]=v->level[s]; v->peak[x]=v->peak[s]; v->best[x]=v->best[s];
    }
    return 1;
}
int view_col(const View *v,uint32_t hz){
    uint32_t half=v->step/(2u*v->parts),d=hz-v->left+half; if(hz+half<v->left || d>=VIEW_COLS*v->step)return -1;
    return (int)(d/v->step);
}
uint32_t view_tuning(const View *v,unsigned i){ return v->left+i*(v->step/v->parts); }
uint32_t view_hz(const View *v,int col){ return view_tuning(v,(unsigned)col*v->parts+v->best[col]); }
void view_put(View *v,unsigned i,int level,int hold){
    unsigned x=i/v->parts,part=i%v->parts; if(x>=VIEW_COLS)return;
    if(hold && level<=v->level[x])return;
    if(hold || !part || level>v->level[x]+3*DB)v->best[x]=(uint8_t)part;                       /* noise does not move it */
    if(!part || level>v->level[x])v->level[x]=(int16_t)level;
    if(level>v->peak[x])v->peak[x]=(int16_t)level;
}
void view_age(View *v,uint32_t ms){
    uint32_t t=v->age+(ms>60000?60000:ms),d=t/10; v->age=(uint16_t)(t%10);
    for(int x=0;x<VIEW_COLS;x++){ int p=v->peak[x]-(int)d; v->peak[x]=(int16_t)(p<v->level[x]?v->level[x]:p); }
}
/* the noise: a quarter of the measured columns lie below it. Found by halving, so nothing has to be sorted */
static int quarter(const View *v){
    int lo=VIEW_NONE+1,hi=0,n=0;
    for(int x=0;x<VIEW_COLS;x++)n+=v->level[x]>VIEW_NONE;
    if(!n)return v->floor;
    while(lo<hi){
        int m=(lo+hi)>>1,c=0;                          /* a shift rounds down also below zero */
        for(int x=0;x<VIEW_COLS;x++)c+=v->level[x]>VIEW_NONE && v->level[x]<=m;
        if(c>n/4)hi=m; else lo=m+1;
    }
    return lo;
}
void view_scale(View *v){
    int f=quarter(v),s=view_strongest(v),want=f+30*DB,old=v->top;
    if(s>=0 && v->level[s]+3*DB>want)want=v->level[s]+3*DB;
    if(want>old+6*DB)want=old+6*DB;
    if(want<old-6*DB)want=old-6*DB;
    if(want<f+30*DB)want=f+30*DB;
    v->floor=(int16_t)f; v->top=(int16_t)want;
}
int view_height(const View *v,int level,int height){
    int low=v->floor-5*DB,range=v->top-low,h;
    if(level<=VIEW_NONE || range<=0)return 0;
    h=(level-low)*height/range;
    return h<0?0:h>height?height:h;
}
int view_threshold(const View *v,unsigned sel){
    static const uint8_t more[5]={0,3,6,10,15};
    return sel<5?v->floor+(8+more[sel])*DB:(-110+5*(int)(sel-5))*DB;
}
/* one signal: neighbours that are not 3 dB under the threshold, at least one of them over it. Its place is the middle of what comes within 3 dB of its top */
int view_next(const View *v,int col,int dir,int above){
    int near=-1,round=-1;
    for(int x=0;x<VIEW_COLS;){
        int a=x,top=VIEW_NONE,first=0,last=0;
        for(;x<VIEW_COLS && v->level[x]>VIEW_NONE && v->level[x]>=above-3*DB;x++)if(v->level[x]>top)top=v->level[x];
        if(x==a){ x++; continue; }
        if(top<above)continue;
        for(int k=a,n=0;k<x;k++)if(v->level[k]>=top-3*DB){ if(!n++)first=k; last=k; }
        int m=(first+last)/2;
        if(dir>0){ if(round<0)round=m; if(near<0 && m>col)near=m; }
        else{ round=m; if(m<col)near=m; }
    }
    return near>=0?near:round;
}
int view_strongest(const View *v){
    int s=-1,top=VIEW_NONE;
    for(int x=0;x<VIEW_COLS;x++)if(v->level[x]>top){ top=v->level[x]; s=x; }
    if(s<0)return -1;
    int a=s,b=s;                                       /* the middle of a flat top */
    while(b+1<VIEW_COLS && v->level[b+1]>=top-3*DB)b++;
    while(a && v->level[a-1]>=top-3*DB)a--;
    return (a+b)/2;
}
