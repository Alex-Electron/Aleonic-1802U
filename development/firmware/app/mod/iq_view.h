#ifndef ALEONIC_IQ_VIEW
#define ALEONIC_IQ_VIEW
/* Raw 48 ksps complex baseband, before channel FIR. No DMA register access.
   Require a moving half and a stable half. Drop ambiguous frames. */
typedef struct { uint8_t level[128],valid,hold; uint32_t when,hz; } IQView;
static IQView iq_view;
static const int16_t iq_sin[128]={0,201,401,601,799,995,1189,1380,1567,1751,1931,2106,2276,2440,2598,2751,2896,3035,3166,3290,3406,3513,3612,3703,3784,3857,3920,3973,4017,4052,4076,4091,4096,4091,4076,4052,4017,3973,3920,3857,3784,3703,3612,3513,3406,3290,3166,3035,2896,2751,2598,2440,2276,2106,1931,1751,1567,1380,1189,995,799,601,401,201,0,-201,-401,-601,-799,-995,-1189,-1380,-1567,-1751,-1931,-2106,-2276,-2440,-2598,-2751,-2896,-3035,-3166,-3290,-3406,-3513,-3612,-3703,-3784,-3857,-3920,-3973,-4017,-4052,-4076,-4091,-4096,-4091,-4076,-4052,-4017,-3973,-3920,-3857,-3784,-3703,-3612,-3513,-3406,-3290,-3166,-3035,-2896,-2751,-2598,-2440,-2276,-2106,-1931,-1751,-1567,-1380,-1189,-995,-799,-601,-401,-201};
static int __attribute__((noinline)) iq_snapshot(uint32_t *dst){
    volatile const uint32_t *ring=(volatile const uint32_t*)0xa1980dc0u;
    uint32_t start=TICKS;
    for(unsigned i=0;i<240;i++)dst[i]=ring[i];
    unsigned change=0;
    for(unsigned i=0;i<240;i++)if(dst[i]!=ring[i])change|=i<120?1:2;
    if(TICKS-start>=35)return -1;
    return change==1?120:change==2?0:-1;
}
static void __attribute__((noinline)) iq_fft(const uint32_t *src,uint8_t *level){
    int x[128],y[128];
    /* Four zero samples either side. Periodic Hann centred on the block. */
    for(unsigned i=0,j=0;i<128;i++){
        uint32_t v=i>=4 && i<124?src[i-4]:0;
        int w=4096-iq_sin[(i+32)&127];
        x[j]=((int16_t)v*w)>>11;
        y[j]=((int16_t)(v>>16)*w)>>11;
        unsigned bit=64;
        while(bit && (j&bit)){j^=bit;bit>>=1;}
        j|=bit;
    }
    for(unsigned h=1;h<128;h*=2){
        for(unsigned i=0;i<128;i+=2*h)for(unsigned j=0;j<h;j++){
            unsigned a=i+j,b=a+h,t=j*(64/h);
            int c=iq_sin[t+32],s=iq_sin[t];
            int re=(c*x[b]+s*y[b])>>12,im=(c*y[b]-s*x[b])>>12;
            x[b]=(x[a]-re)>>1;y[b]=(y[a]-im)>>1;
            x[a]=(x[a]+re)>>1;y[a]=(y[a]+im)>>1;
        }
    }
    for(unsigned i=0;i<128;i++){
        unsigned a=x[i]<0?-x[i]:x[i],b=y[i]<0?-y[i]:y[i];
        unsigned v=a>b?a+b/2:b+a/2,db=0;
        while(v>=16){v>>=1;db+=6;}
        level[i^64]=db+v/2;
    }
}
static void __attribute__((noinline)) iq_update(uint32_t ms,uint32_t hz){
    uint32_t both[240];
    if(iq_view.hz!=hz){iq_view.hz=hz;iq_view.hold=iq_view.valid=0;}
    if(iq_view.hold)return;
    int off=iq_snapshot(both);
    if(off<0){if(ms-iq_view.when>500)iq_view.valid=0;return;}
    iq_fft(both+off,iq_view.level);
    iq_view.when=ms;iq_view.valid=1;
}
#endif
