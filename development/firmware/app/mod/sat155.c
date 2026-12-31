#include "sat155.h"
static inline uint32_t half(const volatile uint8_t *p){return p[0]+256u*p[1];}
__attribute__((noinline)) uint32_t sat_word(const uint8_t *p){return half(p)|(half(p+2)<<16);}
/* Inclusive receive windows, with unsigned subtraction below each band. */
__attribute__((noinline)) int sat_band(uint32_t hz){
    return hz-136000000u<=38000000u || hz-400000000u<=70000000u;
}
int sat_validate(const uint8_t *p,uint32_t size){
    if(size<32 || sat_word(p)!=0x31544153u)return -1;
    const uint8_t *end=p+size-4;
    uint32_t crc=~0u;
    for(const uint8_t *b=p;b<end;b++){
        crc^=*b;
        for(int j=0;j<8;j++)crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
    }
    uint32_t start=sat_word(p+4),stop=sat_word(p+8),count=sat_word(p+24),prev=start;
    if(~crc!=sat_word(end) || stop<=start || stop-start>259200 || count>65535 ||
       sat_word(p+12)+90000000u>180000000u || sat_word(p+16)+180000000u>360000000u ||
       sat_word(p+20)+500u>10500u)return -1;
    p+=28;
    for(uint32_t i=0;i<count;i++){
        if(end-p<20)return -1;
        uint32_t t=sat_word(p+4),len=half(p+8),peak=half(p+10),hz=sat_word(p+14),n=half(p+18);
        if(sat_word(p)-1u>=99999u||t<prev||t>=stop||len>stop-t||peak>=len||
           p[12]>2||p[13]>15||!sat_band(hz)||!n)return -1;
        prev=t;
        p+=20;
        if((uint32_t)(end-p)<7*n)return -1;
        uint32_t last=0,max=0;
        int pe=-1;
        for(uint32_t j=0;j<n;j++,p+=7){
            uint32_t s=half(p);
            if((j? s<=last||s-last>30 : s!=0)||half(p+2)>=3600||p[4]>180||
               (uint16_t)(half(p+5)+9000)>18000)return -1;
            if(s==peak)pe=p[4];
            if(p[4]>max)max=p[4];
            last=s;
        }
        if(last+1!=len||pe!=(int)max)return -1;
    }
    return p==end?(int)count:-1;
}
const uint8_t *sat_record(const uint8_t *p,uint32_t index){
    if(index>=sat_word(p+24))return 0;
    p+=28;
    while(index--)p+=20+7*half(p+18);
    return p;
}
static __attribute__((noinline)) int mix(int a,int d,int n,int span){
    return a+(d*n+(d<0?-span:span)/2)/span;
}
int sat_view(const uint8_t *p,uint32_t now,SatView *v){
    v->norad=sat_word(p); v->aos=sat_word(p+4); v->los=v->aos+half(p+8);
    v->peak=v->aos+half(p+10); v->profile=p[12]; v->flags=p[13]; v->hz=sat_word(p+14);
    uint32_t n=half(p+18),s=now<v->aos?0:(now>=v->los?v->los-1:now)-v->aos;
    const uint8_t *a=p+20;
    for(p=a;n--;p+=7){
        unsigned offset=half(p);
        if(offset<=s)a=p;
        if(offset==v->peak-v->aos)v->max_el=p[4]*5;
    }
    int x=half(a+2),y=5*a[4],r=(int16_t)half(a+5),k=s-half(a);
    if(k){
        const uint8_t *b=a+7;
        int span=half(b)-half(a),dx=(int)half(b+2)-x;
        x=mix(x,dx>1800?dx-3600:dx< -1800?dx+3600:dx,k,span);
        y=mix(y,5*b[4]-y,k,span);
        r=mix(r,(int16_t)half(b+5)-r,k,span);
    }
    v->az=x<0?x+3600:x>=3600?x-3600:x;
    v->el=y; v->rate=r;
    /* kHz times m/s fits unsigned 32 bits for the validated ranges. */
    int d=((v->hz+500)/1000*(uint32_t)(r<0?-r:r)+149896)/299792;
    v->delta=r>0?-d:d;
    return now<v->aos?0:now<v->los?1:2;
}
int sat_action(SatRx *rx,uint32_t ms,uint32_t target,int busy){
    if(busy){rx->quiet_since=ms;return SAT_HOLD;}
    if(!target)return rx->tuned?SAT_RESTORE:SAT_HOLD;
    if(ms-rx->quiet_since<350)return SAT_HOLD;
    if(!rx->tuned)return SAT_TUNE;
    int diff=(int)target-(int)rx->tuned;
    return ms-rx->last>=1200 && (diff>=180||diff<=-180)?SAT_TUNE:SAT_HOLD;
}
