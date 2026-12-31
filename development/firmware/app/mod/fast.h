/* The receiver's synthesiser and power register, used directly for sweeps: a step takes a few ms instead of 130.
   Facts: Research/fast-sweep.md. Night's main core reloads the synthesiser in the same way itself (8807f4c8, smart LO), while the radio core receives. */
#ifndef FAST_H
#define FAST_H
#include "night.h"
int  fast_begin(u32 hz,int wide);                      /* a normal receive-only tuning, then smart LO off and the amplifier fixed. 0 = refused */
int  fast_tune(u32 hz);                                /* synthesiser only; the level is right some time later. 0 = not done: the receiver is not as fast_begin left it */
void fast_scale(void);                                 /* constants of the level; fast_begin does it. Alone after radio_tune when only the level is wanted */
extern u8 fast_latch;                                  /* 1: before every reading the two writes that both of Night's own readers do (8807ddfc, 81e838f8); without them the register may keep the radio core's last value */
int  fast_level(void);                                 /* now, in 0.1 dBm */
int  fast_full(void);                                  /* highest gain. After a strong signal it comes back by one stage per 10 ms, until then a weak one is not seen */
extern u16 fast_dead,fast_period;                      /* ticks, see fast_next */
void fast_next(u32 t0);                                /* until the level holds what was received after the step at t0 */
void fast_wait(u32 t0,u32 ticks);                      /* until so many ticks of 61 us have gone since t0; other tasks run meanwhile */
int  fast_ok(void);                                    /* the receiver still runs on our frequency, nobody has restarted it */
void fast_end(void);                                   /* give smart LO back; the caller then tunes in the normal way */
#endif
