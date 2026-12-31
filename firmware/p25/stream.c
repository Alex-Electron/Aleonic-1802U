/* Host prototype for 48 kHz discriminator samples expressed in Hz.
 * One pass, integer arithmetic, no allocation. No dependency on stimulus data.
 * Strict NID only. Payload dibits include the status symbols. */
#include <stdint.h>
typedef struct {
    int16_t window[240], ring[10];
    uint32_t samples, peak;
    int32_t sum, dc, gain, score;
    unsigned count, length, phase, ptr;
    uint64_t nid;
} p25_rx;
typedef void (*sink)(unsigned start, unsigned nac, unsigned duid, unsigned index, unsigned dibit);
static int valid(uint64_t a) {
    unsigned id=(a>>48)&15u;
    if ((a^id^(id>>1))&1) return 0;
    a>>=1;
    for (int i=0;i<16;i++){
        if (a&(UINT64_C(1)<<62)) a^=UINT64_C(0xcd930bdd3b2b)<<15;
        a<<=1;
    }
    return a==0;
}
static void candidate(p25_rx *r) {
    static const int8_t sign[24]={1,1,1,1,1,-1,1,1,-1,-1,1,1,-1,-1,-1,-1,1,-1,1,-1,-1,-1,-1,-1};
    int sum=0,dot=0,power=0;
    unsigned j=r->ptr+9;
    if(j>=240)j-=240;
    for(int k=0;k<24;k++){
        int x=r->window[j];
        sum+=x;
        power+=x*x;
        dot+=sign[k]*x;
        j+=10;
        if(j>=240)j-=240;
    }
    int cov=24*dot+2*sum;
    if(cov<25740 && cov>-25740)return;
    int var=24*power-sum*sum;
    /* The MIPS-I target has no 64-bit divide. With the +/-24 kHz
       clamp, abs(cov) <= 858000, so the scaled square fits in int32. */
    int scaled=cov/32;
    if(var<1024)return;
    int q=scaled*scaled/(var/1024);
    if(q<515)return;
    int gain=16*cov/(572*3);
    if(q>r->score && gain>=-1000 && gain<=1000){
        r->peak=r->samples;
        r->gain=gain;
        r->dc=(16*sum+6*gain)/24;
        r->score=q;
    }
}
void p25_push(p25_rx *r, int16_t hz, sink emit){
    if(hz>24000)hz=24000;
    if(hz< -24000)hz=-24000;
    r->sum+=hz-r->ring[r->phase];
    r->ring[r->phase]=hz;
    if(++r->phase==10)r->phase=0;
    r->window[r->ptr]=(int16_t)(r->sum/160);
    if(++r->ptr==240)r->ptr=0;
    ++r->samples;
    if(!r->count){
        if(r->samples<240)return;
        candidate(r);
        if(!r->score || r->samples-r->peak<5)return;
        r->count=24;
        r->length=0;
        r->nid=0;
    }
    if(r->samples-r->peak!=10*(r->count-23))return;
    int x=r->sum/10-r->dc;
    int a=x<0?-x:x, g=r->gain<0?-r->gain:r->gain;
    unsigned d=(((x<0)!=(r->gain<0))?2u:0u)+(a>2*g);
    int e=x-(x<0?-1:1)*g*(d&1?3:1);
    r->dc+=(e<-360?-360:e>360?360:e)/40;
    if(r->count<57 && r->count!=35)r->nid=(r->nid<<2)|d;
    if(r->count==56 && valid(r->nid)){
        unsigned id=(r->nid>>48)&15;
        r->length=id==0?396:id==3?72:(id==5||id==10)?864:0;
    }
    if(r->length)emit(r->peak-240,(unsigned)(r->nid>>52),(r->nid>>48)&15,r->count,d);
    if(++r->count>=57 && r->count>=r->length)r->score=r->count=0;
}
#ifdef HOST
#include <stdio.h>
static void output(unsigned start,unsigned nac,unsigned id,unsigned i,unsigned d){
    if(i==56)printf("\n%u %03X %u ",start,nac,id);
    else putchar('0'+d);
}
int main(void){
    p25_rx r={0};
    int16_t input[120];
    size_t n;
    fprintf(stderr,"stream state %zu bytes\n",sizeof r);
    while((n=fread(input,sizeof *input,120,stdin)))
        for(size_t j=0;j<n;j++)p25_push(&r,input[j],output);
    putchar('\n');
    return ferror(stdin)!=0;
}
#endif
