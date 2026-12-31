#include "synth.h"

/* Reference 416 MHz. Long division avoids a 64-bit runtime dependency.
   Both local oscillator words must use the divider of the corrected center. */
static void word(uint32_t hz, unsigned band, SynthWord *out) {
    static const uint8_t divider[]={48,32,24,16,12,8,6,4};
    const uint32_t ref=416000000u;
    uint32_t x=hz*divider[band];
    uint32_t q=x/ref, r=x%ref;
    for (unsigned i=0;i<28;i++) {
        q<<=1;
        r<<=1;
        if (r>=ref) { r-=ref; q++; }
    }
    out->fine=q;
    out->coarse=x/203125u;
    out->band=(uint8_t)band;
}

int synth_pair(uint32_t center, SynthWord *lower, SynthWord *upper) {
    static const uint16_t edges[]={85,120,167,250,340,500,667};
    if (!lower || !upper || lower==upper || center<60000000u || center>=1030000000u) return 0;
    unsigned band=0;
    while (band<7 && center>=edges[band]*1000000u) band++;
    word(center-5000,band,lower);
    word(center+5000,band,upper);
    return 1;
}

int plan_rx(const FactoryRx *factory, RxAdjustment correction, uint32_t dial, RxPlan *p) {
    if (!p) return 0;
    *p=(RxPlan){0};
    uint32_t low,high,center;
    int32_t display;
    if (dial>=136000000 && dial<=174000000) { low=136000000; high=174000000; }
    else if (dial>=400000000 && dial<=480000000) { low=400000000; high=480000000; }
    else return 0;
    if (!corrected_rx(factory,correction,dial,low,high,0,&center,&display)) return 0;
    unsigned idx=center<174000000 ? (center-130000000)/10000000 :
                 center==174000000 ? 4 : 4+(center-350000000)/10000000;
    uint32_t image=factory->image[idx];
    if (image&0xf000ff00u || factory->trim>4095) return 0;
    if (!synth_pair(center,&p->lower,&p->upper)) return 0;
    p->center=center;
    p->trim=(uint16_t)(factory->trim<<4);
    p->amplitude=image>>16;
    p->phase=image&255;
    p->rssi=factory->rssi_db;
    p->lna=factory->lna_db;
    return 1;
}
