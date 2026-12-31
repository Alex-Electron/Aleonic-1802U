#ifndef ALEONIC_REPLAY
#define ALEONIC_REPLAY
#include <stdint.h>
enum { RP_BLOCKS=1000, RP_N=120 };
typedef struct {
    union { uint8_t pcm[RP_BLOCKS][RP_N]; uint8_t packed[4000][48]; };
    uint32_t depth,hold,generation,gap;
    uint32_t next,count,read,left;
} Replay;
/* G.711 mu-law. The first 132 units are bias, not signal. */
static inline uint8_t rp_encode(int16_t sample){
    unsigned x=sample<0?-(int)sample:sample;
    if(x>32635)x=32635;
    x+=132;
    unsigned e=0;
    if(x>=2048){e+=4;x>>=4;}
    if(x>=512){e+=2;x>>=2;}
    if(x>=256){e++;x>>=1;}
    return (uint8_t)((sample<0?127:255) ^ (e<<4) ^ ((x>>3)&15));
}
static inline int16_t rp_decode(uint8_t code){
    unsigned b=code^255;
    int x=(int)((132+((b&15)<<3))<<((b>>4)&7))-132;
    return (int16_t)(b&128?-x:x);
}
/* Extended history: independent 15 ms ADPCM blocks. Raw first sample,
   index, then 119 signed 3-bit differences, low bits first. */
static const int rp_steps[]={
  8,10,13,16,20,25,31,39,49,61,76,95,119,149,186,233,
  291,364,455,569,711,889,1111,1389,1736,2170,2713,3391,
  4239,5299,6624,8280,10350,12938,16173,20216,25270,31588};
static inline int rp_step(int x,int *index,unsigned code){
    unsigned m=code&3;
    int d=(int)m*rp_steps[*index];
    x+=code&4?-d:d;
    int k=*index+(m==3?3:m==2?1:m==0?-1:0);
    *index=k<0?0:k>37?37:k;
    return x<-32768?-32768:x>32767?32767:x;
}
static inline void rp_pack(uint8_t *b,const int16_t *y){
    int x=y[0],k=0,d=y[1]-x;
    if(d<0)d=-d;
    while(k<37 && rp_steps[k]*2<d)k++;
    *b++=(uint8_t)x; *b++=(uint16_t)x>>8; *b++=k;
    unsigned bits=0,n=0;
    for(unsigned i=1;i<RP_N;i++){
        d=y[i]-x;
        int a=2*(d<0?-d:d),q=rp_steps[k];
        unsigned c=(d<0?4u:0u)|(unsigned)((a>=q)+(a>=3*q)+(a>=5*q));
        x=rp_step(x,&k,c);
        bits|=c<<n;n+=3;
        if(n>=8){*b++=(uint8_t)bits;bits>>=8;n-=8;}
    }
    *b=(uint8_t)bits;
}
static inline void rp_unpack(const uint8_t *b,int16_t *y){
    int x=(int16_t)(b[0]+256*b[1]),k=b[2]>37?37:b[2];
    b+=3;y[0]=x;
    unsigned bits=0,n=0;
    for(unsigned i=1;i<RP_N;i++){
        if(n<3){bits|=(unsigned)*b++<<n;n+=8;}
        y[i]=x=rp_step(x,&k,bits&7);bits>>=3;n-=3;
    }
}
static inline unsigned rp_cap(const Replay *r){return RP_BLOCKS<<r->depth;}
static inline void rp_clear(Replay *r){
    r->count=r->next=r->read=r->left=r->gap=r->hold=0;r->generation++;
}
static inline void rp_pos(Replay *r,unsigned left){
    r->left=left;
    r->read=(r->next+rp_cap(r)-left)%rp_cap(r);
}
static inline int rp_toggle(Replay *r){
    if(r->left){r->left=0;return -1;}
    rp_pos(r,r->count);
    return (int)r->left;
}
static inline void rp_seek(Replay *r,int ticks){
    if(!r->left)return;
    if(ticks>60)ticks=60;
    if(ticks< -60)ticks=-60;
    int left=(int)r->left-ticks*67;
    rp_pos(r,left<1?1u:(unsigned)left>r->count?r->count:(unsigned)left);
}
static inline void rp_push(Replay *r,const int16_t *y){
    if(r->left || r->hold)return;
    if(r->depth)rp_pack(r->packed[r->next],y);
    else for(unsigned i=0;i<RP_N;i++)r->pcm[r->next][i]=rp_encode(y[i]);
    if(++r->next==rp_cap(r))r->next=0;
    if(r->count<rp_cap(r))r->count++;
    r->generation++;
}
static inline void rp_pull(Replay *r,int16_t *y){
    if(!r->left)return;
    if(r->depth)rp_unpack(r->packed[r->read],y);
    else for(unsigned i=0;i<RP_N;i++)y[i]=rp_decode(r->pcm[r->read][i]);
    if(++r->read==rp_cap(r))r->read=0;
    r->left--;
}
#endif
