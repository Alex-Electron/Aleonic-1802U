#include "synth.h"
#include <assert.h>
#include <stdio.h>
static void check(uint32_t f) {
    const uint32_t edge[]={85000000,120000000,167000000,250000000,340000000,500000000,667000000};
    const unsigned div[]={48,32,24,16,12,8,6,4};
    unsigned k=0;
    while (k<7 && f>=edge[k]) k++;
    SynthWord out[2];
    assert(synth_pair(f,out,out+1));
    for(unsigned i=0;i<2;++i){
        uint64_t x=(uint64_t)(f-5000+i*10000)*div[k];
        assert(out[i].band==k);
        assert(out[i].fine==(x<<28)/416000000u);
        assert(out[i].coarse==x*2048/416000000u);
    }
}
int main(void){
    const unsigned edge[]={85,120,167,250,340,500,667};
    for(unsigned i=0;i<7;i++)for(unsigned j=0;j<=2;j++)check(edge[i]*1000000+j-1);
    check(60000000);check(1029999999);
    uint32_t x=9;
    for(unsigned i=0;i<100000;i++){x=x*1664525u+1013904223u;check(60000000u+x%970000000u);}
    FactoryRx factory={.bands=1,.trim=100,.hz=10,.rssi_db=-3,.lna_db=5};
    for(unsigned i=0;i<21;i++)factory.image[i]=((i+1)<<16)|i;
    RxPlan p;
    const RxAdjustment d={.hz=-10};
    assert(plan_rx(&factory,d,433425000,&p)&&p.center==433425000);
    assert(p.phase==12 && p.amplitude==13 && p.trim==1600 && p.rssi==-3 && p.lna==5);
    assert(plan_rx(&factory,d,139999999,&p)&&p.phase==0);
    assert(plan_rx(&factory,d,140000000,&p)&&p.phase==1);
    assert(plan_rx(&factory,d,174000000,&p)&&p.phase==4);
    assert(!plan_rx(&factory,d,200000000,&p)&&!p.center);
    assert(!plan_rx(&factory,(RxAdjustment){0},480000000,&p));
    factory.image[12]=0xffffffff;
    assert(!plan_rx(&factory,d,433425000,&p)&&!p.center);
    puts("PASS 100023 synthesizer pairs, calibration selection and invalid inputs");
}
