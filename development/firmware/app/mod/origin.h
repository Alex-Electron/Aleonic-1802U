/* A DMR receiver follows either the frames of a repeater or those of a station that sends by itself, and a frequency does not say which it will be.
   This decides when to try the other one. No radio address in here: test/origin_test.c. The numbers behind it: Research/dmr-scan.md */
#ifndef ORIGIN_H
#define ORIGIN_H
#include "scan.h"
typedef struct {
    uint8_t direct;                                            /* what the caller has to tune for: 1 a station itself, 0 a repeater */
    uint8_t first,known,runs,tries,bad,idle,synced; int16_t floor,low,top; uint16_t on,all; uint32_t b0,last;
} Origin;
void origin_start(Origin*,int direct);                         /* another frequency, and what is more likely there */
void origin_tuned(Origin*);                                    /* after every tuning: nothing received before it counts */
int  origin_step(Origin*,const Sense*);                        /* every pass while the receiver runs; 1 = `direct` has changed: tune again */
#endif
