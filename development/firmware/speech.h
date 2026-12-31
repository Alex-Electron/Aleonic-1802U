/* Speech of DMR (3600 bit/s with protection, 2450 without): 72 bits -> 160 values at 8 kHz. Whole numbers only, no library, no radio address in here: test.sh on the computer.
   Written after TIA-102.BABA-1 (parameters, error rules, synthesis) and US 5,701,390 (phases, expired) */
#ifndef SPEECH_H
#define SPEECH_H
#include <stdint.h>
typedef struct {
    uint32_t step,phase; int bands,bands_kept; int32_t gain;                       /* the frame before: pitch in turns >> 32 for each value, its phase, 1/65536 octaves */
    int32_t level[58];                                                  /* what the next frame is predicted from, 1/65536 octaves */
    int32_t size[58]; uint32_t start[58]; uint8_t voiced[58];           /* what was played: size 1/8, phase at the middle of that frame */
    int32_t noise[256]; uint32_t chance; int repeats,errors,rate; uint8_t alive,said;
} Speech;
enum { SPEECH_GOOD=0,SPEECH_SILENCE=1,SPEECH_TONE=2,SPEECH_REPEATED=3,SPEECH_MUTED=4 };
void speech_reset(Speech*);
int  speech_frame(Speech*,const uint8_t air[9],int16_t out[160]);       /* one of the above; air 0: the frame has not come; errors: repaired bits of this frame */
int  speech_check(const uint8_t air[9],uint8_t bits[7]);                /* repairs: number of wrong bits, those of the first word again from bit 8 on; 99 when it cannot be repaired. bits: 49 */
#endif
