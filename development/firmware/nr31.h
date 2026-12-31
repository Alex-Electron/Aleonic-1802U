#ifndef ALEONIC_NR31_H
#define ALEONIC_NR31_H
#include <stdint.h>
/* Three complementary, linear-phase bands. Low/high are cos^4 and
   sin^4, middle is the residual. Unity sum, fixed delay of two samples.
   Estimate stationary noise in noisy frames only, slow suppression,
   fast release. No FFT, dynamic allocation or extra audio frame. */
typedef struct { int h[4],floor[3],cut[3]; unsigned age,background,learned; } Nr31;
/* Is the piece like itself 3 to 7.5 ms later? A tone or a sung vowel is, noise is not. More than NR_ALIKE/16 of the strength must come again */
#ifndef NR_ALIKE
#define NR_ALIKE 11
#endif
static inline int nr_again(const int16_t *p,unsigned n){
    int top=1,shift=0,a=0,b=0,x[120]; unsigned m=n-60; if(n>120)return 0;
    for(unsigned i=0;i<n;i++){ int v=p[i]<0?-p[i]:p[i]; if(v>top)top=v; }
    while(top>>shift>2047)shift++;
    for(unsigned i=0;i<n;i++)x[i]=p[i]>>shift;
    for(unsigned i=0;i<m;i++){ a+=x[i]*x[i]; b+=x[i+24]*x[i+24]; }
    for(unsigned l=24;l<60;l++){
        int r=0; for(unsigned i=0;i<m;i++)r+=x[i]*x[i+l];
        if(r>0 && r/NR_ALIKE>(a/2+b/2)/16)return 1;
        b+=x[l+m]*x[l+m]-x[l]*x[l];
    }
    return 0;
}
static inline void nr31(Nr31 *s,int16_t *p,unsigned n,unsigned rough,unsigned total){
    unsigned opposed=0; int band[3]={0},sum[3]={0};
    Nr31 t=*s;
    for(int pass=0;pass<2;pass++){
        int a=t.h[0],b=t.h[1],c=t.h[2],d=t.h[3];
        for(unsigned i=0;i<n;i++){
            int e=p[i],z=a+6*c+e,u=4*(b+d);
            band[0]=(z+u)/16;band[2]=(z-u)/16;
            band[1]=c-band[0]-band[2];
            if(!pass){
                opposed+=(band[0]<0 && band[2]>0)||(band[2]<0 && band[0]>0);
                for(int k=0;k<3;k++)sum[k]+=band[k]<0?-band[k]:band[k];
            }else{
                int sub=0;
                for(int k=0;k<3;k++){
                    int delta=s->cut[k]-t.cut[k];
                    int weight=delta<0?(i<16?t.cut[k]+delta*(int)(i+1)/16:s->cut[k]):t.cut[k]+delta*(int)(i+1)/(int)n;
                    sub+=weight*band[k];
                }
                int v=c-sub/256;
                p[i]=(int16_t)(v>32767?32767:v< -32768?-32768:v);
            }
            a=b;b=c;c=d;d=e;
        }
        if(pass){s->h[0]=a;s->h[1]=b;s->h[2]=c;s->h[3]=d;break;}
        /* Accept band-limited hiss as well as very bright FM noise.
           A periodic single tone has aligned low and high components. */
        int oldfloor=s->floor[0];
        int rises=s->learned>=20 && oldfloor>=12 && sum[0]>(int)n*(2*oldfloor+8);
        int noisy=opposed>n/9 && total>20*n && sum[2]>sum[0]/5 &&
            (rough*10>total*9);
        if(rises && sum[0]>sum[2] && sum[2]<(int)n*(2*s->floor[2]+12))noisy=0;
        int near=1,again=(noisy || s->age) && nr_again(p,n); if(again)noisy=0;
        if(noisy && s->learned<20)s->learned++;
        if(noisy){if(s->age<12)s->age++;}
        else if(s->age>2)s->age-=2;
        else s->age=0;
        for(int k=0;k<3;k++){
            int x=sum[k]/(int)n;
            int f=s->floor[k];
            if(x<f)f+=(x-f)/3;
            else if(noisy && s->age>=3)f+=(x-f+7)/8;
            s->floor[k]=f;
            if(x>f*2+8)near=0;
        }
        int background=!again && (noisy || (near && s->age && opposed>n/10));
        s->background=background;
        for(int k=0;k<3;k++){
            int x=sum[k]/(int)n,f=s->floor[k];
            int limit=k==0?184:k==1?204:222;
            int cut=limit*f/(x+1);
            if(cut>limit)cut=limit;
            if(x>2*f)cut/=4;
            if(!background && k<2)cut/=6;
            if(background && near && s->age>=3 && x*2<=3*f+6)cut=limit;
            int diff=cut-s->cut[k];
            s->cut[k]+=diff>0?(diff+2)/3:diff;
        }
    }
}
#endif
