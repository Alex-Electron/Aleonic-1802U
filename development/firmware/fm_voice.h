#ifndef FM_VOICE_H
#define FM_VOICE_H
#include <stdint.h>
/* 8 kHz, Q7. The discriminator delivers DC and the subaudio band.
   Cascade three DC blockers (pole 13/16), then the inverse of the
   bench pre-emphasis y[n]=7x[n]-6x[n-1] (750 us, backward difference).
   The scale gives near unity at 1 kHz. Keep the limiter downstream. */
typedef struct { int32_t avg[3],voice; unsigned primed; } FMVoice;
static inline int32_t fm_voice(FMVoice *s,int16_t sample){
    int32_t x=(int32_t)sample*128;
    if(!s->primed){
        s->primed=1;
        s->avg[0]=x;
        s->avg[1]=s->avg[2]=s->voice=0;
    }
    for(unsigned i=0;i<3;i++){
        x-=s->avg[i];
        s->avg[i]+=(3*x)/16;
    }
    s->voice+=(x-s->voice)/7;
    return s->voice/32;
}
/* Flat AM voice path: ~100 Hz DC blocker + gentle 1-pole analog HF roll-off, no FM de-emphasis. */
static inline int32_t am_voice(FMVoice *s,int16_t sample){
    int32_t x=(int32_t)sample*128;
    if(!s->primed){
        s->primed=1;
        s->avg[0]=x;
        s->voice=0;
    }
    x-=s->avg[0];
    s->avg[0]+=(3*x)/32;
    s->voice+=(x-s->voice)/2;
    return s->voice/128;
}
#endif
