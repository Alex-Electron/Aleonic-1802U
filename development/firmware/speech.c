#include "speech.h"
#ifdef __mips__
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"      /* L is never below 9: t_bands; the checks on the computer (address, undefined) run over it */
#pragma GCC optimize("O2","no-tree-loop-distribute-patterns")
#endif
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
#include "tables.h"
enum { N=160,ONE=65536 };
static s32 lg(u32 v){                                   /* log2, 1/65536; of 0: very little */
    if(!v)return -(40<<16); int e=0; while(!(v>>31)){ v<<=1; e--; }
    u32 i=v>>23&255,f=v>>7&0xffff; return ((e+31)<<16)+t_log[i]+(s32)((u32)(t_log[i+1]-t_log[i])*f>>16);
}
static u32 pw(s32 x,int q){                             /* 2^x with q bits behind the point */
    int e=(x>>16)+q; u32 i=(u32)x>>8&255,f=(u32)x&255,m=65536u+t_exp[i]+((u32)(t_exp[i+1]-t_exp[i])*f>>8); e-=16; return e>=15?0x7fffffff:e>=0?m<<e:e>-31?m>>-e:0;
}
/* Exact quarter-wave reconstruction, including quadrant boundaries. */
static inline int cos_at(unsigned i){
    unsigned j=i&1023;
    int v=t_cos[j>512?1024-j:j];
    return ((i+512)&1024)?-v:v;
}
static int cosine(u32 phase){ return cos_at((phase+(1u<<20))>>21); }      /* 16384 = 1 */
/* --- 72 bits of the air -> 49 --- */
static u32 rest(u32 w){ for(int b=22;b>=11;b--)if(w>>b&1)w^=0xc75u<<(b-11); return w; }
/* Golay (23,12). Multiplication by x modulo the generator rotates
   the 23-bit error left. Every nonzero syndrome reaches 1..467 in
   at most 22 rotations (exhaustive checkgolay125.py). Undo those
   rotations on the packed correction. No mutable startup table. */
static const u16 wrong[468]={
    0,0,1057,1056,2114,2112,2113,2080,3171,3168,3169,3104,
    3170,3136,3137,17861,4228,4224,4225,4128,4226,4160,4161,23053,
    4227,4192,4193,21099,4194,21800,18918,12615,5285,5280,5281,5152,
    5282,5184,5185,17859,5283,5216,5217,17858,5218,17857,17856,17966,
    5284,5248,5249,15623,5250,11590,22156,20041,5251,18860,22857,22022,
    19975,23183,13672,17860,6342,6336,6337,6176,6338,6208,6209,22119,
    6339,6240,6241,13640,6242,21004,18916,22889,6340,6272,6273,17801,
    6274,11589,18915,20936,6275,22983,18914,22021,18913,20013,19023,18912,
    6341,6304,6305,23186,6306,11588,16680,15788,6307,19945,12647,22020,
    23213,18695,21098,17862,6308,11586,19917,22019,11584,11626,23079,11585,
    21032,22017,22016,22192,14729,11587,18917,22018,7399,7392,7393,7200,
    7394,7232,7233,22118,7395,7264,7265,18953,7266,15787,23176,12612,
    7396,7296,7297,15621,7298,21073,14697,12611,7299,22982,22061,12610,
    19973,12609,12608,12682,7397,7328,7329,15620,7330,22921,18858,21003,
    7331,22154,12646,23149,19972,18694,21993,17863,7332,15617,15616,15848,
    19971,21965,23078,15618,19970,17769,21070,15619,20080,19968,19969,12613,
    7398,7360,7361,22114,7362,22113,22112,22195,7363,22980,12645,21039,
    17737,18693,16845,22115,7364,22979,21002,18859,13704,16873,23077,22116,
    22976,23246,19752,22977,22155,22978,18919,12614,7365,17933,12643,14665,
    20974,18691,23076,22117,12641,18690,12683,12640,18688,19016,12642,18689,
    22089,21100,23074,15622,23073,11591,23249,23072,15786,22981,12644,22023,
    19974,18692,23075,20905,8456,8448,8449,8224,8450,8256,8257,18827,
    8451,8288,8289,13638,8290,21796,23175,19983,8452,8320,8321,15589,
    8322,21795,20010,20934,8323,21794,16844,23121,21792,22185,13669,21793,
    8453,8352,8353,15588,8354,21101,16678,23210,8355,23051,22130,20873,
    15754,18662,13668,17864,8356,15585,15584,15847,23118,17932,13667,15586,
    21030,19914,13666,15587,13665,21797,13739,13664,8454,8384,8385,13635,
    8386,23087,16677,20932,8387,13633,13632,13738,19915,18661,22060,13634,
    8388,20048,23211,20930,13703,20929,20928,21134,21029,15755,19751,13636,
    23050,21798,18920,20931,8389,21964,16674,20011,16673,18659,16905,16672,
    21028,18658,23022,13637,18656,19015,16675,18657,21027,22953,18826,15590,
    22127,11592,16676,20933,21137,21024,21025,22024,21026,18660,13670,23148,
    8455,8416,8417,15524,8418,16842,23171,17833,8419,20012,23170,21963,
    23169,18629,23252,23168,8420,15521,15520,15845,13702,23147,22096,15522,
    18794,21005,19750,15523,17902,21799,23172,12616,8421,15489,15488,15844,
    22059,18627,19916,15490,14761,18626,17930,15491,18624,19014,23173,18625,
    15392,15841,15840,15855,20809,15425,15424,15842,23212,15457,15456,15843,
    19976,18628,13671,15458,8422,20841,18990,23052,13700,18595,15722,22120,
    22031,18594,19748,13639,18592,19013,23174,18593,13698,22058,19747,15557,
};
static u32 get_wrong(u32 i){
    if(!i)return 0;
    unsigned n=0;
    while(i>=468){
        i=(i<<1)^((i&1024)?0xc75u:0);
        n++;
    }
    u32 t=wrong[i];
    u32 e=(1u<<(t&31))|(1u<<((t>>5)&31))|(1u<<(t>>10));
    return (e>>n)|((e<<(23-n))&0x7fffffu);
}
static int weight(u32 x){ int n=0; for(;x;x&=x-1)n++; return n; }
int speech_check(const u8 air[9],u8 out[7]){
    u32 w[3]={0,0,0};
    for(int i=0;i<72;i++){ int at=i==71?71:4*i%71; u32 b=air[at>>3]>>(7-(at&7))&1; int k=i<24?0:i<47?1:2; w[k]=w[k]<<1|b; }
    u32 a=w[0]>>1,e=get_wrong(rest(a)); a^=e; int n=weight(e),even=weight(a)&1; if(even!=(int)(w[0]&1)){ if(n>=3)n=99; else n++; }      /* an extended code: three are repaired, four are noticed */
    u32 u=a>>11,s=16*u,mask=0; for(int i=0;i<23;i++){ s=(s*173+13849)&0xffff; mask=mask<<1|s>>15; }
    u32 c=w[1]^mask,f=get_wrong(rest(c)); c^=f; n=n>=99?99:n+weight(f)+(n<<8);
    u32 high=u<<12|c>>11; for(int i=0;i<7;i++)out[i]=0; for(int i=0;i<49;i++)out[i>>3]=(u8)(out[i>>3]|(i<24?high>>(23-i)&1:w[2]>>(48-i)&1)<<(7-(i&7)));
    return n;
}
static u32 field(const u8 *b,const u8 *at){ u32 v=0; for(;*at<49;at++)v=v<<1|(b[*at>>3]>>(7-(*at&7))&1u); return v; }
static const u8 f0[]={0,1,2,3,37,38,39,99},f1[]={4,5,6,7,35,99},f2[]={8,9,10,11,36,99},f3[]={12,13,14,15,16,17,18,19,43,99},f4[]={20,21,22,23,40,41,42,99},f5[]={24,25,26,27,44,99},f6[]={28,29,30,45,99},f7[]={31,32,33,46,99},f8[]={34,47,48,99};
void speech_reset(Speech *s){ u32 c=s->chance; u8 *p=(u8*)s; for(u32 i=0;i<sizeof *s;i++)p[i]=0; s->chance=c|1; s->bands=30; s->step=0x03000000; }
static u32 roll(Speech *s){ return s->chance=s->chance*1664525u+1013904223u; }
/* --- the size of every harmonic --- */
static void sizes(const u8 *b,int L,const s32 *prev,int prevL,s32 gain,s32 *level){
    s32 G[8],R[8],C[4][18],T[57]; const s16 *p=t_prba24+3*field(b,f3),*q=t_prba58+4*field(b,f4); G[0]=0; for(int i=0;i<3;i++)G[1+i]=p[i]; for(int i=0;i<4;i++)G[4+i]=q[i];
    for(int i=0;i<8;i++){ s64 v=0; for(int m=1;m<8;m++)v+=(s64)2*G[m]*cosine((u32)(m*(2*i+1))<<27); R[i]=(s32)(v>>10); }      /* 1/65536 from here on */
    for(int i=0;i<4;i++){ C[i][0]=(R[2*i]+R[2*i+1])>>1; C[i][1]=(s32)((s64)(R[2*i]-R[2*i+1])*23170>>16); }
    const s16 *H[4]={t_hocb5+4*field(b,f5),t_hocb6+4*field(b,f6),t_hocb7+4*field(b,f7),t_hocb8+4*field(b,f8)}; int l=1; s32 mean=0,old=0;
    for(int i=0;i<4;i++){
        int J=t_blocks[4*L+i]; for(int k=2;k<J;k++)C[i][k]=k<6?H[i][k-2]*16:0;
        u32 unit=0x40000000u/(u32)J;                   /* a quarter of a turn / J */
        for(int j=0;j<J;j++){ s64 v=(s64)C[i][0]*16384; for(int k=1;k<J && k<6;k++)v+=(s64)2*C[i][k]*cosine((u32)(k*(2*j+1))*unit); T[l]=(s32)(v>>14); mean+=T[l++]; }
    }
    for(l=1;l<=L;l++){ u32 at=(u32)(prevL*l)*ONE/(u32)L,k=at>>16,f=at&0xffff; s32 x=prev[k?k:1],y=prev[k+1>(u32)prevL?(u32)prevL:k+1]; level[l]=x+(s32)((s64)(y-x)*(s32)f>>16); old+=level[l]; }
    s32 m=old/L,d=gain-lg((u32)L)/2-mean/L; for(l=1;l<=L;l++)level[l]=T[l]+(s32)((s64)(level[l]-m)*42598>>16)+d;      /* 0.65 */
}
/* --- louder peaks: the enhancement of the standard, done with logarithms --- */
static void enhance(s32 *a,int L,u32 step){
    u32 p0=0,p2=0; s32 p1=0; s32 top=a[1]; for(int l=2;l<=L;l++)if(a[l]>top)top=a[l];
    for(int l=1;l<=L;l++){ u32 m=pw(a[l]-top,14),e=m*m>>6; p0+=e; p1+=(s32)(((s64)(s32)e*cosine((u32)l*step))>>14); }      /* against the largest one */
    s32 r=0; { u32 x=(u32)(p1<0?-p1:p1); if(x>=p0)r=16383; else for(int i=0;i<14;i++){ x<<=1; r<<=1; if(x>=p0){ x-=p0; r|=1; } } if(p1<0)r=-r; }      /* p1/p0 */
    s32 one=1<<28,rr=r*r,k=104372-(lg(step)-(32<<16)+173768)-(lg(p0)-(22<<16))-lg((u32)(one-rr>4096?one-rr:4096));      /* 0.96 pi / pitch / power / (1-r^2) */
    for(int l=1;l<=L;l++){
        if(8*l>L){ s32 x=one+rr-2*r*cosine((u32)l*step); s32 w=(2*(a[l]-top)+k+lg(x>0?(u32)x:1))>>2; if(w<-ONE)w=-ONE; if(w>17239)w=17239; a[l]+=w; }
        u32 m=pw(a[l]-top,14); p2+=m*m>>6;
    }
    k=(lg(p0)-lg(p2))/2; for(int l=1;l<=L;l++)a[l]+=k;
}
/* --- 256 values of noise with the wanted spectrum: the real part of a transform back --- */
static void transform(s32 *re,s32 *im){
    for(u32 i=1,j=0;i<256;i++){ u32 b=128; for(;j&b;b>>=1)j^=b; j^=b; if(i<j){ s32 t=re[i]; re[i]=re[j]; re[j]=t; t=im[i]; im[i]=im[j]; im[j]=t; } }
    for(u32 n=1;n<256;n<<=1)for(u32 k=0;k<n;k++){
        s32 c=cos_at(1024/n*k),s=cos_at((1024/n*k+1536)&2047);
        for(u32 i=k;i<256;i+=2*n){ u32 j=i+n; s32 x=(s32)(((s64)re[j]*c-(s64)im[j]*s)>>14),y=(s32)(((s64)re[j]*s+(s64)im[j]*c)>>14); re[j]=re[i]-x; im[j]=im[i]-y; re[i]+=x; im[i]+=y; }
    }
}
static void noise(Speech *s,const s32 *size,const u8 *voiced,int L,u32 step,s32 *to){
    static s32 im[256]; for(int i=0;i<256;i++)to[i]=im[i]=0;
    for(int l=1;l<=L;l++)if(!voiced[l]){
        u32 a=(u32)(((u64)(2*l-1)*step+(1<<24))>>25),b=(u32)(((u64)(2*l+1)*step+(1<<24))>>25); if(b>128)b=128; if(!a)a=1;      /* lines of 31.25 Hz */
        s32 m=size[l]*38/32; for(;a<b;a++){ u32 r=roll(s); to[a]=(s32)((s64)m*cosine(r)>>14); im[a]=(s32)((s64)m*cosine(r-0x40000000u)>>14); }      /* so loud that it fits to the harmonics */
    }
    transform(to,im);
}
static void play(s32 *x,u32 phase,u32 step,s32 size,int rising){          /* one harmonic that comes or goes */
    int a=rising?55:0,b=rising?N:106; phase+=step*(u32)a; for(int n=a;n<b;n++,phase+=step)x[n]+=(s32)((u32)size*t_fall[rising?N-n:n]>>15)*cosine(phase)>>14;
}
/* everything between the middle of the frame before and the middle of this one */
static void synth(Speech *s,const s32 *a,const u8 *voiced,int L,u32 step,s16 *out){
    static s32 x[N],size[58],now[256]; static u32 start[58]; int top=L>s->bands?L:s->bands; for(int n=0;n<N;n++)x[n]=0;
    for(int l=0;l<58;l++){ u32 v=l && l<=L?pw(a[l],3):0; size[l]=v>65535?65535:(s32)v; }
    u32 phase=s->phase+(u32)(((u64)s->step+step)*(N/2));
    { static s32 B[58+20+20]; static const u16 odd[10]={28836,9612,5767,4119,3204,2621,2218,1922,1696,1518};      /* 0.44/m: the phases of the shortest pulse with these sizes */
      for(int l=1;l<78;l++)B[19+l]=l<=L?a[l]:B[19+L]-47186*(l-L); B[19]=0; for(int l=1;l<20;l++)B[19-l]=B[19+l];
      for(int l=1;l<=56;l++){ s64 v=0; for(int k=0;k<10;k++)v+=(s64)(B[19+l+2*k+1]-B[19+l-2*k-1])*odd[k]; start[l]=phase*(u32)l+(u32)(s32)((v>>16)*10430>>0); } }      /* radians/65536 -> turns */
    for(int l=1;l<=top;l++){
        int p=l<=s->bands && s->voiced[l],c=l<=L && voiced[l]; u32 w=s->step*(u32)l,v=step*(u32)l; if(!p && !c)continue;
        s32 dw=(s32)(step-s->step),big=(s32)(step/10);
        if(p && c && l<8 && dw<big && dw>-big){          /* it goes on: pitch and size slide */
            s32 slide=dw*l/N,extra=(s32)(start[l]-s->start[l]-(u32)((s64)((u64)s->step+step)*l*(N/2)))/N,z=s->size[l]*256,dz=(size[l]-s->size[l])*256/N; u32 h=s->start[l],i=w+(u32)extra+(u32)(slide/2);
            for(int n=0;n<N;n++){ x[n]+=(z>>8)*cosine(h)>>14; h+=i; i+=(u32)slide; z+=dz; }
        }else{ if(p)play(x,s->start[l],w,s->size[l],0); if(c)play(x,start[l]-v*N,v,size[l],1); }
    }
    noise(s,size,voiced,L,step,now);
    for(int n=0;n<N;n++){
        s64 u=0; if(n<106)u=(s64)s->noise[n]*t_share[n]; if(n>=55)u+=(s64)now[n+96]*t_share[N-n];
        s32 v=x[n]*2+(s32)(u>>15); v=v*5/32; if(v>24000){ v=24000+(v-24000)/4; if(v>32767)v=32767; } if(v<-24000){ v=-24000+(v+24000)/4; if(v<-32768)v=-32768; } out[n]=(s16)v;
    }
    for(int i=0;i<256;i++)s->noise[i]=now[i]; for(int l=0;l<58;l++){ s->size[l]=size[l]; s->start[l]=start[l]; s->voiced[l]=l<=L && voiced[l]; } s->bands=L; s->step=step; s->phase=phase;
}
static s32 kept[58]; static u8 kept_voiced[58];
static int again(Speech *s,s16 *out){                   /* nothing usable: the frame before once more, each time softer, then silence */
    int k=++s->repeats; if(!s->alive || k>3){ s32 a[58]; u8 v[58]; for(int l=0;l<58;l++){ a[l]=-(20<<16); v[l]=1; } synth(s,a,v,s->bands,s->step,out); if(k>3){ s->repeats=4; s->alive=0; } return SPEECH_MUTED; }
    for(int l=0;l<58;l++)kept[l]-=k*32768; synth(s,kept,kept_voiced,s->bands,s->step,out); return SPEECH_REPEATED;
}
/* tones: keys and signals of the network. The frame says it six times over */
static int tone(Speech *s,const u8 *b,s16 *out){
    static const u16 row[4]={697,770,852,941},col[4]={1209,1336,1477,1633}; static const u8 keys[16]={13,0,1,2,4,5,6,8,9,10,3,7,11,15,12,14}; static u32 pa,pb;
    u32 id[4]; for(int c=0;c<4;c++){ id[c]=0; for(int i=0;i<8;i++){ int at=12+8*c+i; id[c]=id[c]<<1|(b[at>>3]>>(7-(at&7))&1u); } }
    u32 t=id[0]==id[1] || id[0]==id[2] || id[0]==id[3]?id[0]:id[1]==id[2] || id[1]==id[3]?id[1]:id[2]==id[3]?id[2]:0,f=0,g=0,size=(u32)((b[0]&3)<<5)|b[1]>>3;
    if(t>=5 && t<=122)f=t*125; else if(t>=128 && t<=143){ f=row[keys[t-128]>>2]*4u; g=col[keys[t-128]&3]*4u; } else if(t!=255)return 0;
    if(!s->said){ pa=pb=0; } u32 m=f?pw((s32)size*11602-(3<<16),0):0; if(m>12000)m=12000; if(g)m=m*7/10;      /* 1.07 dB each */
    for(int n=0;n<N;n++){ out[n]=(s16)((s32)m*(cosine(pa)+(g?cosine(pb):0))>>14); pa+=f*134218u; pb+=g*134218u; }      /* 2^32/8000/4 */
    s32 a[58]; u8 v[58]; s16 dump[N]; for(int l=0;l<58;l++){ a[l]=-(20<<16); v[l]=1; } synth(s,a,v,s->bands,s->step,dump); for(int n=0;n<N;n++)out[n]=(s16)(out[n]+dump[n]*(N-n)/N); s->alive=1; s->repeats=0; return 1;
}
int speech_frame(Speech *s,const u8 air[9],s16 out[N]){
    u8 b[7]; if(!air){ s->said=0; s->errors=99; return again(s,out); } int e=speech_check(air,b),L,quiet=0; u32 pitch=field(b,f0),step; s->errors=e==99?99:e&255;
    s->rate+=((e==99?7:e&255)*1394-s->rate)/20; if(s->rate>7537){ s->said=0; s->repeats=4; return again(s,out); }      /* 0.115 of the protected bits wrong for a while: silence instead of babble */
    if(e==99 || (e>>8>=2 && (e&255)>=6)){ s->said=0; return again(s,out); }
    if(b[0]>>2==63){ int ok=tone(s,b,out); s->said=(u8)ok; return ok?SPEECH_TONE:again(s,out); }
    s->said=0; if(pitch>=120 && pitch!=124 && pitch!=125)return again(s,out);
    if(pitch>=120){ quiet=1; L=14; step=1u<<27; }else{ L=t_bands[pitch]; step=t_step[pitch]; }
    u32 row=quiet?0:t_voiced[field(b,f1)]; s32 gain=t_dg[field(b,f2)]*16+s->gain/2; if(gain>13*ONE)gain=13*ONE;
    s32 level[58],a[58]; u8 v[58]; sizes(b,L,s->level,s->bands_kept?s->bands_kept:30,gain,level);
    s32 less=-150019-(lg(step)-(32<<16)+173768)/2;      /* 0.2046/sqrt(w): noise instead of a harmonic */
    for(int l=1;l<=L;l++){ u32 c=(u32)(((u64)step*(u32)l)>>28); v[l]=(u8)(row>>(c>7?7:c)&1); a[l]=level[l]+(v[l]?0:less)-(quiet?150019:0); }
    enhance(a,L,step); synth(s,a,v,L,step,out);
    if(!quiet){ s->gain=gain; s->bands_kept=L; for(int l=1;l<=L;l++)s->level[l]=level[l]; }
    for(int l=1;l<58;l++){ kept[l]=l<=L?a[l]:0; kept_voiced[l]=l<=L?v[l]:0; } s->repeats=0; s->alive=1; return quiet?SPEECH_SILENCE:SPEECH_GOOD;
}
#ifdef __mips__
#define TICKS (*(volatile u32*)0xa1a02014u)
#else
#define TICKS 0u
#endif
#define SPEECH_CODER
#ifdef SPEECH_CODER
#include "coder.h"
#endif
/* command 1f: how long the coder takes, and whether this processor calculates what the computer does: 50 frames of a made-up voice, nothing of the microphone. coder_seen: TICKS of all, of the longest, sum of the bits */
volatile u32 coder_seen[4];
static void made_up(u32 frame,s16 *x){ static u32 r; if(!frame)r=1; for(int n=0;n<N;n++){ u32 t=frame*N+(u32)n,p=t%(60+frame/2); r=r*1664525u+1013904223u; x[n]=(s16)((p<8?(8-(s32)p)*900:-(s32)p*8)+((s32)r>>(frame%10>6?18:23))); } }
/* main.c permits command 1f only outside TX and relay wait.
   Both users reset before use. Recorder state is always independent. */
static Coder talker;
void coder_bench(void){
    Coder *c=&talker; s16 x[N]; u8 a[9]; u32 sum=1,all=0,top=0; coder_reset(c); coder_seen[3]=0; for(int i=0;i<8;i++)coder_part[i]=0; parts=1;
    for(u32 f=0;f<50;f++){ made_up(f,x); u32 t=TICKS; coder_frame(c,x,a); t=TICKS-t; all+=t; if(t>top)top=t; for(int i=0;i<9;i++)sum=(sum^a[i])*16777619u; }
    parts=0; coder_seen[0]=all; coder_seen[1]=top; coder_seen[2]=sum; coder_seen[3]=1;
}
static Coder rec_coder;
void rec_coder_reset(void){ coder_reset(&rec_coder); }
void rec_coder_frame(const s16 *x,u8 *air){ coder_frame(&rec_coder,x,air); }
/* Recorder only. Prime two frames of lookahead without advancing
   quantisation history: the decoder starts from reset at slot byte 0.
   The live DMR coder has its own state and timing. */
void rec_coder_push(const s16 *x,u8 *base,u32 index){
    if(index<2){
        for(int i=0;i<N;i++)rec_coder.x[KEEP-2*N+index*N+i]=x[i];
        if(index==1){
            leftover(&rec_coder,rec_coder.x+PH+20+N,rec_coder.e,&foreground);
            rec_coder.alive=1;
        }
    }else coder_frame(&rec_coder,x,base+9*(index-2));
}
void rec_coder_finish(s16 *work,u8 *base,u32 frames){
    for(int i=0;i<N;i++)work[i]=0;
    rec_coder_push(work,base,frames);
    rec_coder_push(work,base,frames+1);
}
#ifdef OWN_TX
/* for tx/dmr.h. talk_source: the microphone; with mic_use 0 (emulator) the made-up voice speaks */
#include "tx/say.h"
int mic_take(int16_t *x); extern uint32_t mic_use;      /* sound.c */
/* talk_piece can interrupt recorder encoding. */
static CoderWork irq_work; static Say say; static u32 made_at,made_n;
void coder_start(void){ coder_reset(&talker); { static int kept; if(kept)kept=say.gain; say_init(&say); if(kept)say.gain=kept<512?512:kept; kept=1; } made_at=made_n=0; }
int say_level(void){ return say.peak; }
void coder_next(const s16 *x,u8 *air){ encode_frame(&talker,x,air,&irq_work); }
void talk_source(s16 *x,int silent){ static s16 m[N],y[120]; int got=mic_take(y); for(int i=0;i<120;i++){ if(mic_use){ if(silent || !got)y[i]=0; continue; } if(silent){ y[i]=0; continue; } if(!made_n)made_up(made_at++,m); y[i]=m[made_n]; made_n=made_n==N-1?0:made_n+1; } say_piece(&say,y,x); }
#endif
