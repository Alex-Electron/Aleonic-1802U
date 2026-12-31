#include "aleonic_rx.h"

volatile uint8_t fm_agc[5]={1,1,1,1,1};

void arx_init(AleonicRx *s) { *s=(AleonicRx){0}; }

void arx_end(AleonicRx *s) {
    s->read=s->count=s->playing=s->have_id=0;
    s->hp_mode=0;s->filter.primed=0; s->level=(Level31){.gain=1024}; s->nr=(Nr31){0};
    s->fade=0; /* retain only the last DAC value to ramp to silence */
}

void arx_push(AleonicRx *s, uint32_t seq, const int16_t pcm[RX_SAMPLES]) {
    if(s->have_id && seq!=s->next) {
        uint32_t missing=seq-s->next;
        if(missing>=0x80000000u) { ++s->dropped; return; }
        s->gaps+=missing;
        s->dropped+=s->count;
        ++s->discontinuities;
        arx_end(s);
    }
    s->next=seq+1u;
    s->have_id=1;
    if(s->count==RX_CAPACITY) {
        /* No spare slot left. Drop only the oldest block, never
           flush the other seven. Re-prime from the surviving head. */
        ++s->dropped;
        s->read=(s->read+1)%RX_CAPACITY;
        --s->count;
        s->playing=0;
        ++s->discontinuities;
    }
    unsigned slot=(s->read+s->count)%RX_CAPACITY;
    for(unsigned i=0;i<RX_SAMPLES;i++)s->pcm[slot][i]=pcm[i];
    ++s->count;
    if(s->count>s->high_water)s->high_water=s->count;
}

/* Static, continuous soft knee. Only the sample above the knee is affected.
   32-bit intermediates, including for INT16_MIN. No envelope detector. */
static int32_t shape(AleonicRx *s, int32_t x,int ceiling) {
    int32_t a=x<0?-x:x;
    int knee=ceiling-4096;
    if(a<=knee)return x;
    ++s->peak_samples;
    if(a>=ceiling+4096)return x<0?-ceiling:ceiling;
    int32_t d=a-knee;
    int32_t y=a-(d*d+8192)/16384;
    return x<0?-y:y;
}
/* 2nd order Butterworth high-pass for the speaker only, before
   gain detection. Never filter the subaudio or raw recording path. */
static __attribute__((section(".text.far"),noinline)) int listen_voice(AleonicRx *s,int16_t sample){
    if(s->am)return am_voice(&s->filter,sample);
    int x=fm_voice(&s->filter,sample);
    unsigned mode=low_cut;
    if(s->hp_mode!=mode){s->hp_mode=mode;s->hp1=s->hp2=0;}
    if(!mode)return x;
    static const int16_t coef[3][3]={{7537,15022,-6935},{7250,14391,-6416},{6934,13674,-5871}};
    const int16_t *c=coef[mode-1];
    if(x>32767)x=32767;
    if(x< -32768)x= -32768;
    int v=x*c[0],y=(v+s->hp1+4096)>>13;
    s->hp1=s->hp2-2*v+c[1]*y;
    s->hp2=v+c[2]*y;
    return y;
}
void arx_pull(AleonicRx *s, int16_t dst[RX_SAMPLES]) {
    if(s->playing && !s->count) {
        ++s->underruns;
        s->playing=0;
    }
    if(!s->playing && s->count>=RX_PRIME) {
        s->playing=1;
        s->hp_mode=0;s->filter.primed=0; s->level=(Level31){.gain=1024}; s->nr=(Nr31){0};
        s->fade=RX_RAMP;
    }
    if(!s->playing) {
        for(int i=0;i<RX_RAMP;i++)dst[i]=(int16_t)((int32_t)s->last*(RX_RAMP-i-1)/RX_RAMP);
        for(unsigned i=RX_RAMP;i<RX_SAMPLES;i++)dst[i]=0;
    } else {
        const int16_t *src=s->pcm[s->read];
        static const int ceilings[]={28672,23198,16423,11627};
        int limit=s->speech && s->level_on?ceilings[fm_agc[4]]:28672;
        int adjust=s->speech && (s->level_on || s->nr_on);
        int from=1024,to=1024,input=0;
        if(adjust){
            unsigned sum=0,peak=0,cross=0,rough=0;
            for(unsigned i=0;i<RX_SAMPLES;i++){
                if(i){int d=src[i]-src[i-1];rough+=(unsigned)(d<0?-d:d);}
                int v=listen_voice(s,src[i]);
                v=v>32767?32767:v< -32768?-32768:v;
                dst[i]=(int16_t)v;
                unsigned mag=(unsigned)(v<0?-v:v);
                sum+=mag;
                if(mag>peak)peak=mag;
                if(i && (v<0)!=(dst[i-1]<0))cross++;
            }
            input=(int)peak;
            if(s->nr_on)nr31(&s->nr,dst,RX_SAMPLES,rough,sum);
            else s->nr=(Nr31){0};
            int noise=s->nr.background || rough*3>sum*4;
            if(!s->level_on)s->level=(Level31){.gain=1024};
            else if(s->level_on==2){
                extern int comp_gain(unsigned,unsigned,unsigned,unsigned);
                to=comp_gain(0,sum/RX_SAMPLES,s->level.gain,0);
            }else to=level31_target(&s->level,sum/RX_SAMPLES,peak,cross,noise);
            from=s->level.gain;
            /* Start at the actual previous endpoint. A short breath or
               noisy consonant must not switch boost off and on in one
               sample. Drift toward unity only while the cue persists. */
            if(s->level_on!=2 && to>1024 && (noise || sum<240*RX_SAMPLES || cross<9))
                to=1024+((to-1024)*7>>3);
            s->level.gain=to;
            /* Preserve fast overload protection on a loud onset. */
            if(from>to && peak*(unsigned)from>(unsigned)limit*1024u)from=to;
        }else {s->level=(Level31){.gain=1024}; s->nr=(Nr31){0};}
        int ramp=from*RX_SAMPLES;
        for(unsigned i=0;i<RX_SAMPLES;i++) {
            ramp+=to-from;
            int32_t v=adjust?((int32_t)dst[i]*(ramp/RX_SAMPLES))/1024:
                (s->speech?listen_voice(s,src[i]):src[i]);
            if(!adjust){int a=v<0?-v:v;if(a>input)input=a;}
            int32_t y=shape(s,v,limit);
            if(s->fade) {
                int32_t w=(int32_t)--s->fade;
                y=(w*s->last+(RX_RAMP-w)*y)/RX_RAMP;
            }
            dst[i]=(int16_t)y;
        }
        if(meter_pick==1 && !s->am && s->speech)
            meter_feed(1,input>32768?32768:input,dst,to,s->level_on);
        s->read=(s->read+1)%RX_CAPACITY;
        --s->count;
    }
    s->last=dst[RX_SAMPLES-1];
}
