/* Speech coder of DMR: 160 values at 8 kHz -> 72 bits for the air; the mirror of the decoder in speech.c, of which this file is a part. Whole numbers only. Design and measurements: coder/enc.py.
   A frame goes out when the 300 values behind its middle have come: 47 ms */
#include "coder_tables.h"
enum { PH=140,HALF=110,KEEP=20+PH+N+PH+1+20,CODER_NOISE=99259,CODER_SCALE=-95811 };              /* values that must be there: from 140 before the middle of this frame to 140 behind that of the next, and half of the low pass */
typedef struct { s16 x[KEEP]; s32 low[2*PH+1]; s32 e[120]; s32 level[58]; s32 gain,at_e; int bands,at; u8 voiced,alive; } Coder;
typedef struct { u64 E[57],D[57]; s32 a[57]; u8 n[57]; int L; } Fit;
/* Pitch search needs next alongside pitch or way. Commit next to
   the encoder before the FFT, retaining only the selected old cost.
   Spectrum and candidate fits still need separate storage. */
typedef struct {
    union {
        s32 next[120];
        struct { s32 re[257],im[257]; };
    };
    union {
        struct { s32 y[2*PH+1],r[2*PH+1]; } pitch;
        s32 way[120];
        struct { s32 a[256],b[256]; } fft;
        Fit pair[2];
    } stage;
} CoderWork;
static CoderWork foreground;
static u32 period[120];                                  /* 1/256 values */
void coder_reset(Coder *s){ u8 *p=(u8*)s; for(u32 i=0;i<sizeof *s;i++)p[i]=0; s->bands=30; s->at=-1; for(int i=0;i<120;i++)period[i]=0xffffffffu/(t_step[i]>>8); }
static s32 lg64(u64 v){ int e=0; while(v>>32){ v>>=4; e+=4; } return lg((u32)v)+(e<<16); }
static u32 part(u64 a,u64 b){ while(b>>17){ a>>=1; b>>=1; } if(!b)return 0; u32 q=((u32)(a>131071?131071:a)<<15)/(u32)b; return q; }      /* a/b, 32768 = 1 */
/* E(P) of the standard for each of the 120 pitches, 32768 = 1: what a voice with this period leaves over. x: the middle */
static void leftover(Coder *s,const s16 *x,s32 *e,CoderWork *w){
    s32 *y=w->stage.pitch.y,*r=w->stage.pitch.r; s64 mean=0; u64 pw=0; int top=0;
    s32 *low=s->low; for(int i=0;i<2*PH+1-N;i++)low[i]=low[i+N];
    for(int n=s->alive?PH+1-N:-PH;n<=PH;n++){ s32 v=0; for(int k=1;k<=20;k++)v+=(x[n+k]+x[n-k])*t_low[k]/2; v+=x[n]*t_low[0]/2; low[n+PH]=v>>10; }      /* 16 times the value */
    for(int n=-PH;n<=PH;n++){ int d=n<0?-n:n; y[n+PH]=low[n+PH]; mean+=(s64)y[n+PH]*t_hear[d]; }      /* 16 times the value */
    s32 m=(s32)(mean>>21); for(int n=0;n<=2*PH;n++){ s32 v=y[n]-m; int d=n<PH?PH-n:n-PH; pw+=((u64)((s64)v*v)*t_hear[d])>>8; s32 u=(s32)(((s64)v*t_hear[d])>>10); y[n]=u; if(u<0)u=-u; if(u>top)top=u; }
    pw=(pw>>13)+256; int up=0; while(top>>up>1300)up++;                 /* 281 products of 11 bits fit into 31 */
    for(int n=0;n<=2*PH;n++)y[n]=y[n]>=0?y[n]>>up:-(-y[n]>>up);
    /* only every third product: nothing above 1 kHz is left in y, so nothing above 2 kHz in the products, and 2.67 kHz of them are enough. Periods below 19 do not occur */
    for(int k=0;k<=2*PH;k++){ if(k==1)k=18; s32 v=0; const s32 *a=y,*b=y+k; for(int n=2*PH+1-k;n>0;n-=3,a+=3,b+=3)v+=*a**b; r[k]=3*v; }
    /* r is in units of (16 x value x 2^11 / 2^up)^2: brought to those of pw, 1/2^21 of the window twice */
    int down=22-2*up;
    for(int i=0;i<120;i++){
        u32 P=period[i]; s64 a=r[0]; for(u32 p=P;(p>>8)+1<=2*PH;p+=P){ u32 k=p>>8,f=p&255; a+=2*((s64)r[k]*(256-f)+(s64)r[k+1]*f)>>8; }
        s64 v=(s64)pw-(down>=0?(a*P>>8)>>down:(a*P>>8)*(1<<-down)); int neg=v<0; u64 w=(u64)(neg?-v:v); s32 share=32768-(s32)(((u64)P*HEAR4)>>17); if(share<1638)share=1638;
        s32 q=(s32)part(w,(pw*(u32)share)>>15); e[i]=neg?-q:q;
    }
}
/* 512 real values, spectrum of the lines 0..256 */

#define TURN(a,c,d) ((s32)(((s64)(a)*(c)+(s64)(d))>>14))
static void spectrum(const s16 *x,CoderWork *w){                      /* the 512 real values as 256 complex ones, taken apart afterwards */
    s32 *a=w->stage.fft.a,*b=w->stage.fft.b,*re=w->re,*im=w->im; for(int i=0;i<256;i++)a[i]=b[i]=0;
    for(int n=-HALF;n<=HALF;n++){ int i=n&511,j=0,k=i>>1; for(int q=0;q<8;q++)j|=(k>>q&1)<<(7-q); s32 v=(s32)x[n]*t_look[n<0?-n:n]>>12; if(i&1)b[j]=v; else a[j]=v; }
    for(int i=0;i<256;i+=4){                             /* the first two steps need no multiplication */
        s32 p=a[i]+a[i+1],q=b[i]+b[i+1],r=a[i]-a[i+1],t=b[i]-b[i+1],u=a[i+2]+a[i+3],v=b[i+2]+b[i+3],w=a[i+2]-a[i+3],z=b[i+2]-b[i+3];
        a[i]=p+u; b[i]=q+v; a[i+2]=p-u; b[i+2]=q-v; a[i+1]=r+z; b[i+1]=t-w; a[i+3]=r-z; b[i+3]=t+w;
    }
    for(int n=4;n<256;n<<=1)for(int k=0;k<n;k++){ unsigned q=1024/n*k; /* 0..1023, sin is nonnegative */ s32 c=cos_at(q),s=-t_cos[q<512?512-q:q-512]; for(int i=k;i<256;i+=2*n){ int j=i+n; s32 u=TURN(a[j],c,-(s64)b[j]*s),v=TURN(a[j],s,(s64)b[j]*c); a[j]=a[i]-u; b[j]=b[i]-v; a[i]+=u; b[i]+=v; } }
    for(int k=0;k<=128;k++){
        int m=(256-k)&255,o=k&255; s32 c=t_cos[4*k],s=-t_cos[512-4*k],er=(a[o]+a[m])/2,ei=(b[o]-b[m])/2,dr=(b[o]+b[m])/2,di=(a[m]-a[o])/2,u=TURN(dr,c,-(s64)di*s),v=TURN(dr,s,(s64)di*c);
        re[k]=er+u; im[k]=ei+v; re[256-k]=er-u; im[256-k]=v-ei;
    }
}
/* every harmonic as one line of the window's shape: its size (logarithm), what is left over */
static void fit(int i,Fit *f,const CoderWork *work){
    const s32 *re=work->re,*im=work->im;
    u32 step=t_step[i]; f->L=t_bands[i];
    for(int l=1;l<=f->L;l++){
        u32 lo=(u32)(((u64)step*(u32)(2*l-1)+0xffffff)>>24),hi=(u32)(((u64)step*(u32)(2*l+1)+0xffffff)>>24),m=(u32)(((u64)step*(u32)l)>>15); if(hi>256)hi=256; if(!lo)lo=1;      /* m: 1/256 lines */
        s64 a=0,b=0; u64 E=0; u32 w2=0;
        for(u32 k=lo;k<hi;k++){ s32 d=(s32)(k<<8)-(s32)m; if(d<0)d=-d; u32 p=(u32)d>>4,g=(u32)d&15; s32 w=p>=272?0:(t_lobe[p]*(16-(s32)g)+t_lobe[p+1]*(s32)g)>>4; a+=(s64)re[k]*w; b+=(s64)im[k]*w; w2+=(u32)(w*w); E+=(u64)((s64)re[k]*re[k])+(u64)((s64)im[k]*im[k]); }
        a>>=12; b>>=12; u64 v=(u64)(a*a)+(u64)(b*b),got=v; if(!w2)w2=1; int up=0; while(got>>32){ got>>=1; up++; } u32 rec=0xffffffffu/(w2>>8?w2>>8:1);      /* 2^40/w2 */
        got=got*rec>>16; got=up?got<<(up>40?40:up):got; if(got>E)got=E; f->E[l]=E; f->D[l]=E-got; f->a[l]=lg64(v)/2-lg(w2)+(24<<16); f->n[l]=(u8)(hi>lo?hi-lo:1);
    }
}
static u32 near(const s16 *t,int n,int dim,const s32 *want,int use){ u32 best=~0u,at=0; for(int i=0;i<n;i++,t+=dim){ u32 e=0; for(int k=0;k<use;k++){ s32 d=(want[k]>>5)-t[k]/2; if(d<0)d=-d; if(d>16383)d=16383; e+=(u32)(d*d); } if(e<best){ best=e; at=(u32)i; } } return at; }      /* want: 1/65536, table 1/4096 */
static void place(u8 *b,const u8 *at,u32 v){ int n=0; while(at[n]<49)n++; for(int i=0;i<n;i++)if(v>>(n-1-i)&1)b[at[i]>>3]|=(u8)(128>>(at[i]&7)); }
static void quantise(Coder *s,const s32 *lv,int L,u8 *b){
    s32 pv[58],Z[58],C[4][18],R[8],G[8]; s32 m=0,old=0; for(int l=1;l<=L;l++){ m+=lv[l]/L; u32 at=(u32)(s->bands*l)*ONE/(u32)L,k=at>>16,f=at&0xffff; s32 x=s->level[k?k:1],y=s->level[k+1>(u32)s->bands?(u32)s->bands:k+1]; pv[l]=x+(s32)((s64)(y-x)*(s32)f>>16); old+=pv[l]/L; }
    s32 g=m+lg((u32)L)/2,far=0x7fffffff; u32 b2=0; for(u32 i=0;i<32;i++){ s32 d=t_dg[i]*16+s->gain/2-g; if(d<0)d=-d; if(d<far){ far=d; b2=i; } }
    for(int l=1;l<=L;l++)Z[l]=lv[l]-m-(s32)((s64)(pv[l]-old)*42598>>16);
    int l=1; for(int i=0;i<4;i++){ int J=t_blocks[4*L+i]; u32 unit=0x40000000u/(u32)J; for(int k=0;k<6;k++){ s64 v=0; if(k<J)for(int j=0;j<J;j++)v+=(s64)Z[l+j]*cosine((u32)(k*(2*j+1))*unit); C[i][k]=(s32)(v>>14)/J; } l+=J; s32 r=(s32)((s64)C[i][1]*92682>>16); R[2*i]=C[i][0]+r; R[2*i+1]=C[i][0]-r; }
    for(int k=0;k<8;k++){ s64 v=0; for(int i=0;i<8;i++)v+=(s64)R[i]*cosine((u32)(k*(2*i+1))<<27); G[k]=(s32)(v>>17); }
    place(b,f2,b2); place(b,f3,near(t_prba24,512,3,G+1,3)); place(b,f4,near(t_prba58,128,4,G+4,4));
    static const s16 *const H[4]={t_hocb5,t_hocb6,t_hocb7,t_hocb8}; static const u8 many[4]={32,16,16,8}; static const u8 *const F[4]={f5,f6,f7,f8}; for(int i=0;i<4;i++){ int J=t_blocks[4*L+i],use=J-2>4?4:J-2; if(use>0)place(b,F[i],near(H[i],many[i],4,C[i]+2,use)); }
    s32 now[58]; s32 gain=t_dg[b2]*16+s->gain/2; if(gain>13*ONE)gain=13*ONE; sizes(b,L,s->level,s->bands,gain,now); for(int i=1;i<=L;i++)s->level[i]=now[i]; s->gain=gain; s->bands=L;
}
static u32 guarded(u32 v){ return v<<11|rest(v<<11); }
/* 49 bits -> 72 of the air */
void coder_guard(const u8 b[7],u8 air[9]){
    u32 h=0,low=0; for(int i=0;i<49;i++){ u32 v=b[i>>3]>>(7-(i&7))&1; if(i<24)h=h<<1|v; else low=low<<1|v; }
    u32 u=h>>12,w[3],s=16*u,mask=0; for(int i=0;i<23;i++){ s=(s*173+13849)&0xffff; mask=mask<<1|s>>15; }
    w[0]=guarded(u); w[0]=w[0]<<1|(u32)(weight(w[0])&1); w[1]=guarded(h&0xfff)^mask; w[2]=low; for(int i=0;i<9;i++)air[i]=0;
    for(int i=0;i<72;i++){ int at=i==71?71:4*i%71,k=i<24?0:i<47?1:2,p=i<24?23-i:i<47?46-i:71-i; if(w[k]>>p&1)air[at>>3]|=(u8)(128>>(at&7)); }
}
/* time of the parts, only while command 1f measures */
volatile u32 coder_part[8]; static u32 part_t; static u8 parts;
#define PART(n) do{ if(parts){ u32 q=TICKS; coder_part[n]+=q-part_t; part_t=q; } }while(0)
static void encode_frame(Coder *s,const s16 in[N],u8 air[9],CoderWork *w){
    s32 *next=w->next; for(int i=0;i<KEEP-N;i++)s->x[i]=s->x[i+N]; for(int i=0;i<N;i++)s->x[KEEP-N+i]=in[i];
    const s16 *c=s->x+PH+20; if(parts)part_t=TICKS;
    leftover(s,c+N,next,w); s32 *e=s->e,cost[120]; if(!s->alive){ for(int i=0;i<120;i++)e[i]=next[i]; s->alive=1; }
    s32 *way=w->stage.way; s32 least=0x7fffffff; for(int i=0;i<120;i++){ way[i]=next[i]; if(i && way[i-1]+262<way[i])way[i]=way[i-1]+262; if(next[i]<least)least=next[i]; }      /* cheapest way to a pitch of the next frame */
    for(int i=119;i>=0;i--){ if(i<119 && way[i+1]+262<way[i])way[i]=way[i+1]+262; } for(int i=0;i<120;i++)if(way[i]>least+8192)way[i]=least+8192;
    PART(0);
    for(int i=0;i<120;i++){                              /* this frame, the next one and where the voice was before */
        s32 v=e[i]+way[i]*7/10; if(s->at>=0 && s->at_e<11469){ s32 d=(i>s->at?i-s->at:s->at-i)*197; v+=d>6554?6554:d; } cost[i]=v-13*(119-i);
    }
    int i=0; for(int j=1;j<120;j++)if(cost[j]<cost[i])i=j;
    for(int q=4;q>1;q--){ u32 P=period[i]/(u32)q; if(P<period[119])continue; int j=0; u32 far=~0u; for(int k=0;k<120;k++){ u32 d=period[k]>P?period[k]-P:P-period[k]; if(d<far){ far=d; j=k; } } int lo=j>2?j-2:0,hi=j+3>120?120:j+3,k=lo; for(j=lo;j<hi;j++)if(e[j]<e[k])k=j; if(cost[k]<cost[i]+1638){ i=k; break; } }
    s32 selected=e[i];
    for(int k=0;k<120;k++)e[k]=next[k];
    PART(1); spectrum(c,w); PART(2); Fit *f=w->stage.pair; int pick=-1,which=0; u32 bad=~0u;
    for(int d=-1;d<2;d++){ int k=i+d; if(k<0 || k>119)continue; Fit *t=&f[which^1]; fit(k,t,w); int to=t->L/2>4?t->L/2:4; u64 D=0,E=1; for(int l=1;l<to;l++){ D+=t->D[l]; E+=t->E[l]; } u32 r=part(D,E); if(r<bad){ bad=r; pick=k; which^=1; } }
    PART(3); Fit *t=f+which; int L=t->L; u32 step=t_step[pick]; s->at=pick; s->at_e=selected; u64 Eb[8]={0},Db[8]={0},top=1; u8 band[58];
    for(int l=1;l<=L;l++){ u32 k=(u32)(((u64)step*(u32)l)>>28); band[l]=(u8)(k>7?7:k); Eb[band[l]]+=t->E[l]; Db[band[l]]+=t->D[l]; }
    for(int k=0;k<8;k++)if(Eb[k]>top)top=Eb[k];
    static const u16 thr[8]={13107,13107,12452,11796,11141,10486,9830,9830}; s32 want[8],share[8];
    for(int k=0;k<8;k++){ u32 T=(u32)thr[k]*(s->voiced?115u:95u)/100u; if(selected>=16384)T=T*6/10; want[k]=(s32)T-(s32)part(Db[k],Eb[k]+1); share[k]=(s32)pw((lg64(Eb[k]+1)-lg64(top))/2,12)+82; }
    u32 row=0; s32 low=0x7fffffff; for(u32 r=0;r<32;r++){ s32 v=0; for(int k=0;k<8;k++)v+=(t_voiced[r]>>k&1?-want[k]:want[k])/8*share[k]>>3; if(v<low){ low=v; row=r; } }
    s->voiced=t_voiced[row]&1; _Alignas(4) u8 b[8]={0}; /* 49 bits, padded for aligned stores */ place(b,f0,(u32)pick); place(b,f1,row); s32 lv[58],less=-150019-(lg(step)-(32<<16)+173768)/2;
    /* the size a wave must have in the decoder. re and im carry 8 times the value */
    for(int l=1;l<=L;l++){ int v=t_voiced[row]>>band[l]&1; s32 a=v?t->a[l]+ONE-(lg(LOBE0)-(8<<16)):(lg64(t->E[l]+1)-lg(t->n[l])-(lg(POWER0)-(8<<16)))/2-CODER_NOISE-less; a+=CODER_SCALE-(3<<16); if(a<-4*ONE)a=-4*ONE; lv[l]=a; }
    PART(4); quantise(s,lv,L,b); PART(5); coder_guard(b,air); PART(6);
}

void coder_frame(Coder *s,const s16 in[N],u8 air[9]){ encode_frame(s,in,air,&foreground); }
