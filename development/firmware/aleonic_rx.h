#ifndef ALEONIC_RX_H
#define ALEONIC_RX_H
#include <stdint.h>
#include "fm_voice.h"
#include "level31.h"
#include "nr31.h"

/* Standalone reference. Serialize all calls. A device adapter must provide
   its own ISR-safe publication and DMA ownership protocol. No hardware I/O. */
enum { RX_SAMPLES=120, RX_CAPACITY=8, RX_PRIME=2, RX_RAMP=40 };
typedef struct {
    int16_t pcm[RX_CAPACITY][RX_SAMPLES];
    uint32_t dropped, underruns, gaps, discontinuities, peak_samples;
    uint32_t next;
    unsigned read, count, playing, have_id, fade, high_water;
    int16_t last;
    FMVoice filter;
    unsigned speech,level_on,am;
    Level31 level;
    unsigned nr_on; Nr31 nr;
    int32_t hp1,hp2; unsigned hp_mode;
} AleonicRx;

void arx_init(AleonicRx *s);
/* Call on carrier close or retune before accepting a new stream. */
void arx_end(AleonicRx *s);
/* seq is a monotonically wrapping block number, not a modulo-3 slot. */
void arx_push(AleonicRx *s, uint32_t seq, const int16_t pcm[RX_SAMPLES]);
/* Called once per free output half. Always initializes the full half. */
void arx_pull(AleonicRx *s, int16_t dst[RX_SAMPLES]);
#endif
