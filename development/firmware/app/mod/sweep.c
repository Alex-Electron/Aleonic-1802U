#include "sweep.h"
#define DB 80
static uint32_t in_part(const Sweep *s){ uint32_t n=s->count-s->first; return n>SWEEP_MAX?SWEEP_MAX:n; }
void sweep_init(Sweep *s,uint32_t count,uint32_t step,uint32_t width){
    uint32_t n=width/2/step,f=(width+step-1)/step;
    s->count=count; s->first=s->passes=0; s->hits=0; s->above=0;
    s->near=(uint8_t)(n>2?2:n); s->far=(uint8_t)(f>6?6:f<1?1:f);
}
static void sort(int16_t *t,uint32_t n){ for(uint32_t i=1;i<n;i++){ int16_t v=t[i]; uint32_t k=i; for(;k && t[k-1]>v;k--)t[k]=t[k-1]; t[k]=v; } }
/* noise of block b: a quarter of its steps lie below it. Returns the distance to the middle one, a measure of the scatter */
static int block(Sweep *s,uint32_t b){
    int16_t t[2*SWEEP_BLOCK]; uint32_t n=in_part(s),a=b*SWEEP_BLOCK,e=a+SWEEP_BLOCK,k=0;
    if(e+SWEEP_BLOCK>n)e=n;                                    /* the last one takes the rest, so none is short */
    for(uint32_t i=a;i<e;i++)t[k++]=s->avg[i];
    sort(t,k); int q=t[k/4],m=t[k/2];
    m-=q; if(n<=SWEEP_BLOCK && q>-95*DB)q=-95*DB;                    /* a short range may be busy all over; the noise of this receiver lies at -95..-108 dBm */
    s->low[b]=(int16_t)q; return m;
}
static uint32_t blocks(const Sweep *s){ uint32_t n=in_part(s)/SWEEP_BLOCK; return n?n:1; }
int sweep_put(Sweep *s,uint32_t i,int tenths){
    int v=tenths*(DB/10),old; uint32_t k;
    if(i<s->first || i-s->first>=SWEEP_MAX)s->first=i/SWEEP_MAX*SWEEP_MAX;
    k=i-s->first; old=s->avg[k];
    if(s->passes && s->count<=SWEEP_MAX && v-old<3*DB && old-v<3*DB){ int n=s->passes<3?(int)s->passes+1:4; v=old+(v-old)/n; }      /* a mean over the passes, unless something has come or gone */
    s->avg[k]=(int16_t)v;
    uint32_t b=k/SWEEP_BLOCK,l=blocks(s); if(b>=l)b=l-1;
    if(k+1==in_part(s) || (b+1<l && k%SWEEP_BLOCK==SWEEP_BLOCK-1)){ block(s,b); if(b+1<l && (!s->passes || s->count>SWEEP_MAX))s->low[b+1]=s->low[b]; return 1; }
    return 0;
}
int sweep_part(const Sweep *s,uint32_t i){ return i+1==s->count || i%SWEEP_MAX==SWEEP_MAX-1; }
int sweep_level(const Sweep *s,uint32_t i){ return s->avg[i-s->first]; }
int sweep_noise(const Sweep *s,uint32_t i){                    /* straight lines between the middles of the blocks */
    uint32_t k=i-s->first,l=blocks(s),b; int d;
    if(k<SWEEP_BLOCK/2)return s->low[0];
    k-=SWEEP_BLOCK/2; b=k/SWEEP_BLOCK; if(b+1>=l)return s->low[l-1];
    d=s->low[b+1]-s->low[b]; return s->low[b]+d*(int)(k%SWEEP_BLOCK)/SWEEP_BLOCK;
}
static int over(const Sweep *s,int k,int n){                   /* mean of the steps one signal covers, above the noise */
    int sum=0,c=0; for(int j=k-s->near;j<=k+s->near;j++)if(j>=0 && j<n){ sum+=s->avg[j]; c++; }
    return sum/c-(s->fixed?s->fixed:sweep_noise(s,s->first+(uint32_t)k));
}
/* the highest place of one signal: nothing higher before the level has fallen clearly. A wide or fading signal has several maxima, that is not several signals */
static int top(const Sweep *s,int k,int n,int o){
    int low=o-s->above-o/4;
    for(int d=-1;d<2;d+=2)for(int j=1;j<=40;j++){
        int q=k+d*j,v; if(q<0 || q>=n)break;
        v=over(s,q,n); if(v>o || (v==o && d<0))return 0;
        if(j>=s->far && v<low)break;
    }
    return 1;
}
void sweep_find(Sweep *s){
    static const uint8_t factor[3]={27,17,14};                 /* in quarters: 3.8 times the scatter of that mean, plus the way from the quarter to the middle */
    int n=(int)in_part(s),sum=0; uint32_t l=blocks(s);
    for(uint32_t b=0;b<l;b++)sum+=block(s,b);
    sum=sum/(int)l*factor[s->near]/4; if(sum<DB*3/4)sum=DB*3/4;
    if(n<=SWEEP_BLOCK)sum=sum<6*DB?6*DB:sum>10*DB?10*DB:sum;   /* few steps: signals may be the majority, then the scatter says nothing */
    s->above=(int16_t)(s->fixed?0:sum); s->hits=0;
    for(int k=0;k<n;k++){
        uint32_t i=s->first+(uint32_t)k; int o=over(s,k,n),h; if(o<s->above || !top(s,k,n,o) || s->skip(i))continue;
        for(h=s->hits;h && s->over[h-1]<o;h--)if(h<SWEEP_HITS){ s->hit[h]=s->hit[h-1]; s->over[h]=s->over[h-1]; }
        if(h<SWEEP_HITS){ s->hit[h]=(uint16_t)i; s->over[h]=(int16_t)o; if(s->hits<SWEEP_HITS)s->hits++; }
    }
}
