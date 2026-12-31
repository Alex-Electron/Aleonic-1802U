#ifndef ALEONIC_SYNTH_H
#define ALEONIC_SYNTH_H
#include "../calibration/receiver.h"

typedef struct {
    uint32_t fine;
    uint16_t coarse;
    uint8_t band;
} SynthWord;

typedef struct {
    uint32_t center;
    SynthWord lower, upper;
    uint16_t trim, amplitude, phase;
    int16_t rssi, lna;
} RxPlan;

int synth_pair(uint32_t center, SynthWord *lower, SynthWord *upper);
int plan_rx(const FactoryRx *factory, RxAdjustment correction,
            uint32_t dial, RxPlan *plan);
#endif
