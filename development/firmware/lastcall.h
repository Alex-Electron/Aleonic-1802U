#ifndef RL_LASTCALL_H
#define RL_LASTCALL_H
#include <stdint.h>
/* Recorder extension for the message-aware Replay API. */
enum { LAST_TAG=0x4c, LAST_FLAG=8, LAST_LIMIT=511 };
enum { LAST_NONE=-1,LAST_BUSY=-2,LAST_FULL=-3,LAST_LONG=-4,LAST_CHANGED=-5,LAST_PENDING=-6,LAST_BATCH=4 };
enum { LAST_PROVISIONAL=4 };
void last_observe(uint32_t event,uint32_t hz,unsigned mode);
int last_save(uint32_t event,uint32_t hz,unsigned mode,uint32_t start,uint32_t from);
int last_step(int cancel);
unsigned last_progress(void);
int last_matches(unsigned slot,uint32_t event,uint32_t hz);
int last_play(uint32_t event,uint32_t hz,unsigned slot);
#endif
