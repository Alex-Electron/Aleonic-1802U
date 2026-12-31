#ifndef RX_DYNAMICS_H
#define RX_DYNAMICS_H
#include <stdint.h>
/* Rows ALC FM, ALC DMR, COMP FM, COMP DMR. Each field is a bounded
   byte so an interrupt can never observe a torn parameter. */
#define RX_INITIAL { {38,18,18,56}, {38,48,24,28}, {60,30,48,56}, {60,30,48,28} }
extern volatile uint8_t dynamics[4][4],low_cut;
static inline int rx_max(int comp,int k){
    static const uint8_t ends[2][4]={{60,48,48,246},{120,190,72,246}};
    return ends[comp][k];
}
static inline int rx_ms(unsigned v){return 40+10*v;}
/* 0.01 dB units. One 6 dB soft knee, no gate. Same math for UI and PCM. */
static inline int reduction(int over, int ratio){
    if(over<=-300)return 0;
    if(over<300)over=(over+300)*(over+300)/1200;
    return (over*(ratio-10)+ratio/2)/ratio;
}
int rx_amp(int db);
/* Source tags: 1 analogue, 2 digital, 0 inactive. */
extern volatile uint8_t meter_pick;
extern uint8_t meter_curve;
void meter_feed(int source,int peak,const int16_t *pcm,int gain,int mode);
void meter_read(int source,int *db);

#endif
