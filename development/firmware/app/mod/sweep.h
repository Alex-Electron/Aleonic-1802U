/* The arithmetic of the fast range sweep. No radio address here: the caller tunes and measures. Host-tested in test/sweep_test.c. Reasons: Research/fast-sweep.md.
   Levels are kept in 1/80 dB. A range longer than SWEEP_MAX steps is worked off in parts, then nothing is remembered between the passes. */
#ifndef SWEEP_H
#define SWEEP_H
#include <stdint.h>
#define SWEEP_MAX 6144
#define SWEEP_BLOCK 64                                         /* the noise level is taken from so many neighbours in frequency, so a signal that is always there is not learned as noise */
#define SWEEP_HITS 16
typedef struct {
    int16_t *avg;                                              /* SWEEP_MAX levels */
    int16_t *low;                                              /* SWEEP_MAX/SWEEP_BLOCK noise levels */
    int (*skip)(uint32_t i);                                   /* step i is never a hit; asked only for steps that would be one */
    uint32_t count,first,passes;                               /* first: where the present part begins; passes: the caller counts the finished ones */
    uint8_t near,far,hits;                                     /* one carrier covers near steps on both sides, and nothing within far steps is another signal */
    int16_t above,fixed;                                       /* a hit lies this much above the noise; fixed: or simply over this level, 0 = not used */
    uint16_t hit[SWEEP_HITS]; int16_t over[SWEEP_HITS];        /* strongest first; over: how much above the noise */
} Sweep;
void sweep_init(Sweep*,uint32_t count,uint32_t step_hz,uint32_t width_hz);
int  sweep_put(Sweep*,uint32_t i,int tenths);                  /* step i has this level in 0.1 dBm. 1: a block is complete, sweep_noise is right for it now */
int  sweep_part(const Sweep*,uint32_t i);                      /* i was the last step of a part: call sweep_find */
void sweep_find(Sweep*);                                       /* noise, threshold, hits of the present part; the next sweep_put may begin the next part */
int  sweep_noise(const Sweep*,uint32_t i);                     /* the noise at step i */
int  sweep_level(const Sweep*,uint32_t i);                     /* the kept level of step i of the present part */
#endif
