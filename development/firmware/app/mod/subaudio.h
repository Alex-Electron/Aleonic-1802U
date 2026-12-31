#ifndef SUBAUDIO_H
#define SUBAUDIO_H
#include "sub_table.h"
/* 4 kHz sign samples. Keep this detector out of the PCM processing path.
   Low half = Hz x10, or 0x8000 | normal DCS. High half = inverted alias. */
static const unsigned short hz[]={670,693,719,744,770,797,825,854,885,915,948,974,1000,1035,1072,1109,1148,1188,1230,1273,1318,1365,1413,1462,1514,1567,1598,1622,1655,1679,1713,1738,1773,1799,1835,1862,1899,1928,1966,1995,2035,2065,2107,2181,2257,2291,2336,2418,2503,2541};
#define SUB_N (sizeof(hz)/sizeof(hz[0]))
typedef struct {
 unsigned last,run,first;
 unsigned bits,nbits,match,at,digital,age,analog,level;
} SubBits;
/* Only the background detector needs the 50 correlators. */
typedef struct {
 SubBits data;
 unsigned phase[SUB_N],samples;
 int inphase[SUB_N],quadrature[SUB_N],sum;
} SubDetector;
static unsigned sub_code(unsigned w){
 unsigned k=w;
 for(unsigned i=1;i<23;i++){
  w=(w>>1)|((w&1)<<22);
  if(w<k)k=w;
 }
 unsigned l=0,h=sizeof(patterns)/sizeof(patterns[0]);
 while(l<h){
  unsigned m=(l+h)/2;
  if(patterns[m].pattern==k)return 0x8000u|patterns[m].normal|((unsigned)patterns[m].inverse<<16);
  if(patterns[m].pattern<k)l=m+1;else h=m;
 }
 return 0;
}
static inline unsigned sub_tone(unsigned n,unsigned samples){

 unsigned f=(20000*n+samples/2)/samples,best=0,diff=~0u;
 for(unsigned i=0;i<sizeof(hz)/sizeof(hz[0]);i++){
  unsigned d=f>hz[i]?f-hz[i]:hz[i]-f;
  if(d<diff){diff=d;best=hz[i];}
 }
 return diff*1000<=best*6?best:0;
}
static void sub_edge(SubBits *s,unsigned len,unsigned level){
 if(!s->first){s->first=1;return;}
 /* 134.4 bit/s = 625/21 samples/bit. Require two complete equal words. */
 unsigned count=(len*21+312)/625;
 if(!count || count>6){s->bits=s->nbits=s->match=0;return;}
 for(unsigned i=0;i<count;i++){
  s->bits=(s->bits>>1)|(level<<22);
  if(++s->nbits<23)continue;
  unsigned hit=sub_code(s->bits);
  if(!hit)continue;
  if(hit==s->match && s->nbits-s->at==23){s->digital=hit;s->age=0;}
  if(hit!=s->match || s->nbits-s->at>=23){s->match=hit;s->at=s->nbits;}
 }
}
/* Coherent CTCSS measurement on 480 ms of the 4 kHz sign stream.
   Four signs per sum, 1 kHz phases in tenths of Hz. The largest possible
   accumulator is 480*4*32. Scale before squaring. No floating point. */
static void sub_ctcss(SubDetector *s,unsigned x){
 static const signed char wave[32]={0,6,12,18,23,27,30,31,32,31,30,27,23,18,12,6,0,-6,-12,-18,-23,-27,-30,-31,-32,-31,-30,-27,-23,-18,-12,-6};
 s->sum+=x?1:-1;
 if(++s->samples%4)return;
 unsigned best=0,next=0,tone=0;
 int finish=s->samples==1920;
 for(unsigned i=0;i<SUB_N;i++){
  unsigned a=s->phase[i],j=a*32/10000;
  s->inphase[i]+=s->sum*wave[j];
  s->quadrature[i]+=s->sum*wave[(j+8)&31];
  a+=hz[i];s->phase[i]=a<10000?a:a-10000;
  if(finish){
   int u=s->inphase[i]/4,v=s->quadrature[i]/4;
   unsigned energy=u*u+v*v;
   s->inphase[i]=s->quadrature[i]=0;
   if(energy>best){next=best;best=energy;tone=hz[i];}
   else if(energy>next)next=energy;
  }
 }
 s->sum=0;
 if(finish){
  s->data.analog=(best>31000000u && best/2>next)?tone:0;
  s->samples=0;
 }
}
static inline void css_bits(SubBits *s,unsigned x){
 if(s->age<1600)s->age++;else s->digital=0;
 if(s->last!=x){if(s->run)sub_edge(s,s->run,s->last);s->run=0;s->last=x;}
 if(s->run<256)s->run++;
 if(s->run==200){s->analog=s->match=s->nbits=s->first=0;}
}
static void sub_sample(SubDetector *s,unsigned x){sub_ctcss(s,x);css_bits(&s->data,x);}
#endif
